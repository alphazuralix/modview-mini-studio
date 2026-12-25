// Filename:-	studio.h
//
// The Studio pane (studio.cpp): the Mini-Studio tools as tabs on the side of the main window.
//
#ifndef STUDIO_H
#define STUDIO_H

CWnd	*Studio_CreatePane(CWnd *pParent);			// once, by the dock host
bool	Studio_Docking(void);						// do tools open in the pane (setting, default yes)?
void	Studio_SetDocking(bool bOn);				// off: every docked tool becomes a window of its own again
void	Studio_Adopt(CWnd *pTool, const char *psTitle);	// a tool was opened: take it in as a tab (if docking is on)
bool	Studio_HasPages(void);
void	Studio_ReleaseAll(void);					// before the main window goes away
void	Studio_PaneChanged(bool bShown);
void	Studio_WantWidth(int iWidth);				// dockhost.cpp: widen the pane to fit a tool (within reason)			// dockhost.cpp: the pane got its first tab / lost its last

// the Studio toolbar (studiobar.cpp): buttons for the tools
CControlBar *Studio_CreateBar(CFrameWnd *pFrame);	// once, by the main frame; it goes where it was last time
CControlBar *Studio_Bar(void);
void	Studio_BarSave(void);						// remember where it is
void	Studio_BarReset(void);						// back to the top, next to the main toolbar
bool	Studio_BarIcons(void);						// icons instead of names (setting, default no)
void	Studio_BarSetIcons(bool bIcons);
void	Studio_BarFillMenu(CMenu *pMenu);
bool	Studio_BarCommand(UINT nID);				// ID_SB_...
void	Studio_BarUpdateUI(CCmdUI *pCmdUI);

#endif
