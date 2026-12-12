/* The online changelog on the game's board (port/game/net_bbs.cpp shows it): docs/changelog.md,
   built in (CMakeLists.txt), as posts: one per "## " section, a long one continued in the next.
   Read marks are kept in imoq_changelog.txt, by each post's text (a section renamed keeps its
   mark), with a stamp of this changelog and the installed package (version.txt): when either
   changes (an update), the newest section's posts are new again, the rest stay as they were.
   Nothing goes in the save. Callable from any thread. */
#ifndef IMOQ_CHANGELOG_H
#define IMOQ_CHANGELOG_H

#ifdef __cplusplus
extern "C" {
#endif

enum { IMOQ_CHANGELOG_WIDTH = 38, IMOQ_CHANGELOG_LINES = 24 }; /* a board post's lines (net_bbs.cpp) */

int imoq_changelog_count(void);
/* Post i (0: the newest): its title and text (lines split at '\n'), and whether it was read. */
int imoq_changelog_get(int i, char* title, int tsize, char* body, int bsize, int* read);
void imoq_changelog_read(int i);

#ifdef __cplusplus
}
#endif

#endif
