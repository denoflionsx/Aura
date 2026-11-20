#ifndef TOPPAGE_H
#define TOPPAGE_H

class ccAnm;
class ccThBBSCtrl;

class ccThToppageCtrl {
public:
    /* 0x00 */ ccThBBSCtrl* m_bc;
    /* 0x04 */ ccAnm* m_anmEnter;
    /* 0x08 */ ccAnm* m_anmNeutral;
    /* 0x0C */ ccAnm* m_anmLogin;
    /* 0x10 */ ccAnm* m_anmBBS;
    /* 0x14 */ ccAnm* m_anmQuit;
    /* 0x18 */ ccAnm* m_anmCamera;
    /* 0x1C */ ccAnm* m_anmCommand;
    /* 0x20 */ ccAnm* m_anmBBSNew;
    /* 0x24 */ ccAnm* m_anmNew;
    /* 0x28 */ int m_mode;
    /* 0x2C */ int m_exit;
    /* 0x30 */ int m_start;
    /* 0x34 */ int m_cmd;
    /* 0x38 */ int m_actProccess;
    /* 0x3C */ int m_actCount;
    /* 0x40 */ int m_bBBSNew;

    ccThToppageCtrl();
    ~ccThToppageCtrl();
    void Init();
    void _ChangeMode(int mode);
    void _SetCommand(int cmd);
    int _GetCommand();
    void Main();
    void _Enter();
    void _Normal();
    void _Exit();
    void _BBS();
}; /* size 0x44 */
#ifndef PC_PORT
typedef char check_size_ccThToppageCtrl[sizeof(ccThToppageCtrl) == 0x44 ? 1 : -1];
#endif

void ccAddRequestFileListToppage();
void ccThToppageDelete(void* data);
void ccThToppage(void* data);
unsigned char ccIsKeyRepeat(unsigned int key, unsigned int interval);

#endif
