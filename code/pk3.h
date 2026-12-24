// Filename:-	pk3.h
//
// Read-only virtual file system over the .pk3 (zip) archives found in the current gamedir.
// Loose files on disk always win over pk3 contents; among pk3s, later names (alphabetical) win,
// which matches how the game itself resolves assets.
//
// All paths given to these functions may be either "full" (starting with the mounted gamedir,
// eg "c:/jka/gamedata/base/models/x.glm", any slash style / case) or already local ("models/x.glm").

#ifndef PK3_H
#define PK3_H

// Scans psGamedir (eg "c:/jka/gamedata/base/") for *.pk3 and indexes them. Safe to call repeatedly;
// does nothing if that dir is already mounted. Replaces any previous mount.
void Pk3_Mount( const char *psGamedir );

// Mounts one specific pk3 on top of whatever is mounted, treating it as living inside psGamedir
// (so its contents appear at psGamedir + internal path). Returns number of files indexed, or -1.
int  Pk3_MountSingle( const char *psGamedir, const char *psPk3Path );

void Pk3_Unmount( void );

// Indexes the mounted gamedir again (and the pk3s added with Pk3_MountSingle), so pk3s written since show up.
void Pk3_Rescan( void );
void Pk3_RenameMounted( const char *psOldPath, const char *psNewPath );	// a mounted pk3 moved/replaced: re-read, extras follow it

// true if psPath is one of the pk3 files currently indexed (any slash style / case)
bool Pk3_IsMountedFile( const char *psPath );

bool Pk3_Exists( const char *psPath );
long Pk3_Length( const char *psPath );				// -1 if not in a pk3

// returns length (or -1). *bufferptr is malloc'd, and NUL-terminated one byte past the end
// (same contract as LoadFile(), so free() it)
int  Pk3_Read( const char *psPath, void **bufferptr );

// Names (no path) of entries directly inside psDirFull. If psExtension is "/" returns subdirectory names,
// otherwise returns files whose name ends with psExtension (NULL/"" = all files).
// Appends malloc'd strings to ppList, which must have room; returns new count.
int  Pk3_ListNames( const char *psDirFull, const char *psExtension, bool bWantDirs, char **ppList, int iCount, int iMax );

// every file in the mounted pk3s whose name ends in psExtension: (path inside the pk3 with original case, pk3 file name)
#include <vector>
#include <string>
#include <utility>
int  Pk3_ListEntries( const char *psExtension, std::vector< std::pair<std::string,std::string> > &out );
const char *Pk3_MountedGamedir( void );		// "" if nothing mounted

int  Pk3_NumMounted( void );		// pk3 files currently indexed
int  Pk3_NumExtras( void );		// of those, how many were added on top with Pk3_MountSingle
std::vector<std::string> Pk3_ExtraList( void );	// their paths, in the order they were added
std::string Pk3_SourceOf( const char *psPath );		// file name of the pk3 a file is read from ("" if none)
int  Pk3_FilesIn( const char *psPk3Path, std::vector<std::string> &out );	// every file inside one pk3 (-1 if unreadable), mounted or not
int  Pk3_ExtractAll( const char *psPk3Path, std::vector< std::pair<std::string,std::string> > &out );	// every file of one pk3 with its contents; -1 if unreadable
std::string Pk3_SourcePathOf( const char *psPath );	// full path of the pk3 a file is read from ("" if none)

// Files that exist only in memory, for previews: from now on they are found and read like files of a pk3, and win over the
// real ones there (a loose file on disk still wins). Replaces everything put in under the same tag before; no files = take
// them out.
void Pk3_SetOverlay( const char *psTag, const std::vector< std::pair<std::string,std::string> > &files );
bool Pk3_InOverlay( const char *psPath );
int  Pk3_NumEntries( void );		// total files indexed

#endif	// #ifndef PK3_H
