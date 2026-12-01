#ifndef TESTHOOK_H
#define TESTHOOK_H

// Control block for automated testing in an emulator: an external driver (tools/pcsx2_test.py,
// over PCSX2's PINE interface) finds `ccTestHook` by symbol, writes `magic` to arm it, and then
// reads progress and issues commands. Normal play never arms it, so none of this runs.
namespace imoq {

inline constexpr unsigned int kTestHookMagic = 0x54534554; // "TEST"

enum class TestBoot : int {
    Normal = 0,
    NewGame = 1, // skip the logo, title menu and name entry; start a new game
    LoadSlot = 2, // skip the logo and title menu; load bootSlot from bootVolume's save directory
};

enum class TestCommand : int {
    None = 0,
    Save = 1, // writes the test slot (never a player's); 1 saved, -24 not where a player can save (field, dungeon)
    Load = 2, // arg: slot on memory card port 0
    SaveExtCheck = 3, // round-trips extension data through the test slot
    Warp = 4, // arg: Chaos Gate word IDs w0 | w1 << 10 | w2 << 20; from inside The World
    EnterWorld = 5, // from the desktop: log in to The World at the last town, as the top page does
    EnterDungeon = 6, // in a field: touch its door (its dungeon, or a block field's other block)
    GotoRoom = 7, // in a dungeon: walk one room toward room arg through the doors (2), or 1 once there
    CheckFloor = 8, // result 1 when there is ground under the player, 0 over the void
    GiveItem = 9, // arg: category << 16 | item ID; adds one to the in-memory save
    OpenMenu = 10, // arg: MenuId to open, as the game control's buttons request it
    LogOut = 11, // from The World: return to the desktop; arg 1: Gate Out to the top page instead
    SaveFormatCheck = 12, // save extension encoding checks, without card access
    AllocCensus = 14, // arg: first | last << 16 tracking cycles; reports their live allocations
    DataDrain =
        15, // Data Drain on the enemy Attack has held on for 3 swings, if its protect is broken (a Data Bug or a boss: the debug build kills others at once); 0 otherwise
    // Beside the nearest unopened magic portal. In a dungeon, this floor's in the order the rooms
    // connect, rooms that start an event last; result 2 when it walked one room toward the next
    // portal; 3 while a message or menu is up. Arg 0: the area's own portals, 1: any, 2: only those a
    // scene brought; | 8: also into rooms that start an event; | 16: every magic circle not yet
    // finished, its room loaded or not (both for a quest that needs every portal). 0: none left.
    GotoPortal = 16,
    // Story actions for a scenario runner. Each does what the game's own menu does for the player
    // (mail viewer, BBS, top page, Member Address, Chaos Gate), with the same preconditions.
    ReadMail = 17, // desktop: open delivered mail arg; result 0 when it is not delivered
    ReadBbs = 18, // top page: read BBS post (thread << 16 | post); result 0 when it is not posted
    Operate = 19, // a player operation (desktop icon, top page entry, menu); result 0 if an event refuses it
    TalkTo = 20, // action button on target (type << 16 | code); result 1 when an event takes it, 2 when not
    AddMember = 21, // Member Address: invite character arg into the party; 3 while the last invite is still loading, 1 if already along, 0 if not possible
    ChaosGate = 22, // in a town: enter words w0 | w1 << 10 | w2 << 20; 1 transferring, 2 gate hack menu opened (a protected area), 0 refused
    EventPoint = 23, // in an event dungeon: result floor << 16 | room of event point arg, or -1
    Descend = 24, // in a dungeon: take the stairs from this floor's down-stair room to the next floor
    Attack = 25, // normal attack on the nearest living enemy (the debug build reaches it from anywhere); 2 still attacking, 0 none
    ChangeServer = 26, // Chaos Gate "Other Servers": go to town arg's server; result 0 if not unlocked
    // Story scenes open tutorial menus (party, Chaos Gate, skill, target, chat, item box) that take free cursor
    // input; this finishes the open one as the player would: Orca joins (party tutorial) and the
    // menu closes, and the scene's script carries on. Result 0 when no tutorial menu is open.
    FinishTutorialMenu = 27,
    Ascend = 28, // in a dungeon below B1: take the up stairs to the floor above
    GotoMarker = 29, // in The World: move the player onto event marker arg (as walking there); 0 if there is none
    FillGateHack = 30, // gate hack menu: fill the core slots as the D-pad does (the player confirms with OK); 0 if not possible
    RemoveMember = 31, // party menu: dismiss member arg; 0 if not in the party
    OpenChest = 32, // action button on the nearest unopened treasure box here (item box menu); 2 walked up to it, 0 none, 3 not free
    ReadNews = 33, // desktop: open delivered news item arg in the News app; result 0 when it is not delivered
    GotoGlyph = 34, // Cubia's last form: stand on the lit floor glyph that calls its next core; 0 when none is lit
    OpenGimmick = 35, // as OpenChest for the nearest gimmick of type arg (0x4000 item box, 0x10000 item object, 0x40000 symbol, 0x100000 item idol, 0x200000 time idol)
    MakeRoom = 36, // throw bag items a shop sells away (the cheapest first) until arg slots are empty, as the item menu does; result: the empty slots
    ActionButton = 37, // the action button on target (type << 16 | code) when no event takes it: opens its menu (a party member's Talk/Trade/Present, a shop's Talk/Buy/Sell); 0 if an event takes it or there is none, 3 not free
};

inline constexpr int kAllocCensusRows = 8;

// Entry points of the in-world test commands (testworld.cpp), which use GCMN code and data
struct TestWorldHooks {
    int (*command)(TestCommand command, int arg); // runs an in-world command; results as TestCommand documents
    void (*frame)(); // every frame from the scene loop
};

struct TestHook {
    unsigned int magic;
    TestBoot boot;
    int bootSlot; // slot 0-11 for TestBoot::LoadSlot
    int bootVolume; // 1-3: that volume's retail save directory; 4: the unified IMOQ directory
    int scene; // game: last scene request (2 demo, 3 desktop, 4 top page, 5 log in, 6 The World)
    unsigned int frames; // game: scheduler frames since boot, to tell a running game from a halted one
    int desktopIdle; // game: 1 while the desktop waits for input with no app, event or opening running
    int playerReady; // game: 1 while the player can act in The World (no menu lock, event or transition)
    int sceneSerial; // game: counts scene requests, so a driver can tell a new area from the last one
    int desktopLaunch; // driver: desktop app + 1 to launch when the desktop is idle; the game clears it
    int toppageMode; // game: top page mode + 1 (1 intro, 2 menu, 3 leaving, 4 BBS) while it runs
    int toppageCursor; // game: top page menu cursor (0 log in, 1 BBS, 2 back)
    int bbsReady; // game: 1 once the BBS has loaded its threads
    int padOk; // game: the save's confirm button mask
    int padCancel; // game: the save's cancel button mask
    int menuId; // game: menu thread's current MenuId (-1 none)
    int menuSelect; // game: that menu's cursor row
    int menuPage; // game: that menu's page (tab)
    int bookOpen; // game: 1 while a book page is up
    unsigned int heapUsed; // game: bytes allocated from ccHeap, updated every frame
    int overlayReleases; // game: times an overlay freed its globals' memory before being replaced
    int overlayFreed; // game: bytes that release returned to ccHeap
    int testSaveDir; // driver: 1 to send the game's card saves to a test-only directory
    int playStreams; // driver: 1 to let cutscene streams play instead of skipping them
    int bootVoice; // driver: voice language + 1 for the test boot (1 Japanese, 2 English); 0 keeps the save's
    int cardPort; // driver: memory card port for test card I/O and the boot load (0 slot 1, 1 slot 2)
    int padTap; // driver: buttons to press for exactly one frame (port 0); the game clears it
    int trackAllocs; // driver: 1 to record live allocations and their callers
    int allocCycle; // driver: tracking cycle new allocations are tagged with
    int allocOverflow; // game: 1 if the allocation table filled up
    unsigned int censusCaller[kAllocCensusRows]; // game: AllocCensus callers, most bytes first
    int censusCount[kAllocCensusRows];
    int censusBytes[kAllocCensusRows];
    TestCommand command; // driver writes a command, then arg; the game clears it when done
    int arg;
    int result; // game: command result, written before `command` is cleared
    int seq; // game: count of completed commands
    int dtMenuId; // game: desktop menu (ccDtMenu::CheckMenuType, -1 none; 8 the clear-data save prompt)
    int volume; // game: current volume (volumeNum, 1-4)
    int erosion; // game: the bracelet's virus erosion (0-100); a drain at 100 can end the game
};

} // namespace imoq

extern volatile imoq::TestHook ccTestHook;
// Registered by the GCMN overlay's static constructors while it is loaded; ccLoadOverlay clears it
// before replacing the overlay. Main code reaches the in-world commands only through it.
extern const imoq::TestWorldHooks* ccTestWorld;

bool ccTestArmed();
// True for any armed test boot (cutscenes skip and dialogue advances)
bool ccTestBootActive();
// Called by the menu thread (GCMN) each frame: finishes a tutorial menu the driver asked to (in the thread
// that owns the menu state)
void ccTestMenuFrame();
// Buttons the driver asked to tap this frame (cleared once read, so the next frame releases them)
unsigned int ccTestTakePadTap();
// The gate hack menu's loop: whether the driver asked it to fill the core slots (FillGateHack)
bool ccTestTakeGateHackFill();
// The player's collision check (GCMN): whether the driver stood the player on a door to touch it
bool ccTestTakeDoorEnter();
// Test boots skip cutscene streams unless the driver asked to watch them
bool ccTestSkipStreams();
// Applies the driver's boot options (voice language) once the boot's save data is in place
void ccTestApplyBootOptions();
bool ccTestBootNewGame();
// True once the save requested by TestBoot::LoadSlot has loaded (false while pending or on failure).
bool ccTestBootLoadSlot();
// Called by the save system's thread: performs a pending TestBoot::LoadSlot load.
bool ccTestRunBootLoad();
// Called from the scene loop every frame (runs pending commands) and on every scene request.
void ccTestOnFrame();
void ccTestOnScene(int scene);
// Called by the thread scheduler once per frame.
void ccTestTick();
// True while the driver has moved card saves to the test-only save directory.
bool ccTestSaveDirActive();

#endif
