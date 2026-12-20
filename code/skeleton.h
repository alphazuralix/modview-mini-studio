// Filename:-	skeleton.h
//
// A local copy of the game's player skeleton (models/players/_humanoid/_humanoid.gla, plus animation.cfg and
// animevents.cfg when present). It is Raven's game file, so it never ships with the program: the user copies it out of
// their own game pk3s (Settings > Skeleton), or drops their own files into the folder. The copy is used either only when
// the game's own can't be found, or always (to try an edited skeleton).
//

#ifndef SKELETON_H
#define SKELETON_H

#include <string>

enum { SKELETON_FALLBACK = 0, SKELETON_ALWAYS = 1 };

std::string	Skeleton_Dir(void);						// folder of the copy (with a trailing backslash); created if needed
bool		Skeleton_HaveCopy(void);				// is there a _humanoid.gla in it?
int			Skeleton_Mode(void);
void		Skeleton_SetMode(int iMode);
void		Skeleton_Changed(void);					// the folder's contents changed: look again

// FileExists / FileLen / LoadFile ask this first: if psPath is one of the skeleton files and the copy should be used,
// strOut gets the path of the copy
bool		Skeleton_Redirect(const char *psPath, std::string &strOut);

// copies the skeleton files out of the game's pk3s (or loose files) of psGameBase ("" = what is mounted now)
bool		Skeleton_CopyFromGame(const char *psGameBase, std::string &strReport);
bool		Skeleton_DeleteCopy(std::string &strReport);

#endif	// #ifndef SKELETON_H
