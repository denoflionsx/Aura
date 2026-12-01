#ifndef SNDTBL_H
#define SNDTBL_H

#include "source/sndlib.h"

extern SETBL seData[];
extern SQTBL* sqVolTblField[];
extern SQTBL sqVolTblTown[][3];
extern SQTBL sqVolTblDungeon[][3];
extern SQTBL sqVolTblTitle[][3];
extern SQTBL sqVolTblDesktop[][3];
extern SQTBL sqVolTblToppage[][3];
extern SQTBL sqVolTblEvent[][3];
SQTBL* ccGetStreamVolumes(int code);
ccSndStrTbl ccGetStreamSound(int code);

#endif
