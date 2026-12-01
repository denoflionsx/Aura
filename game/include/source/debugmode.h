#ifndef DEBUGMODE_H
#define DEBUGMODE_H

// Debug mode (configure.py --debug-mode, IMOQ_DEBUG_MODE): see docs/build.md
#ifdef PC_PORT
// The port has it in every build, switched on at run time (--debug-mode: the test runner's story
// runs; port/test/test_hook.cpp). IMOQ_DEBUG_ON() is whether it is on.
bool PC_DebugMode();
#define IMOQ_DEBUG_BUILD 1
#define IMOQ_DEBUG_ON() PC_DebugMode()
#elif defined(IMOQ_DEBUG_MODE)
#define IMOQ_DEBUG_BUILD 1
#define IMOQ_DEBUG_ON() true
#endif

#ifdef IMOQ_DEBUG_BUILD

class ccSaveData;

// Kite's gold to the cap, and every Virus Core to the most the inventory holds once Mia's gate
// hacking tutorial has started (a gate hacked before it softlocks the tutorial). Runs on a new game,
// on every load and when the gate hacking menu opens.
void ccDebugRefill(ccSaveData* s);

#endif

#endif
