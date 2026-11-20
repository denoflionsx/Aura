// Each grid row holds five space-separated characters
#ifndef NAMECODETBL_H
#define NAMECODETBL_H

// The typedef names are ours
typedef char NameBlock[14];
typedef char NameBlockL[38];

extern NameBlock HiraBlock[];
extern NameBlock KanaBlock[];
extern NameBlock KigouBlock[];
extern NameBlock KanjiBlock[];
extern NameBlockL KanjiCodeBlock[];
extern NameBlock KanjiList[];
extern NameBlock EigoBlock[];

#endif
