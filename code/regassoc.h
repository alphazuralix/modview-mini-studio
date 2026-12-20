// Filename:-	regassoc.h
//
// The optional "Open in ModView" entry in the right-click menu of .pk3 files, with a backup of the registry key
// as it was before ModView touched it, and a way to put that back.
//
// Only one registry key is ever written or deleted: HKEY_CURRENT_USER\<key>  (current user only, no admin needed).
// This file has no MFC in it so it can be tested on its own with a throw-away key.
//

#ifndef REGASSOC_H
#define REGASSOC_H

#include <string>

// the real key: Software\Classes\SystemFileAssociations\.pk3\shell\OpenInModView
const wchar_t *RegAssoc_DefaultKey(void);

// is the key there? If so, fills in its command line
bool RegAssoc_IsRegistered(const wchar_t *psKey, std::wstring &strCommandOut);

// writes a .reg file describing what the key looks like RIGHT NOW (or a "delete this key" line if it isn't there).
// Importing that file (double-click in Explorer, or RegAssoc_RestoreFromBackup) puts things back exactly as they were.
bool RegAssoc_WriteBackup(const wchar_t *psKey, const wchar_t *psFile, std::wstring &strError);

// adds the entry, pointing at psExePath. Does NOT make a backup itself: call RegAssoc_WriteBackup first.
bool RegAssoc_Register(const wchar_t *psKey, const wchar_t *psExePath, std::wstring &strError);

// removes the entry (deletes the key and everything under it)
bool RegAssoc_Unregister(const wchar_t *psKey, std::wstring &strError);

// applies a backup file written by RegAssoc_WriteBackup. Refuses files that mention any other registry key.
bool RegAssoc_RestoreFromBackup(const wchar_t *psKey, const wchar_t *psFile, std::wstring &strError);

#endif	// #ifndef REGASSOC_H
