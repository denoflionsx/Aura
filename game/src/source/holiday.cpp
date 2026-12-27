#include <cstring>
#include "source/holiday.h"
#include "source/new_year.h"

#include "source/camera.h"
#include "source/player.h"
#include "source/world_man.h"

#include "system/libcc3d.h"
#include "system/libccs.h"
#include "system/libhit.h"
#include "system/ringbuff.h"
#include "system/syshelper.h"
#include "system/syslayer.h"
#include "system/system.h"

#include "libvu0.h"
#include "math.h"
#include "pc_holiday.h"
#include "pc_timestep.h"
#include <iterator>
#include <vector>

bool PC_HolidaySet(void* out, unsigned int* size, bool crisis); // port/ps2/holiday_set.cpp: the models' CCS file (the crisis towns')
bool PC_HolidayHat(void* out, unsigned int* size, int hat); // a hat's (HOLIDAY_HAT::Wearer)
bool PC_HolidayPaints(); // port/ps2/holiday_textures.cpp: the town's textures are in season too

void PC_Capture_Surfaces(const ccModel& model, const ccDrawModelParam& parameters); // port/game/lighting.cpp
extern bool PC_CaptureSurfaces;

namespace {

struct Place {
    const char* model;
    float x, y, z;
    float turn; // degrees, about z
    float size = 1.0f;
};

// Mac Anu. The main street is 1200 wide (x -600 to 600) on ground at 300, between the gate's steps
// and the bridge and again south of it; the church's square is at 300 around (0, -5450). What
// stands on the ground keeps off the paths the town's people walk (town01's DMY_marker positions)
// and off its story scenes' marks (DMY_marker_ev).
const Place kMacAnuWinter[] = {
    { "MDL_lights", 0.0f, 2420.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, 2760.0f, 930.0f, 176.8f },
    { "MDL_lights", 0.0f, 3100.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, 3440.0f, 930.0f, 176.8f },
    { "MDL_lights", 0.0f, 3780.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, -2420.0f, 930.0f, 3.2f },
    { "MDL_lights", 0.0f, -2720.0f, 930.0f, 176.8f },
    { "MDL_lights", 0.0f, -3020.0f, 930.0f, 3.2f },
    { "MDL_wreath", -600.0f, 2600.0f, 600.0f, 90.0f },
    { "MDL_wreath", -600.0f, 2950.0f, 600.0f, 90.0f },
    { "MDL_wreath", 600.0f, 2600.0f, 600.0f, 270.0f },
    { "MDL_wreath", 600.0f, 2950.0f, 600.0f, 270.0f },
    { "MDL_wreath", -600.0f, -2600.0f, 600.0f, 90.0f },
    { "MDL_wreath", -600.0f, -2950.0f, 600.0f, 90.0f },
    { "MDL_wreath", 600.0f, -2600.0f, 600.0f, 270.0f },
    { "MDL_wreath", 600.0f, -2950.0f, 600.0f, 270.0f },
    { "MDL_tree", -510.0f, 2340.0f, 300.0f, 12.0f },
    { "MDL_tree", 510.0f, 2340.0f, 300.0f, 338.0f },
    { "MDL_tree", -510.0f, -2340.0f, 300.0f, 165.0f },
    { "MDL_tree", 510.0f, -2340.0f, 300.0f, 197.0f },
    { "MDL_snowman", 525.0f, 3250.0f, 300.0f, -70.0f },
    { "MDL_bigtree", 0.0f, -5300.0f, 300.0f, 0.0f },
};

// Dun Loireag: five islands, flat at 0, their edges a drop. Grunties race over it too: what's solid
// keeps off the lines between town02's markers, which its people and the racers follow. Where a bridge
// comes to an island, a string of lights between two posts (their collars are 700 up, at size 1). The
// wreaths hang on the shops' fronts, either side of their signs.
const Place kDunLoireagWinter[] = {
    { "MDL_lights", 0.0f, 2920.0f, 602.0f, 0.0f, 0.833f },
    { "MDL_post", -500.0f, 2920.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_post", 500.0f, 2920.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_lights", 2900.0f, 1800.0f, 602.0f, 270.0f, 0.833f },
    { "MDL_post", 2900.0f, 1300.0f, 0.0f, 270.0f, 0.86f },
    { "MDL_post", 2900.0f, 2300.0f, 0.0f, 270.0f, 0.86f },
    { "MDL_lights", -1000.0f, 0.0f, 602.0f, 90.0f, 0.833f },
    { "MDL_post", -1000.0f, -500.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_post", -1000.0f, 500.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_lights", 1000.0f, -3000.0f, 602.0f, 270.0f, 0.833f },
    { "MDL_post", 1000.0f, -3500.0f, 0.0f, 270.0f, 0.86f },
    { "MDL_post", 1000.0f, -2500.0f, 0.0f, 270.0f, 0.86f },
    { "MDL_lights", -1000.0f, -6000.0f, 602.0f, 90.0f, 0.9f },
    { "MDL_post", -1000.0f, -6540.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_post", -1000.0f, -5460.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_bigtree", 430.0f, 0.0f, 0.0f, 20.0f },
    { "MDL_snowbeast", -1700.0f, -6230.0f, 0.0f, 65.0f },
    { "MDL_tree", -1150.0f, 3450.0f, 0.0f, 12.0f },
    { "MDL_tree", 1150.0f, 3450.0f, 0.0f, 338.0f },
    { "MDL_tree", -520.0f, 5400.0f, 0.0f, 200.0f, 1.3f },
    { "MDL_tree", 520.0f, 5400.0f, 0.0f, 25.0f, 1.3f },
    { "MDL_tree", 4650.0f, 250.0f, 0.0f, 40.0f, 1.2f },
    { "MDL_tree", -1350.0f, 850.0f, 0.0f, 70.0f },
    { "MDL_tree", -2750.0f, -1700.0f, 0.0f, 310.0f, 1.2f },
    { "MDL_tree", 1450.0f, -2150.0f, 0.0f, 300.0f },
    { "MDL_tree", 3400.0f, -4720.0f, 0.0f, 15.0f, 1.2f },
    { "MDL_tree", -4500.0f, -4900.0f, 0.0f, 330.0f, 1.4f },
    { "MDL_wreath", -1300.0f, 110.0f, 425.0f, 90.0f },
    { "MDL_wreath", -1300.0f, 490.0f, 425.0f, 90.0f },
    { "MDL_wreath", -4090.0f, -1100.0f, 425.0f, 0.0f },
    { "MDL_wreath", -3710.0f, -1100.0f, 425.0f, 0.0f },
    { "MDL_wreath", 1300.0f, -2890.0f, 425.0f, 270.0f },
    { "MDL_wreath", 1300.0f, -2510.0f, 425.0f, 270.0f },
    { "MDL_wreath", 3710.0f, -4100.0f, 425.0f, 0.0f },
    { "MDL_wreath", 4090.0f, -4100.0f, 425.0f, 0.0f },
    { "MDL_wreath", 3100.0f, 1910.0f, 425.0f, 270.0f },
    { "MDL_wreath", 3100.0f, 2290.0f, 425.0f, 270.0f },
};

// Carmina Gadelica, a city at night. Its streets are 1200 wide and flat at 0, a pillar every 1200 along
// their walls: the north-south one from the shop at y 10300 to the plaza at -3600, the west one at
// y 6000. The big tree is behind the south plaza, the snowmen at the east end. Solid things keep off
// the Grunty races' paths (town03's DMY_markers).
const Place kCarminaGadelicaWinter[] = {
    { "MDL_lights", 0.0f, -2400.0f, 602.0f, 0.0f, 0.9f },
    { "MDL_post", -540.0f, -2400.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_post", 540.0f, -2400.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_lights", 0.0f, 1200.0f, 602.0f, 0.0f, 0.9f },
    { "MDL_post", -540.0f, 1200.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_post", 540.0f, 1200.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_lights", 0.0f, 3600.0f, 602.0f, 0.0f, 0.9f },
    { "MDL_post", -540.0f, 3600.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_post", 540.0f, 3600.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_lights", 0.0f, 7200.0f, 602.0f, 0.0f, 0.9f },
    { "MDL_post", -540.0f, 7200.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_post", 540.0f, 7200.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_lights", -2400.0f, 6000.0f, 602.0f, 90.0f, 0.9f },
    { "MDL_post", -2400.0f, 5460.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_post", -2400.0f, 6540.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_lights", -4800.0f, 6000.0f, 602.0f, 90.0f, 0.9f },
    { "MDL_post", -4800.0f, 5460.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_post", -4800.0f, 6540.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_bigtree", 0.0f, -4290.0f, 0.0f, 20.0f },
    { "MDL_tree", -540.0f, 8830.0f, 0.0f, 12.0f, 1.1f },
    { "MDL_tree", 540.0f, 8830.0f, 0.0f, 338.0f, 1.1f },
    { "MDL_tree", -4160.0f, 5430.0f, 0.0f, 70.0f },
    { "MDL_tree", -3040.0f, 5430.0f, 0.0f, 200.0f },
    { "MDL_tree", -4160.0f, 6570.0f, 0.0f, 310.0f },
    { "MDL_tree", -3040.0f, 6570.0f, 0.0f, 25.0f },
    { "MDL_tree", 560.0f, 5440.0f, 0.0f, 40.0f },
    { "MDL_tree", 560.0f, 6560.0f, 0.0f, 300.0f },
    { "MDL_tree", -5330.0f, 5460.0f, 0.0f, 15.0f },
    { "MDL_tree", -5330.0f, 6540.0f, 0.0f, 330.0f },
    { "MDL_snowman", 3600.0f, -4320.0f, 0.0f, 170.0f },
    { "MDL_snowman", 3740.0f, -4300.0f, 0.0f, 200.0f, 0.75f },
    { "MDL_snowman", 3470.0f, -4330.0f, 0.0f, 150.0f, 0.55f },
    { "MDL_wreath", -405.0f, 10272.0f, 360.0f, 0.0f },
    { "MDL_wreath", 405.0f, 10272.0f, 360.0f, 0.0f },
    { "MDL_wreath", -4005.0f, 7870.0f, 360.0f, 0.0f },
    { "MDL_wreath", -3195.0f, 7870.0f, 360.0f, 0.0f },
    { "MDL_wreath", -4005.0f, 4130.0f, 360.0f, 180.0f },
    { "MDL_wreath", -3195.0f, 4130.0f, 360.0f, 180.0f },
    { "MDL_wreath", -6668.0f, 5595.0f, 360.0f, 90.0f },
    { "MDL_wreath", -6668.0f, 6405.0f, 360.0f, 90.0f },
    { "MDL_wreath", 1870.0f, 5595.0f, 360.0f, 270.0f },
    { "MDL_wreath", 1870.0f, 6405.0f, 360.0f, 270.0f },
};

// Fort Ouph. Six round terraces, their ground at 0 (the middle one, 2300 in radius), -200 (the gate's
// at y 6600, the weapon and fairy shops') and -400 (the item and magic shops', the ranch's), 1800 in
// radius but the middle one, with sloping bridges 600 wide between them. The lights hang at the
// bridges' ends, on the terraces. Solid things keep off the Grunty races' paths (town04's DMY_markers).
const Place kFortOuphWinter[] = {
    { "MDL_lights", 0.0f, 5050.0f, 402.0f, 180.0f, 0.833f },
    { "MDL_post", -500.0f, 5050.0f, -200.0f, 180.0f, 0.86f },
    { "MDL_post", 500.0f, 5050.0f, -200.0f, 180.0f, 0.86f },
    { "MDL_lights", -1336.0f, 7386.0f, 402.0f, 60.0f, 0.833f },
    { "MDL_post", -1083.0f, 7817.0f, -200.0f, 60.0f, 0.86f },
    { "MDL_post", -1590.0f, 6955.0f, -200.0f, 60.0f, 0.86f },
    { "MDL_lights", 1336.0f, 7386.0f, 402.0f, 300.0f, 0.833f },
    { "MDL_post", 1590.0f, 6955.0f, -200.0f, 300.0f, 0.86f },
    { "MDL_post", 1083.0f, 7817.0f, -200.0f, 300.0f, 0.86f },
    { "MDL_lights", 0.0f, 2080.0f, 602.0f, 0.0f, 0.833f },
    { "MDL_post", 500.0f, 2080.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_post", -500.0f, 2080.0f, 0.0f, 0.0f, 0.86f },
    { "MDL_lights", 0.0f, -2080.0f, 602.0f, 180.0f, 0.833f },
    { "MDL_post", -500.0f, -2080.0f, 0.0f, 180.0f, 0.86f },
    { "MDL_post", 500.0f, -2080.0f, 0.0f, 180.0f, 0.86f },
    { "MDL_lights", 2080.0f, 0.0f, 602.0f, 270.0f, 0.833f },
    { "MDL_post", 2080.0f, -500.0f, 0.0f, 270.0f, 0.86f },
    { "MDL_post", 2080.0f, 500.0f, 0.0f, 270.0f, 0.86f },
    { "MDL_lights", -2080.0f, 0.0f, 602.0f, 90.0f, 0.833f },
    { "MDL_post", -2080.0f, 500.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_post", -2080.0f, -500.0f, 0.0f, 90.0f, 0.86f },
    { "MDL_lights", 0.0f, -6250.0f, 202.0f, 0.0f, 0.833f },
    { "MDL_post", 500.0f, -6250.0f, -400.0f, 0.0f, 0.86f },
    { "MDL_post", -500.0f, -6250.0f, -400.0f, 0.0f, 0.86f },
    { "MDL_bigtree", 1500.0f, 1650.0f, 0.0f, 20.0f },
    { "MDL_bigtree", -1550.0f, -1600.0f, 0.0f, 110.0f },
    { "MDL_tree", -1580.0f, 1580.0f, 0.0f, 15.0f, 1.2f },
    { "MDL_tree", 1580.0f, -1580.0f, 0.0f, 200.0f, 1.2f },
    { "MDL_tree", -5128.0f, 850.0f, -200.0f, 40.0f, 1.1f },
    { "MDL_tree", -5128.0f, -850.0f, -200.0f, 300.0f, 1.1f },
    { "MDL_tree", 5128.0f, 850.0f, -200.0f, 70.0f, 1.1f },
    { "MDL_tree", 5128.0f, -850.0f, -200.0f, 330.0f, 1.1f },
    { "MDL_tree", -4225.0f, 8085.0f, -400.0f, 20.0f, 1.1f },
    { "MDL_tree", -5975.0f, 8085.0f, -400.0f, 250.0f, 1.1f },
    { "MDL_tree", 4225.0f, 8085.0f, -400.0f, 140.0f, 1.1f },
    { "MDL_tree", 5975.0f, 8085.0f, -400.0f, 190.0f, 1.1f },
    { "MDL_tree", 1104.0f, -6574.0f, -400.0f, 12.0f, 1.1f },
    { "MDL_tree", -1104.0f, -6574.0f, -400.0f, 338.0f, 1.1f },
    { "MDL_tree", 1515.0f, 5725.0f, -200.0f, 60.0f, 1.1f },
    { "MDL_tree", -1515.0f, 5725.0f, -200.0f, 280.0f, 1.1f },
    { "MDL_snowman", 560.0f, 1620.0f, 0.0f, 170.0f },
    { "MDL_snowman", -380.0f, 8330.0f, -200.0f, 15.0f },
    { "MDL_snowbeast", -550.0f, -9310.0f, -400.0f, 150.0f },
    { "MDL_wreath", -340.0f, 1235.0f, 300.0f, 180.0f },
    { "MDL_wreath", 340.0f, 1235.0f, 300.0f, 180.0f },
    { "MDL_wreath", 6010.0f, -400.0f, 110.0f, 304.0f },
    { "MDL_wreath", -6010.0f, -400.0f, 110.0f, 56.0f },
    { "MDL_wreath", -5500.0f, 8945.0f, -90.0f, 326.0f },
    { "MDL_wreath", 4700.0f, 8945.0f, -90.0f, 326.0f },
    { "MDL_wreath", 6010.0f, 400.0f, 110.0f, 236.0f },
    { "MDL_wreath", -6010.0f, 400.0f, 110.0f, 124.0f },
    { "MDL_wreath", -4700.0f, 8945.0f, -90.0f, 34.0f },
    { "MDL_wreath", 5500.0f, 8945.0f, -90.0f, 34.0f },
};

// Net Slum. Flat, its ground at 0, between walls 900 and more high: the lights hang from wall to wall
// across its streets, or along the walls behind the shops and the gate. Solid things keep off the
// Grunty races' paths (town05's DMY_markers). The corrupted story has no town of its own here.
const Place kNetSlumWinter[] = {
    { "MDL_lights", -1389.0f, -1400.0f, 620.0f, 0.0f, 0.68f },
    { "MDL_lights", -1389.0f, -400.0f, 620.0f, 0.0f, 1.18f },
    { "MDL_lights", -2849.0f, 3300.0f, 620.0f, 0.0f, 1.25f },
    { "MDL_lights", 600.0f, 3300.0f, 620.0f, 0.0f, 1.5f },
    { "MDL_lights", -1725.0f, 4990.0f, 620.0f, 0.0f, 0.9f },
    { "MDL_lights", 600.0f, -5060.0f, 640.0f, 180.0f, 0.9f },
    { "MDL_lights", -325.0f, 40.0f, 620.0f, 180.0f, 0.55f },
    { "MDL_bigtree", 350.0f, 2300.0f, 0.0f, 20.0f },
    { "MDL_bigtree", -2500.0f, 2500.0f, 0.0f, 110.0f },
    { "MDL_bigtree", 1250.0f, -4850.0f, 0.0f, 60.0f },
    { "MDL_tree", -2850.0f, 1050.0f, 0.0f, 15.0f, 1.1f },
    { "MDL_tree", 500.0f, 700.0f, 0.0f, 200.0f, 1.1f },
    { "MDL_tree", -1950.0f, -800.0f, 0.0f, 40.0f, 1.1f },
    { "MDL_tree", 1600.0f, -3200.0f, 0.0f, 300.0f, 1.1f },
    { "MDL_tree", -780.0f, -2870.0f, 0.0f, 70.0f, 1.1f },
    { "MDL_tree", -1400.0f, -2600.0f, 0.0f, 330.0f, 1.1f },
    { "MDL_tree", -600.0f, 4700.0f, 0.0f, 20.0f, 1.1f },
    { "MDL_tree", 300.0f, 4600.0f, 0.0f, 250.0f, 1.1f },
    { "MDL_tree", 0.0f, -4850.0f, 0.0f, 140.0f, 1.1f },
    { "MDL_tree", -2750.0f, 4400.0f, 0.0f, 190.0f, 1.1f },
    { "MDL_snowman", -2300.0f, 1200.0f, 0.0f, 60.0f },
    { "MDL_snowman", 0.0f, -3800.0f, 0.0f, 60.0f },
    { "MDL_snowbeast", -150.0f, 1500.0f, 0.0f, 330.0f },
    { "MDL_wreath", -150.0f, 8.0f, 330.0f, 180.0f },
    { "MDL_wreath", -450.0f, 8.0f, 330.0f, 180.0f },
    { "MDL_wreath", 1492.0f, 3300.0f, 330.0f, 270.0f },
    { "MDL_wreath", 1492.0f, 2850.0f, 330.0f, 270.0f },
    { "MDL_wreath", -3590.0f, 2700.0f, 330.0f, 90.0f },
    { "MDL_wreath", -1650.0f, 5092.0f, 330.0f, 0.0f },
    { "MDL_wreath", -1350.0f, 5092.0f, 330.0f, 0.0f },
    { "MDL_wreath", 150.0f, -5092.0f, 330.0f, 180.0f },
    { "MDL_wreath", 1050.0f, -5090.0f, 330.0f, 180.0f },
};

// The root towns that have decorations, by their number; fog: their sky's, with snow in it (R | G << 8 | B << 16).
struct Town {
    const Place* places;
    size_t count;
    unsigned int fog;
};
const Town kWinterTowns[] = {
    { kMacAnuWinter, std::size(kMacAnuWinter), 0x4C | (0x50 << 8) | (0x66 << 16) },
    { kDunLoireagWinter, std::size(kDunLoireagWinter), 0xB8 | (0xC6 << 8) | (0xD8 << 16) },
    { kCarminaGadelicaWinter, std::size(kCarminaGadelicaWinter), 0x12 | (0x1A << 8) | (0x2A << 16) },
    { kFortOuphWinter, std::size(kFortOuphWinter), 0x8C | (0x92 << 8) | (0xA6 << 16) },
    { kNetSlumWinter, std::size(kNetSlumWinter), 0x86 | (0xA2 << 8) | (0xBE << 16) },
};

struct DecorDrawScratch {
    sceVu0FMATRIX local_world;
    ccDrawModelParam param;
};

void SetParam(DecorDrawScratch* s, float transparency = 1.0f)
{
    s->param.modifier = 0;
    s->param.local_world = (float (*)[4][4])s->local_world;
    s->param.layer = ccLayer::active;
    s->param.view = s->param.layer->view;
    s->param.env = ccDrawEnv::active;
    s->param.transparency = transparency;
    s->param.tex1 = *(ulong*)&s->param.env->tex1;
    s->param.prim = 0x2C;
}

void DrawAt(ccModel* model, DecorDrawScratch* s, float transparency = 1.0f)
{
    SetParam(s, transparency);
    model->Draw(&s->param);
}

// Decoded from memory, as a file read whole is (filelib.cpp). Frees the file.
ccStream* Decoded(char* file, unsigned int size)
{
    ccStreamReader* reader = new ccStreamReader;
    reader->OpenDataSize(file, size);
    ccStream* ccs = new ccStream(reader);
    ccs->DecodeSetup();
    delete reader;
    ccs->reader = 0;
    ccs->readBuff = 0;
    ccFree(file);
    return ccs;
}

struct Decor {
    ccModel* model;
    sceVu0FMATRIX matrix;
};

constexpr int kFlakes = 260;
constexpr float kFlakeBox = 2600.0f;   // the snow falls in a box this wide around the player
constexpr float kFlakeTop = 1100.0f;   // from this high over the player
constexpr float kFlakeBottom = 400.0f; // to this far under (the bridge is 600 over the canal's banks)
constexpr float kDrawDistance = 6500.0f;

struct Flake {
    ccEff* eff;
    float pos[3];
    float speed, swing, phase;
};

// Aura's own random numbers: the game's are for the game (a town's people draw on them).
unsigned int g_seed = 0x2545F491u;
float Random()
{
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return static_cast<float>(g_seed >> 8) / 16777216.0f;
}

float Wrap(float v, float centre)
{
    float d = v - centre;
    d -= kFlakeBox * floorf(d / kFlakeBox + 0.5f);
    return centre + d;
}

void Scale(sceVu0FMATRIX m, float size)
{
    m[0][0] = m[1][1] = m[2][2] = size;
}

} // namespace

struct HOLIDAY::Impl {
    const Town* town = nullptr;
    bool crisis = false;
    size_t torn = 0;          // the decoration out of its place for a moment (the crisis towns)
    float tear = -120.0f;     // how long it still is, or (below 0) until the next, in frames
    float off[3] = {};
    ccStream* ccs = nullptr;
    std::vector<Decor> decor;
    std::vector<Flake> flakes;
    NEW_YEAR* new_year = nullptr;
};

HOLIDAY::HOLIDAY()
    : impl(new Impl)
{
}

HOLIDAY* HOLIDAY::Create(int town, bool crisis)
{
    if (town < 0 || town >= std::ssize(kWinterTowns) || imoq_holiday() != PC_HOLIDAY_WINTER) {
        return nullptr;
    }
    unsigned int size = 0;
    if (!PC_HolidaySet(nullptr, &size, crisis)) {
        return nullptr;
    }
    char* file = static_cast<char*>(ccMemalign(0x40, size));
    if (!PC_HolidaySet(file, &size, crisis)) {
        ccFree(file);
        return nullptr;
    }

    HOLIDAY* h = new HOLIDAY;
    h->impl->town = &kWinterTowns[town];
    h->impl->crisis = crisis;
    h->impl->ccs = Decoded(file, size);

    for (size_t i = 0; i < h->impl->town->count; i++) {
        const Place& p = h->impl->town->places[i];
        Decor d;
        d.model = new ccModel((ccModelChunk*)h->impl->ccs->GetChunkAdrsF(p.model, 0));
        sceVu0FVECTOR pos = { p.x, p.y, p.z, 1.0f };
        sceVu0UnitMatrix(d.matrix);
        if (d.model->hit) { // (upright prisms: their place is enough)
            sceVu0FMATRIX hm;
            sceVu0UnitMatrix(hm);
            Scale(hm, p.size);
            sceVu0TransMatrix(hm, hm, pos);
            d.model->SetHitMatrix(hm);
            d.model->hit->HitEnable(0);
        }
        Scale(d.matrix, p.size);
        sceVu0RotMatrixZ(d.matrix, d.matrix, p.turn * (3.14159265f / 180.0f));
        sceVu0TransMatrix(d.matrix, d.matrix, pos);
        h->impl->decor.push_back(d);
    }
    for (int i = 0; i < kFlakes; i++) {
        Flake f;
        f.eff = new ccEff((ccEffChunk*)h->impl->ccs->GetChunkAdrsF(crisis && i % 4 < 2 ? (i % 4 ? "EFF_flake2" : "EFF_flake3") : i % 3 ? "EFF_flake0" : "EFF_flake1", 0), 1);
        f.eff->scaleX = f.eff->scaleY = (i % 3 ? 0.7f : 1.1f) + 0.7f * Random();
        f.eff->rotate = crisis && i % 4 < 2 ? 0.0f : 6.2831853f * Random(); // (digits stand upright)
        f.pos[0] = kFlakeBox * Random();
        f.pos[1] = kFlakeBox * Random();
        f.pos[2] = (kFlakeTop + kFlakeBottom) * Random(); // (Draw brings them all around the player, who isn't there yet)
        f.speed = 2.6f + 2.4f * Random();
        f.swing = 0.6f + 1.2f * Random();
        f.phase = 6.2831853f * Random();
        h->impl->flakes.push_back(f);
    }
    if (!crisis) {
        h->impl->new_year = new NEW_YEAR((ccEffChunk*)h->impl->ccs->GetChunkAdrsF("EFF_flake0", 0));
    }
    return h;
}

HOLIDAY::~HOLIDAY()
{
    delete impl->new_year;
    for (Flake& f : impl->flakes) {
        delete f.eff;
    }
    for (Decor& d : impl->decor) {
        delete d.model;
    }
    delete impl->ccs;
    delete impl;
}

unsigned int HOLIDAY::FogColor(unsigned int own) const
{
    if (!Overcast()) {
        return own;
    }
    return impl->town->fog;
}

bool HOLIDAY::Overcast() const
{
    return PC_HolidayPaints() && !impl->crisis;
}

void HOLIDAY::Draw()
{
    sceVu0FVECTOR cam;
    cameraGetPos(cam, camID);

    const float dt = PC_DtScale();
    if (impl->crisis && !impl->decor.empty()) {
        if (impl->tear > 0.0f) {
            impl->tear -= dt;
            if (impl->tear <= 0.0f) {
                impl->tear = -20.0f - 70.0f * Random();
            }
        }
        else if ((impl->tear += dt) >= 0.0f) {
            impl->torn = static_cast<size_t>(Random() * static_cast<float>(impl->decor.size())) % impl->decor.size();
            impl->tear = 3.0f + 6.0f * Random();
            for (float& o : impl->off) {
                o = 60.0f * (Random() - 0.5f);
            }
        }
    }

    for (Decor& d : impl->decor) {
        const float x = cam[0] - d.matrix[3][0], y = cam[1] - d.matrix[3][1];
        const bool far = x * x + y * y > kDrawDistance * kDrawDistance;
        const bool torn = impl->tear > 0.0f && &d == &impl->decor[impl->torn];
        DecorDrawScratch* s = static_cast<DecorDrawScratch*>(ccSpadAlloc(sizeof(DecorDrawScratch)));
        sceVu0CopyMatrix(s->local_world, d.matrix);
        if (far || torn) {
            // The town's light is worked out again whenever what stands in it changes: one too far
            // to draw, or out of its place for a moment, counts as standing there.
            SetParam(s);
            PC_Capture_Surfaces(*d.model, s->param);
        }
        if (far) {
            ccSpadFree(s);
            continue;
        }
        if (torn) { // sheared aside
            for (int k = 0; k < 3; k++) {
                s->local_world[3][k] += impl->off[k] * 0.5f;
            }
            s->local_world[2][0] += impl->off[0] / 90.0f;
            s->local_world[2][1] += impl->off[1] / 90.0f;
        }
        PC_CaptureSurfaces = !torn;
        DrawAt(d.model, s);
        PC_CaptureSurfaces = true;
        ccSpadFree(s);
    }

    if (!plw.pw) {
        return;
    }
    const float* centre = plw.pw->pos;
    for (Flake& f : impl->flakes) {
        f.phase += 0.04f * dt;
        if (f.phase > 6.2831853f) {
            f.phase -= 6.2831853f;
        }
        f.pos[0] = Wrap(f.pos[0] + (f.swing * cosf(f.phase) + 0.8f) * dt, centre[0]);
        f.pos[1] = Wrap(f.pos[1] + f.swing * sinf(f.phase * 2.0f) * 0.5f * dt, centre[1]);
        f.pos[2] -= f.speed * dt;
        const float span = kFlakeTop + kFlakeBottom;
        const float up = f.pos[2] - (centre[2] - kFlakeBottom);
        if (up < 0.0f || up > span) {
            f.pos[2] -= span * floorf(up / span);
        }
        f.eff->Draw(f.pos, 0);
    }
    if (impl->new_year) {
        impl->new_year->Draw();
    }
}

HOLIDAY_HAT::HOLIDAY_HAT(ccStream* stream, const char* name)
    : ccs(stream)
    , model(new ccModel((ccModelChunk*)stream->GetChunkAdrsF(name, 0)))
{
}

HOLIDAY_HAT* HOLIDAY_HAT::Create(Wearer wearer)
{
    unsigned int bytes = 0;
    if (imoq_holiday() != PC_HOLIDAY_WINTER || !PC_HolidayHat(nullptr, &bytes, wearer)) {
        return nullptr;
    }
    char* file = static_cast<char*>(ccMemalign(0x40, bytes));
    if (!PC_HolidayHat(file, &bytes, wearer)) {
        ccFree(file);
        return nullptr;
    }
    HOLIDAY_HAT* hat = new HOLIDAY_HAT(Decoded(file, bytes), wearer == Aura ? "MDL_aurahat" : "MDL_hat");
    // Over the eyebrows, or the fringe. Grandpa has Monsieur's head, larger and set forward a little.
    static constexpr float kEdges[][4] = { { 0.0f, 0.0f, 130.0f, 1.0f }, { 0.0f, -2.54f, 165.1f, 1.27f }, { 0.0f, -4.0f, 13.0f, 1.0f } };
    std::memcpy(hat->edge, kEdges[wearer], sizeof hat->edge);
    hat->size = kEdges[wearer][3];
    return hat;
}

HOLIDAY_HAT::~HOLIDAY_HAT()
{
    delete model;
    delete ccs;
}

// It stretches and turns with the wearer.
void HOLIDAY_HAT::Draw(const sceVu0FMATRIX wearer, float transparency)
{
    DecorDrawScratch* s = static_cast<DecorDrawScratch*>(ccSpadAlloc(sizeof(DecorDrawScratch)));
    sceVu0CopyMatrix(s->local_world, const_cast<float(*)[4]>(wearer));
    for (int k = 0; k < 3; k++) {
        s->local_world[3][k] += wearer[0][k] * edge[0] + wearer[1][k] * edge[1] + wearer[2][k] * edge[2];
        for (int row = 0; row < 3; row++) {
            s->local_world[row][k] *= size;
        }
    }
    DrawAt(model, s, transparency);
    ccSpadFree(s);
}

namespace {
HOLIDAY_HAT* scene_hat;

bool SceneHas(const ccStream* part, const char* name)
{
    for (unsigned int i = 0; i < part->chunkIndexNum; i++) {
        if (!std::strcmp(part->chunkIndex[i].name, name)) {
            return true;
        }
    }
    return false;
}
} // namespace

void PC_SceneHat(ccStream* part)
{
    if (!part || !SceneHas(part, "EXT_caurhedn0")) {
        delete scene_hat;
        scene_hat = nullptr;
        return;
    }
    if (!scene_hat && !(scene_hat = HOLIDAY_HAT::Create(HOLIDAY_HAT::Aura))) {
        return;
    }
    // Volume 4's body holds the same head from a lower point.
    const bool lower = SceneHas(part, "OBJ_t0aur2 head");
    scene_hat->edge[1] = lower ? -3.4f : -4.0f;
    scene_hat->edge[2] = lower ? 3.6f : 13.0f;
}

// Each object of a cutscene, drawn (libcc3d.cpp): her face takes the hat with it.
void PC_DrawSceneHat(const ccObj* obj, float transparency)
{
    if (scene_hat && obj->index && !std::strcmp(obj->index->name, "EXT_caurhedn0")) {
        scene_hat->Draw(obj->lwMatrix, transparency);
    }
}
