// Filename:-	session.h
//
// Protects unsaved work (recolor layers, skin editor changes, shader editor text, animation keys; wings being fitted are
// only asked about when closing):
//  - closing ModView with unsaved work asks Save / Don't save / Cancel;
//  - the work is auto-saved every 2 minutes (and when Windows shuts down) to a ModView_session folder next to the exe,
//    so after a crash the next start offers to open the model again and bring the work back.
// A normal close always removes the auto-save, so it is only offered after ModView did not close normally.
//

#ifndef SESSION_H
#define SESSION_H

void Session_Start(CWnd *pMainWnd);		// starts the auto-save and, once the window is free, offers kept work back
bool Session_ConfirmClose(CWnd *pMainWnd);	// false: the user wants to keep working (or a save was cancelled)
void Session_WriteNow(void);				// auto-save now (only writes when something is unsaved)

#endif	// #ifndef SESSION_H
