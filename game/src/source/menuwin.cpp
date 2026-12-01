#include "source/ccSaveData.h"
#include "source/dtmenu.h"
#include "source/menuwin.h"
#include "system/font.h"
#include "system/syslayer.h"
#include "system/system.h"
#include "source/sndlib.h"

#include "source/mother.h"
#include <iterator>

ccSprite* menuWin;

static inline void SetScale(ccSprite* s, float w, float h)
{
    s->sx = w;
    s->sy = h;
}

#ifdef PC_PORT
#include "pc_input.h"

// The menus' lists with the mouse (menu.cpp's Select): where the selection cursor (the active one,
// drawn with its wings) was last drawn, so the rows above and below it (20 apart) can be found.
void PC_SpriteToScreen(ccSprite* s, float x, float y, float* fx, float* fy); // sprite.cpp
static ccMenuWindow* pc_cursor_win;
static float pc_cursor_rect[4]; // in its layer: left, top, right, bottom
static int pc_cursor_sn;
static int pc_cursor_when; // the frame, plus 1

// The row (offset from the cursor's, kmin..kmax) under (x, y), or -10000. The cursor must have
// been drawn in the last two frames for selection `sn` (its low byte).
int PC_CursorRowAt(float x, float y, int sn, int kmin, int kmax)
{
    if (!pc_cursor_win || !pc_cursor_when || g_swap_count + 1 - pc_cursor_when > 2 || (pc_cursor_sn & 0xFF) != (sn & 0xFF)) {
        return -10000;
    }
    for (int k = kmin; k <= kmax; k++) {
        float b[4];
        PC_SpriteToScreen(pc_cursor_win, pc_cursor_rect[0], pc_cursor_rect[1] + k * 20.0f, &b[0], &b[1]);
        PC_SpriteToScreen(pc_cursor_win, pc_cursor_rect[2], pc_cursor_rect[3] + k * 20.0f, &b[2], &b[3]);
        if (PC_InBox(b, x, y)) {
            return k;
        }
    }
    return -10000;
}
#endif

ccMenuWindow::ccMenuWindow()
{
    CopyTex(menuWin);

    InitCursol(0);
}

void ccMenuWindow::InitCursol(int f)
{
    int i;

    if (f) {
        cursolSelNum = -1;
    }
    else {
        cursolSelNum = -2;
    }

    cursolIndex = 0;

    for (i = 0; i < std::ssize(cursolAlpha); i++) {
        cursolAlpha[i] = 0;
    }

    pageCursolAlpha = 0;
    pageCursolAlphaCnt = 0;
}

// Width w in cells; df bits: 0 wings, 1 fade bars, 2 arrow
void ccMenuWindow::DispSelectCursol(float x, float y, int w, int sn, int a, int df)
{
#ifdef PC_PORT
    if ((df & 1) && a > 0) {
        pc_cursor_win = this;
        pc_cursor_rect[0] = 6.0f + x;
        pc_cursor_rect[1] = y - 2.0f;
        pc_cursor_rect[2] = 6.0f + x + 32.0f + (w - 1) * 14;
        pc_cursor_rect[3] = y + 18.0f;
        pc_cursor_sn = sn;
        pc_cursor_when = g_swap_count + 1;
    }
#endif

    if (cursolSelNum == -2) {
        int i;
        for (i = 0; i < std::ssize(wingX); i++) {
            wingX[i] = x - 16.0f;
            wingY[i] = y - 18.0f;
        }
    }

    if (sn != cursolSelNum) {
        short sa;
        int i;
        cursolSelNum = sn;

        sa = 0xFF;
        for (i = 0; i < std::ssize(cursolAlpha); i++) {
            if (sa > cursolAlpha[i]) {
                sa = cursolAlpha[i];
                cursolIndex = i;
            }
        }
        cursolAlpha[cursolIndex] = 128;
        cursolW[cursolIndex] = (w - 1) * 14;
        cursolX[cursolIndex] = 6.0f + x;
        cursolY[cursolIndex] = y - 2.0f;
    }

    SetTexPos(96, 96, 3);
    SetTexelSize(16, 20);

    for (int i = 0; i < 12; i++) {
        if (!cursolAlpha[i]) {
            continue;
        }

        if (PC_IsFixedTick()) {
            if (i == cursolIndex) {
                if (cursolAlpha[i] < 48) {
                    cursolAlpha[i] = 96;
                }
                else {
                    int ca = (32 - cursolAlpha[i]) / 16;
                    ca /= 3 - ccSys->GetFrameRate();
                    if (ca >= 0) {
                        ca = -1;
                    }
                    cursolAlpha[i] += ca;
                }
            }
            else {
                int ca = cursolAlpha[i] / 8;
                ca /= 3 - ccSys->GetFrameRate();
                if (ca < 4) {
                    ca = 4;
                }
                cursolAlpha[i] -= ca;
                if (cursolAlpha[i] < 8) {
                    cursolAlpha[i] = 0;
                    continue;
                }
            }
        }

        // The bar is no stronger than its window; between ticks that limit is for drawing only (the window's fade
        // steps on ticks, and a bar stored at 0 is skipped above).
        int drawAlpha = cursolAlpha[i];

        if (drawAlpha > a) {
            drawAlpha = a;
            if (PC_IsFixedTick()) {
                cursolAlpha[i] = a;
            }
        }

        if (df & 2) {
            SetAlpha(drawAlpha);
            SetDrawSize(16.0f, 20.0f);
            SetPos(cursolX[i], cursolY[i]);
            MakePacket(0, 1);
            SetDrawSize(cursolW[i], 20.0f);
            SetPos(16.0f + cursolX[i], cursolY[i]);
            MakePacket(1, 1);
            SetDrawSize(16.0f, 20.0f);
            SetPos(16.0f + cursolX[i] + cursolW[i], cursolY[i]);
            MakePacket(2, 1);
        }
    }

    if (df & 1) {
        float ofs;
        SetAlpha(a);
        SetType(2);
        SetDrawSize(20.0f, 20.0f);
        ofs = cursolAlpha[cursolIndex];
        if (ofs > 96.0) {
            ofs /= 10.0f;
        }
        else {
            ofs /= 12.0f;
            ofs -= 4.0f;
        }
        x += ofs - 16.0f;
        y += ofs - 18.0f;
        for (int i = 5; i >= 0; i--) {
            if (i) {
                float r = 3.0f - ccSys->GetFrameRate();
                int c;
                int aw;

                float tx = wingX[i - 1] + (x - wingX[i - 1]) / ((10.0f - i) * r);
                float ty = wingY[i - 1] + (y - wingY[i - 1]) / ((10.0f - i) * r);

                if (PC_DynamicTimestepActive()) {
                    float kw = PC_DampFactor(0.85f, PC_DtScale());
                    wingX[i] += (tx - wingX[i]) * kw;
                    wingY[i] += (ty - wingY[i]) * kw;
                }
                else {
                    wingX[i] = tx;
                    wingY[i] = ty;
                }
                c = 128 - i * 8;
                c = c << 16 | c << 8 | c;
                SetColor((ulong)c);
                aw = 48 - i * 8;
                if (a < aw) {
                    aw = a;
                }
                SetAlpha(aw);
            }
            else {
                if (PC_DynamicTimestepActive()) {
                    float k0 = PC_DampFactor(ccSys->GetFrameRate() / 4.5f, PC_DtScale());
                    wingX[0] += (x - wingX[0]) * k0;
                    wingY[0] += (y - wingY[0]) * k0;
                }
                else { // classic: retail's division
                    wingX[0] += (x - wingX[0]) / (4.5f / ccSys->GetFrameRate());
                    wingY[0] += (y - wingY[0]) / (4.5f / ccSys->GetFrameRate());
                }
                SetColor(7);
                SetAlpha(a);
            }
            SetPos(wingX[i], wingY[i]);
            MakePacket(10, 1);
        }
    }

    if (df & 4) {
        float spd;
        SetAlpha(a);

        spd = cursolAlpha[cursolIndex];
        spd /= 96.0f;
        spd += 1.0f;

        SetPos(x - 10.0f, 8.0f + y);
        SetType(1);
        SetCenter(-7.0f, -8.0f);
        Scale(spd);
        MakePacket(26, 1);
        SetCenter(0.0f, 0.0f);
    }
}

void ccMenuWindow::SetType(int t)
{
    switch (t) {
    case 0:
        SetTexelSize(9, 16);
        SetDrawSize(9.0f, 16.0f);
        SetTexPos(0, 32, 28);
        break;
    case 2:
        SetTexelSize(16, 16);
        SetDrawSize(16.0f, 16.0f);
        SetTexPos(0, 48, 16);
        break;
    case 3:
        SetTexelSize(24, 24);
        SetDrawSize(24.0f, 24.0f);
        SetTexPos(128, 64, 2);
        break;
    case 1:
    default:
        SetTexelSize(14, 16);
        SetDrawSize(14.0f, 16.0f);
        SetTexPos(0, 0, 18);
        break;
    }
}

// Tile codes end in -1; skip (0) and stretch codes take a count
// Row 0: str is a label; row 5: str is a width
void ccMenuWindow::DispLine(int cn, int len, const char* str)
{
    char code;
    int w;

    float x = dx;
    float y = dy;
    int cnt;

    switch (cn) {
    case 0:

        SetType(0);

        dx -= 6.0f;
        dy -= 8.0f;
        MakePacket(26, 1);
        MakePacket(38, 1);
        cnt = 0;
        if (str) {
            for (;;) {
                if ((w = *str++) == 0) {
                    break;
                }
                if ((char)w >= '0' && (char)w <= '9') {
                    MakePacket((char)w - 20, 1);
                }
                else if ((char)w >= 'A' && (char)w <= 'Z') {
                    MakePacket((char)w - 'A', 1);
                }
                else {
                    MakePacket(38, 1);
                }
                cnt++;
            }
        }

        MakePacket(38, 1);
        MakePacket(27, 1);

        SetPos(x, y);
        SetType(1);
        break;
    case 5:

        SetTexelSize(14, 16);
        SetTexPos(176, 84, 4);

        SetScale(su, sv);
        MakePacket(1, 1);

        SetScale(su * (spointer)str, sv);
        MakePacket(2, 1);

        SetScale(su, sv);
        MakePacket(3, 1);

        SetPos(x, dy + sv);

        SetScale(su, sv);
        MakePacket(4, 1);

        SetScale(su * (spointer)str, sv);
        MakePacket(5, 1);

        SetScale(su, sv);
        MakePacket(6, 1);

        SetPos(x, dy + sv);

        SetType(1);
        break;
    case 6:
        for (;;) {
            code = *str++;
            if (code == -1) {
                break;
            }
            if (code == 0) {
                w = *str++;
                dx += su * w;
                continue;
            }
            if (code >= 110) {
                SetTexPos(176, 68, 5);
                SetTexelSize(14, 16);
            }
            else if (code >= 100) {
                SetTexPos(176, 48, 5);
                SetTexelSize(14, 20);
            }
            else {
                SetTexPos(0, 0, 18);
                SetTexelSize(14, 16);
            }
            if (code == 'f' || code == 'p') {
                w = *str++;
                SetScale(su * w, sv);
            }
            else if (code == 6) {
                w = *str++;
                SetScale(su * w, sv);
            }
            else {
                SetScale(su, sv);
            }
            if (code >= 110) {
                code -= 110;
            }
            else if (code >= 100) {
                code -= 100;
            }
            MakePacket(code, 1);
        }

        SetPos(x, y + sv);
        SetType(1);
        break;
    case 1:
        for (;;) {
            code = *str++;
            if (code == -1) {
                break;
            }
            if (code == 0) {
                w = *str++;
                dx += su * w;
                continue;
            }
            if (code == 6) {
                w = *str++;
                SetScale(su * w, sv);
            }
            else {
                SetScale(su, sv);
            }
            MakePacket(code, 1);
        }

        SetPos(x, y + sv);
        break;
    case 2:
        for (;;) {
            code = *str++;
            if (code == -1) {
                break;
            }
            if (code == 0) {
                w = *str++;
                dx += su * w;
                continue;
            }
            if (code == 7) {
                w = *str++;
                SetScale(su * w, sv);
            }
            else {
                SetScale(su, sv);
            }
            MakePacket(code, 1);
        }

        SetPos(x, y + sv);
        break;
    case 3:

        len = sv + (len - 1) * 20;
        for (;;) {
            code = *str++;
            if (code == -1) {
                break;
            }
            if (code == 0) {
                w = *str++;
                dx += su * w;
                continue;
            }
            if (code == 1) {
                w = *str++;
                SetScale(su * w, len);
            }
            else {
                SetScale(su, len);
            }
            MakePacket(code, 1);
        }

        SetPos(x, y + len);
        break;
    case 4:
        for (;;) {
            code = *str++;
            if (code == -1) {
                break;
            }
            if (code == 0) {
                w = *str++;
                dx += su * w;
                continue;
            }
            if (code == 21) {
                w = *str++;
                SetScale(su * w, sv);
            }
            else {
                SetScale(su, sv);
            }
            MakePacket(code, 1);
        }

        SetPos(x, y + sv);
        break;
    }
}

static void DrawFrameSides(ccMenuWindow* window, int rows, char (&tiles)[5])
{
    window->DispLine(3, rows, tiles);
}

void ccMenuWindow::DispSquare(int w, int h, const char* str)
{
    float x = dx;
    float y = dy;

    SetType(1);
    {
        char uc[] = { 2, 6, static_cast<char>(w), 3, -1 };
        DispLine(1, 0, uc);
    }

    if (h > 0) {
        char mc[] = { 8, 1, static_cast<char>(w), 9, -1 };
        DrawFrameSides(this, h, mc);
    }

    {
        char bc[] = { 4, 7, static_cast<char>(w), 5, -1 };
        DispLine(2, 0, bc);
    }

    if (str) {
        SetPos(x, y);
        DispLine(0, w, str);
    }
}

void ccMenuWindow::DispSquareName(spointer w, int h)
{
    float x = dx;
    float y = dy;

    SetType(1);

    dy += 20.0f;
    if (h > 0) {
        char mc[] = { 8, 1, static_cast<char>(w), 9, -1 };
        DrawFrameSides(this, h + 1, mc);
    }

    {
        char bc[] = { 4, 7, static_cast<char>(w), 5, -1 };
        DispLine(2, 0, bc);
    }

    dx = x;
    dy = y;
    DispLine(5, 0, (char*)w);
}

// Tab n of m is selected, sn cells wide
void ccMenuWindow::DispSquareTag(int w, int h, int n, int m, int sn)
{
    SetType(1);
    char uc1[32];
    char uc2[32];
    int id1, id2, id3;
    int i;

    uc1[0] = 0;
    uc1[1] = 1;
    id1 = 2;
    uc2[0] = 2;
    id2 = 1;
    id3 = 1;

    for (i = 0; i < m; i++) {
        if (i < n) {
            if (i) {
                uc1[id1] = 0x65;
                id1++;
                uc2[id2] = 6;
                id2++;
                uc2[id2] = 1;
                id2++;
                id3++;
            }
            else {
                uc1[id1] = 0x64;
                id1++;
                uc2[id2] = 6;
                id2++;
                uc2[id2] = 1;
                id2++;
                id3++;
            }
        }
        else if (i == n) {
            if (i) {
                uc1[id1] = 0x65;
                id1++;
                uc2[id2] = 0x6F;
                id2++;
                id3++;
            }
            else {
                uc1[id1] = 0x64;
                id1++;
                uc2[id2] = 0x6F;
                id2++;
                id3++;
            }

            uc1[id1] = 0x66;
            id1++;
            uc1[id1] = sn;
            id1++;
            uc2[id2] = 0x70;
            id2++;
            uc2[id2] = sn;
            id2++;
            id3 += sn;

            if (i != m - 1) {
                uc1[id1] = 0x67;
                id1++;
                uc2[id2] = 0x71;
                id2++;
                id3++;
            }
            else {
                uc1[id1] = 0x68;
                id1++;
                uc2[id2] = 0x71;
                id2++;
                id3++;
            }
        }
        else if (i == m - 1) {
            uc1[id1] = 0x68;
            id1++;
            uc2[id2] = 6;
            id2++;
            uc2[id2] = 1;
            id2++;
            id3++;
        }
        else if (i < m - 1) {
            uc1[id1] = 0x67;
            id1++;
            uc2[id2] = 6;
            id2++;
            uc2[id2] = 1;
            id2++;
            id3++;
        }
    }

    uc1[id1] = -1;
    uc2[id2] = 6;
    id2++;
    uc2[id2] = w + 1 - id3;
    id2++;
    uc2[id2] = 3;
    id2++;
    uc2[id2] = -1;

    dy -= 20.0f;

    DispLine(6, 0, uc1);

    DispLine(6, 0, uc2);

    // The frame uses 16-pixel tiles below the 20-pixel tab tops.
    SetDrawSize(14.0f, 16.0f);

    // The lower edge is drawn even when there are no interior rows.
    if (h > 0) {
        char mc[] = { 8, 1, static_cast<char>(w), 9, -1 };
        DrawFrameSides(this, h, mc);
    }

    {
        // Stretch tile 7 between the two lower corners.
        char bc[] = { 4, 7, static_cast<char>(w), 5, -1 };
        DispLine(2, 0, bc);
    }
}

enum {
    DividerTop = 10,
    DividerMiddle = 22,
    DividerBottom = 18
};

void ccMenuWindow::DispSquareW2(int w0, int w1, int h, char* str)
{
    float x = dx;
    float y = dy;

    DispSquare(w0 + w1 + 1, h, str);

    SetPos(x, y);

    // The two skip commands leave the existing frame on either side of the divider.
    {
        char uc[] = { 0, static_cast<char>(w0 + 1), DividerTop, 0, static_cast<char>(w1 + 1), -1 };
        DispLine(1, 0, uc);
    }

    // DispLine stretches the middle tile across all interior rows.
    if (h > 0) {
        char mc[] = { 0, static_cast<char>(w0 + 1), DividerMiddle, 0, static_cast<char>(w1 + 1), -1 };
        DispLine(3, h, mc);
    }

    {
        // DispLine has advanced dy to the bottom edge.
        char bc[] = { 0, static_cast<char>(w0 + 1), DividerBottom, 0, static_cast<char>(w1 + 1), -1 };
        DispLine(2, 0, bc);
    }
}

void ccMenuWindow::DispSquareSB(int w, int h, int n0, int n1, int, const char* str)
{
    float x = dx;
    float y = dy;

    DispSquare(w + 1, h, str);

    dx = x;
    dy = y;

    DispScrollBar(w + 1, h, n0, n1);
}

void ccMenuWindow::DispScrollBar(int w, int h, int n, int m)
{
    float x = dx + (w + 1) * su;
    float y = dy;
    float len;
    SetTexelSize(8, 16);
    SetTexPos(210, 0, 3);

    len = (h - 1) * 20;
    if (len < 0.0f) {
        len = 0.0f;
    }

    SetDrawSize(8.0f, 12.0f);
    SetPos(x, 8.0f + y);
    MakePacket(3, 1);
    SetDrawSize(8.0f, len);
    SetPos(x, 20.0f + y);
    MakePacket(4, 1);
    SetDrawSize(8.0f, 12.0f);
    SetPos(x, 20.0f + y + len);
    MakePacket(5, 1);

    if (h >= m) {
        SetDrawSize(8.0f, 12.0f);
        SetPos(x, 8.0f + y);
        MakePacket(0, 1);
        SetDrawSize(8.0f, 0.5f + len);
        SetPos(x, 20.0f + y);
        MakePacket(1, 1);
        SetDrawSize(8.0f, 12.0f);
        SetPos(x, 20.0f + y + len);
        MakePacket(2, 1);
    }
    else {
        y += n * len / m;

        len = h * len / m;

        SetDrawSize(8.0f, 12.0f);
        SetPos(x, 8.0f + y);
        MakePacket(0, 1);
        SetDrawSize(8.0f, 0.5f + len);
        dx = x;
        dy = y = 20.0f + y;
        MakePacket(1, 1);
        SetDrawSize(8.0f, 12.0f);
        SetPos(x, y + len);
        MakePacket(2, 1);
    }
}

void ccMenuWindow::DispSlideBar(int w, int now, int m)
{
    float x = dx;
    float y = dy;

    SetType(1);

    SetScale(su, sv);
    MakePacket(11, 1);

    SetScale(su * w, sv);
    MakePacket(12, 1);

    SetScale(su, sv);
    MakePacket(13, 1);

    x = 6.0f + x;
    SetPos(x - 5.0f + now * (su * w + 18) / m, 6.0f + y);
    MakePacket(29, 1);

    SetColor(22);
    SetTexPos(84, 128, 1);
    SetDrawSize(now * (su * w + 18) / m, 8.0f);
    SetTexelSize(8, 8);
    SetPos(x, 4.0f + y);
    MakePacket(0, 1);

    SetColor(7);
    SetType(1);
}

void ccMenuWindow::DispLineH(int h)
{
    float y;
    float len;
    float x;
    x = dx;
    y = dy;
    SetType(1);

    len = 14.0f * h;

    SetDrawSize(14.0f, 16.0f);
    SetPos(x, y);
    MakePacket(19, 1);
    SetDrawSize(len, 16.0f);
    dx = x = 14.0f + x;
    dy = y;
    MakePacket(21, 1);
    SetDrawSize(14.0f, 16.0f);
    SetPos(x + len, y);
    MakePacket(20, 1);
}

void ccMenuWindow::DispLineV(int v)
{
    float x;
    float len;
    float y;
    x = dx;
    y = dy;
    SetType(1);

    len = v * 20;

    SetDrawSize(14.0f, 16.0f);
    SetPos(x, y);
    MakePacket(DividerTop, 1);
    SetDrawSize(14.0f, len);
    dx = x;
    dy = y = 16.0f + y;
    MakePacket(DividerMiddle, 1);
    SetDrawSize(14.0f, 16.0f);
    SetPos(x, y + len);
    MakePacket(DividerBottom, 1);
}

void ccMenuWindow::DispButton(int bn)
{
    float spd;
    float sp0;
    float sp1;
    int cc;
    float x;
    float y;
    if (ccSys->GetFrameRate() == 2) {
        spd = ccSys->count % 24;
        sp0 = 12.0f;
        sp1 = 24.0f;
    }
    else {
        spd = ccSys->count % 48;
        sp0 = 24.0f;
        sp1 = 48.0f;
    }

    if (!(spd < sp0)) {
        spd = sp1 - spd;
    }
    spd = 16.0f + 112.0f * spd / sp0;
    cc = spd;
    spd = 128.0f - cc;
    spd /= 300.0f;
    spd += 1.0f;

    x = dx;
    y = dy;

    switch (bn) {
    case 4:
        SetPos(x, y);
        SetType(2);
        SetCenter(-16.0f, -8.0f);
        Scale(spd);
        MakePacket(32, 1);
        SetPos(x, y);
        SetType(2);
        SetCenter(0.0f, -8.0f);
        Scale(spd);
        MakePacket(33, 1);
        break;
    case 5:

        SetPos(x, y);
        SetType(2);
        SetCenter(-16.0f, -8.0f);
        Scale(spd);
        MakePacket(34, 1);
        SetPos(x, y);
        SetType(2);
        SetCenter(0.0f, -8.0f);
        Scale(spd);
        MakePacket(35, 1);
        break;
    case 6:

        SetPos(x, y);
        SetType(2);
        SetCenter(-16.0f, -8.0f);
        Scale(spd);
        MakePacket(36, 1);
        SetPos(x, y);
        SetType(2);
        SetCenter(0.0f, -8.0f);
        Scale(spd);
        MakePacket(37, 1);
        break;
    case 7:

        SetPos(x, y);
        SetType(2);
        SetCenter(-16.0f, -8.0f);
        Scale(spd);
        MakePacket(38, 1);
        SetPos(x, y);
        SetType(2);
        SetCenter(0.0f, -8.0f);
        Scale(spd);
        MakePacket(39, 1);
        break;
    case 0:

        SetPos(x, y);
        SetType(2);
        SetCenter(-8.0f, -8.0f);
        Scale(spd);
        MakePacket(16, 1);
        break;
    case 1:
        SetPos(x, y);
        SetType(2);
        SetCenter(-8.0f, -8.0f);
        Scale(spd);
        MakePacket(17, 1);
        break;
    case 2:
        SetPos(x, y);
        SetType(2);
        SetCenter(-8.0f, -8.0f);
        Scale(spd);
        MakePacket(18, 1);
        break;
    case 3:
        SetPos(x, y);
        SetType(2);
        SetCenter(-8.0f, -8.0f);
        Scale(spd);
        MakePacket(19, 1);
        break;
    case 8:
        SetPos(x, y);
        SetType(2);
        SetCenter(-8.0f, -8.0f);
        Scale(spd);
        MakePacket(8, 1);
        break;
    case 9:
        SetPos(x, y);
        SetType(2);
        SetCenter(-8.0f, -8.0f);
        Scale(spd);
        MakePacket(9, 1);
        break;
    case 10:

        SetPos(x, y);
        SetType(1);
        SetCenter(-7.0f, -8.0f);
        Scale(spd);
        MakePacket(24, 1);
        break;
    case 11:
        SetPos(x, y);
        SetType(1);
        SetCenter(-7.0f, -8.0f);
        Scale(spd);
        MakePacket(25, 1);
        break;
    case 12:
        SetPos(x, y);
        SetType(1);
        SetCenter(-7.0f, -8.0f);
        Scale(spd);
        MakePacket(26, 1);
        break;
    case 13:
        SetPos(x, y);
        SetType(1);
        SetCenter(-7.0f, -8.0f);
        Scale(spd);
        MakePacket(27, 1);
        break;
    }

    SetCenter(0.0f, 0.0f);
}

void ccMenuWindow::DispTarget(int sn, int df)
{
    float mx;

    if (!df) {
        SetTexPos(0, 96, 6);
        SetTexelSize(16, 24);

        SetDrawSize(16.0f, 24.0f);
        MakePacket(0, 1);
        mx = 130.0f;

        if (sn) {
            float ssx;
            SetDrawSize(16.0f, 24.0f);
            MakePacket(3, 1);

            ssx = 8.0f * (sn - 1) - 10.0f;

            if (ssx > 0.0f) {
                SetDrawSize(ssx, 24.0f);
                MakePacket(4, 1);
            }

            SetDrawSize(16.0f, 24.0f);
            MakePacket(5, 1);

            mx -= 32.0f + ssx;
        }

        if (mx > 0.0f) {
            SetDrawSize(mx, 24.0f);
            MakePacket(1, 1);
        }

        SetDrawSize(16.0f, 24.0f);
        MakePacket(2, 1);
    }
    else {
        float x = dx;
        float y = dy;

        SetTexPos(64, 192, 2);
        SetTexelSize(90, 44);
        SetDrawSize(90.0f, 44.0f);
        SetPos(x, 44.0f + y);
        MakePacket(1, 1);
        SetPos(x, y);
        MakePacket(0, 1);

        SetTexPos(0, 96, 6);
        SetTexelSize(16, 24);
        SetPos(90.0f + x - 40.0f, y);
        mx = 100.0f;

        if (sn) {
            float ssx;
            ssx = 8.0f * (sn - 1) - 4.0f;
            if (ssx > 0.0f) {
                SetDrawSize(ssx, 24.0f);
                MakePacket(4, 1);
                mx -= ssx;
            }
        }

        SetDrawSize(16.0f, 24.0f);
        MakePacket(5, 1);

        if (mx > 0.0f) {
            SetDrawSize(mx, 24.0f);
            MakePacket(1, 1);
        }
        SetTexPos(40, 96, 1);
        SetTexelSize(8, 24);
        SetDrawSize(8.0f, 24.0f);
        MakePacket(0, 1);
    }
}

void ccMenuWindow::DispPageCursol(int f)
{
    SetType(1);
    if (PC_IsFixedTick()) {
        pageCursolAlpha += pageCursolAlphaCnt;
        if (pageCursolAlpha <= 0) {
            if (ccSys->GetFrameRate() == 2) {
                pageCursolAlphaCnt = 16;
            }
            else {
                pageCursolAlphaCnt = 8;
            }
            pageCursolAlpha = 0;
        }
        else if (pageCursolAlpha >= 128) {
            if (ccSys->GetFrameRate() == 2) {
                pageCursolAlphaCnt = -8;
            }
            else {
                pageCursolAlphaCnt = -4;
            }
            pageCursolAlpha = 128;
        }
    }

    if (!f) {
        float cux = 20.0f * pageCursolAlpha / 128.0f;
        float cuy = 6.0f * pageCursolAlpha / 128.0f;
        SetType(1);
        SetAlpha(pageCursolAlpha);
        SetDrawSize(cux, 20.0f);
        SetPos(dx - cux / 2.0f, dy + cuy);
        MakePacket(24, 1);
    }
    else {
        float xspd;
        float yspd;
        float x;
        float y;
        SetType(0);
        SetAlpha(pageCursolAlpha);

        xspd = 1.0 + 0.2f * pageCursolAlpha / 128.0f;
        yspd = 1.0 + 0.1f * pageCursolAlpha / 128.0f;

        x = dx;
        y = dy;

        SetPos(x, y);
        SetCenter(-27.0f, -8.0f);
        SetDrawSize(9.0f, 16.0f);
        sx *= xspd;
        sy *= yspd;
        cx *= xspd;
        cy *= yspd;
        MakePacket(26, 1);

        SetPos(x, y);
        SetCenter(-18.0f, -8.0f);
        SetDrawSize(9.0f, 16.0f);
        sx *= xspd;
        sy *= yspd;
        cx *= xspd;
        cy *= yspd;
        MakePacket(22, 1);

        SetPos(x, y);
        SetCenter(-9.0f, -8.0f);
        SetDrawSize(9.0f, 16.0f);
        sx *= xspd;
        sy *= yspd;
        cx *= xspd;
        cy *= yspd;
        MakePacket(0, 1);

        SetPos(x, y);
        SetCenter(0.0f, -8.0f);
        SetDrawSize(9.0f, 16.0f);
        sx *= xspd;
        sy *= yspd;
        cx *= xspd;
        cy *= yspd;
        MakePacket(8, 1);

        SetPos(x, y);
        SetCenter(9.0f, -8.0f);
        SetDrawSize(9.0f, 16.0f);
        sx *= xspd;
        sy *= yspd;
        cx *= xspd;
        cy *= yspd;
        MakePacket(19, 1);

        SetPos(x, y);
        SetCenter(18.0f, -8.0f);
        SetDrawSize(9.0f, 16.0f);
        sx *= xspd;
        sy *= yspd;
        cx *= xspd;
        cy *= yspd;
        MakePacket(27, 1);

        SetCenter(0.0f, 0.0f);
    }
}

void ccInitMenuWindow(ccLayer* layer)
{
    menuWin = new ccSprite;
    if (game->status != 1) {
        menuWin->SetTex("xwindow", "TEX_xwindo00", 1);
    }
    else {
        menuWin->SetTex("xwindo10", "TEX_xwindo10", 1);
    }

    menuWin->layer = layer;
}

void ccDelMenuWindow()
{
    delete menuWin;
}

ccMenuList::ccMenuList()
{
    element = 0;
    data = 0;
    prev = -1;
    select = 0;
    page = 0;
    disp = 5;
    x = 0;
    y = 0;
    sx = 0;
    sy = 0;
    dy = 0;
    my = 0;
    index = 0;
}

ccNoiz::ccNoiz()
{
    cntRn = 0;
    cntBs = 0;
    cntBsRem = 0;
    cntBr = 0;
    pcDrawRn = 0;
    pcDrawBs = 0;
    pcDrawBr = 0;
    noizLayer = new ccLayer(0xF1, sysLayer.view);
    raster = new ccRasterNoizeMenuSDM(noizLayer);
    raster->SetTex(0x380, 0);
    bsample = new ccBufferSampling;
    breverse = new ccBufferReverce;
}

ccNoiz::~ccNoiz()
{
    delete bsample;
    delete breverse;
    delete raster;
    delete noizLayer;
}

void ccNoiz::SetNoizRn(int rn)
{
    if (rn > 0) {
        cntRn = rn;
        raster->Setup();
    }
    else if (rn == 0) {
        cntRn = 0;
    }
}

void ccNoiz::SetNoizBs(int bs)
{
    if (bs > 0) {
        cntBs = bs;
        cntBsRem = 6;

        bsample->SetReflex(1.028f, 0.0f, 0x50808080);
    }
    else if (bs == 0) {
        cntBs = 0;
    }
}

void ccNoiz::SetNoizBr(int br)
{
    if (br >= 0) {
        cntBr = br;
    }
    else if (br == 0) {
        cntBr = 0;
    }
}

void ccNoiz::SetNoiz(int rn, int bs, int br)
{
    if (rn || bs || br) {
        ccSeOn(0x5E);
    }
    SetNoizRn(rn);
    SetNoizBs(bs);
    SetNoizBr(br);
}

void ccNoiz::Draw()
{
    int fixed = PC_IsFixedTick();

    ccLayer* saveLayer = ccLayer::active;
    ccLayer::active = noizLayer;
    // Noise counts are ticks; the frames between redraw what the last tick drew.
    if (fixed) {
        pcDrawRn = cntRn != 0;
        pcDrawBs = cntBs != 0;
        pcDrawBr = cntBr != 0;
    }

    if (cntRn || pcDrawRn) {
        if (fixed) {
            cntRn--;
            if (cntRn < 0) {
                cntRn = 0;
            }
        }
        raster->MakePacket();
    }

    if (cntBs || pcDrawBs) {
        if (fixed) {
            cntBs--;
            if (cntBs < 0) {
                cntBs = 0;
            }
        }

        bsample->MakePacket(noizLayer);
    }
    else if (cntBsRem) {
        int col;
        col = (cntBsRem * 80) / 6;
        col <<= 24;

        bsample->SetReflex(1.028f, 0.0f, col | 0x808080);
        bsample->MakePacket(noizLayer);
        if (fixed) {
            cntBsRem--;
        }
    }

    if (cntBr || pcDrawBr) {
        if (fixed) {
            cntBr--;
            if (cntBr < 0) {
                cntBr = 0;
            }
        }
        breverse->MakePacket();
    }
    ccLayer::active = saveLayer;
}

// Portrait stream and texture per character ID (Vol. 4 set). The last row is the player
// character before a colour is chosen.
static const char* const menuFaceTbl[][2] = {
    { "xwin_f00", "TEX_xwin_f00" }, { "xwin_f00", "TEX_xwin_f01" }, { "xwin_f00", "TEX_xwin_f02" }, { "xwin_f00", "TEX_xwin_f03" }, { "xwin_f00", "TEX_xwin_f04" },
    { "xwin_f00", "TEX_xwin_f05" }, { "xwin_f00", "TEX_xwin_f06" }, { "xwin_f00", "TEX_xwin_f07" }, { "xwin_f00", "TEX_xwin_f08" }, { "xwin_f00", "TEX_xwin_f09" },
    { "xwin_f00", "TEX_xwin_f10" }, { "xwin_f00", "TEX_xwin_f11" }, { "xwin_f00", "TEX_xwin_f12" }, { "xwin_f00", "TEX_xwin_f13" }, { "xwin_f00", "TEX_xwin_f14" },
    { "xwin_f00", "TEX_xwin_f15" }, { "xwin_f00", "TEX_xwin_f16" }, { "xwin_f00", "TEX_xwin_f17" }, { "xwin_f00", "TEX_xwin_f19" }, { "xwin_f00", "TEX_xwin_f20" },
    { "xwin_f00", "TEX_xwin_f21" }, { "xwin_f00", "TEX_xwin_f18" },
};

const char* const* ccMenuFace(int id)
{
    const int last = std::ssize(menuFaceTbl) - 1;
    if (id == 0 && !saveData->plcol) {
        id = last;
    }
    if (id < 0 || id > last) {
        id = 0;
    }
    return menuFaceTbl[id];
}

#ifdef PC_PORT
// The row of menuFaceTbl a ccMenuFace entry is (its panel texture TEX_xwin_f<row>), or -1
int PC_MenuFaceTblRow(const char* const* entry)
{
    return entry ? (int)((entry - menuFaceTbl[0]) / 2) : -1;
}
#endif

ccFacePanel::ccFacePanel(ccLayer* layer)
{
    face = new ccSprite;
    face->SetPrim(2, 0);
    face->layer = layer;

    // The player character's portrait (it follows the chosen colour)
    const char* const* tex = ccMenuFace(saveData->GetSpcParam(0)->base.id);
    face->SetTex(tex[0], tex[1], 1);

    face->SetTexPos(0, 0, 1);

    win = new ccMenuWindow;
    win->SetPrim(32, 0);
    win->layer = layer;
}

ccFacePanel::~ccFacePanel()
{
    delete win;
    delete face;
}

void ccFacePanel::Draw(float x, float y, int a)
{
    int n0;
    float hsx;
    int hp, mhp, sp, msp;
    n0 = ccKanjiStrlen(saveData->GetSpcParam(0)->base.name);

    win->SetColor(7);
    win->SetAlpha(a);

    win->SetPos(x, y);
    win->DispTarget(8, 1);

    hsx = 74.0f + x;
    win->SetTexPos(68, 128, 2);
    win->SetTexelSize(8, 16);

    win->SetDrawSize(8.0f, 25.0f);
    win->ctrl |= 0x20;
    win->SetPos(hsx, 6.0f + (24.0f + y));
    win->MakePacket(1, 1);
    win->SetPos(10.0f + hsx, 6.0f + (52.0f + y));
    win->MakePacket(1, 1);
    win->ctrl &= ~0x20;

    win->SetDrawSize(80.0f, 25.0f);
    win->SetPos(8.0f + hsx, 6.0f + (24.0f + y));
    win->MakePacket(0, 1);
    win->SetDrawSize(60.0f, 25.0f);
    win->SetPos(8.0f + (10.0f + hsx), 6.0f + (52.0f + y));
    win->MakePacket(0, 1);

    win->SetDrawSize(8.0f, 25.0f);
    win->SetPos(80.0f + (8.0f + hsx), 6.0f + (24.0f + y));
    win->MakePacket(1, 1);
    win->SetPos(60.0f + (8.0f + (10.0f + hsx)), 6.0f + (52.0f + y));
    win->MakePacket(1, 1);

    win->SetTexPos(0, 128, 1);
    win->SetDrawSize(84.0f, 16.0f);
    win->SetTexelSize(84, 16);
    win->SetPos(6.0f + hsx, 24.0f + y);
    win->MakePacket(0, 1);
    win->SetPos(6.0f + hsx, 52.0f + y);
    win->MakePacket(1, 1);

    win->SetTexPos(84, 128, 1);
    win->SetTexelSize(8, 8);

    hp = mhp = saveData->GetSpcParam(0)->maxHP;
    n0 = hp * 56 / mhp;
    win->SetDrawSize(n0, 8.0f);
    win->SetPos(84.0f + (6.0f + hsx) - 56.0f - 2.0f, 4.0f + (24.0f + y));
    win->SetColor((ulong)0x508030);
    win->SetAlpha(a);
    win->MakePacket(0, 1);
    if (n0 < 56) {
        win->SetDrawSize(56 - n0, 8.0f);
        win->SetColor(18);
        win->SetAlpha(a);
        win->MakePacket(0, 1);
    }

    sp = msp = saveData->GetSpcParam(0)->maxSP;
    n0 = sp * 56 / msp;
    win->SetDrawSize(n0, 8.0f);
    win->SetPos(84.0f + (6.0f + hsx) - 56.0f - 2.0f, 4.0f + (52.0f + y));
    win->SetColor((ulong)0x805030);
    win->SetAlpha(a);
    win->MakePacket(0, 1);
    if (n0 < 56) {
        win->SetDrawSize(56 - n0, 8.0f);
        win->SetColor(18);
        win->SetAlpha(a);
        win->MakePacket(0, 1);
    }
    win->SetColor(7);

    font->SetType(2);
    font->SetColor(22);
    font->SetAlpha(a);

    font->ccSprite::SetPos(16.0f + (6.0f + hsx) - 10.0f, 38.0f + y);

    font->MakePacketStr("---/---", 0);

    font->SetColor(22);
    font->SetAlpha(a);

    font->ccSprite::SetPos(16.0f + (6.0f + hsx) - 10.0f, 66.0f + y);

    font->MakePacketStr("---/---", 0);

    face->SetColor(7);
    face->SetAlpha(a);
    face->SetPos(x, y);
    face->SetTexelSize(96, 96);
    face->SetDrawSize(96.0f, 96.0f);
    face->MakePacket(0, 1);

    win->SendPacket();
    face->SendPacket();
}

#ifdef PC_PORT
#include "pc_text.h"
#include "source/menuwin_registry.inc" // (the asset tools' text and tables)
#endif
