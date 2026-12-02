#ifndef SEWAVTBL_H
#define SEWAVTBL_H

// VOICE bank line: 16-bit 48 kHz PCM, streamed by SEWORDS.IRX
class VOICE_DATA {
public:
    /* 0x0 */ int ofs;
    /* 0x4 */ int siz;
}; /* size 0x8 */

extern VOICE_DATA voiceKiteTbl[];
extern VOICE_DATA voiceMiaTbl[];
extern VOICE_DATA voiceOrkaTbl[];
extern VOICE_DATA voiceMerlawTbl[];
extern VOICE_DATA voiceSunaTbl[];
extern VOICE_DATA voiceUsagiTbl[];
extern VOICE_DATA voiceValTbl[];
extern VOICE_DATA voiceGettyouTbl[];
extern VOICE_DATA voicePiroTbl[];
extern VOICE_DATA voiceWaizTbl[];
extern VOICE_DATA voiceElkuTbl[];
extern VOICE_DATA voiceNatumeTbl[];
extern VOICE_DATA voiceReichelTbl[];
extern VOICE_DATA voiceGaruTbl[];
extern VOICE_DATA voiceRyoukoTbl[];
extern VOICE_DATA voiceBlackTbl[];
extern VOICE_DATA voiceMistTbl[];
extern VOICE_DATA voiceHerubaTbl[];
// Japanese voices for SPCs 18 to 20
extern VOICE_DATA voiceSpc18Tbl[];
extern VOICE_DATA voiceSpc19Tbl[];
extern VOICE_DATA voiceSpc20Tbl[];
extern VOICE_DATA voiceKiteTblE[];
extern VOICE_DATA voiceMiaTblE[];
extern VOICE_DATA voiceOrkaTblE[];
extern VOICE_DATA voiceMerlawTblE[];
extern VOICE_DATA voiceSunaTblE[];
extern VOICE_DATA voiceUsagiTblE[];
extern VOICE_DATA voiceValTblE[];
extern VOICE_DATA voiceGettyouTblE[];
extern VOICE_DATA voicePiroTblE[];
extern VOICE_DATA voiceWaizTblE[];
extern VOICE_DATA voiceElkuTblE[];
extern VOICE_DATA voiceNatumeTblE[];
extern VOICE_DATA voiceReichelTblE[];
extern VOICE_DATA voiceGaruTblE[];
extern VOICE_DATA voiceRyoukoTblE[];
extern VOICE_DATA voiceBlackTblE[];
extern VOICE_DATA voiceMistTblE[];
extern VOICE_DATA voiceHerubaTblE[];
extern VOICE_DATA voiceSpc18TblE[];
extern VOICE_DATA voiceSpc19TblE[];
extern VOICE_DATA voiceSpc20TblE[];
extern VOICE_DATA bgmWavTbl[];
extern VOICE_DATA voiceFoodTbl[];
extern VOICE_DATA voiceFoodTblE[];

#endif
