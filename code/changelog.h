// Filename:-	changelog.h
//
// "What's new" panel. CHANGELOG.md is compiled into the exe as a resource, so
// the notes always match the binary that's running and nothing has to be
// fetched or shipped alongside. The version ModView last ran as is kept in the
// profile, which is how we know an update happened.

#ifndef CHANGELOG_H
#define CHANGELOG_H


// Call once at startup. If the last version we ran as differs from this build,
// show the notes for everything newer and record the current version. Does
// nothing on the second and later runs of the same build.
void Changelog_ShowIfUpdated(CWnd *pParent);

// Show the notes for this build unconditionally. Used by "-changelog" on the
// command line; also the hook a Help menu entry would call.
void Changelog_Show(CWnd *pParent);


#endif	// CHANGELOG_H

///////////////// eof //////////////
