// Filename:-	recolor_ui.h
//
// The windows for the recolor feature: the layers panel and the flat texture view, plus the menu hookup.
//

#ifndef RECOLOR_UI_H
#define RECOLOR_UI_H

#define ID_RC_PANEL			40101
#define ID_RC_TEXVIEW		40102
#define ID_RC_PICKMODE		40103
#define ID_RC_SAVE			40104
#define ID_RC_LOAD			40105
#define ID_RC_EXPORT		40106
#define ID_PK3_OPEN			40110
#define ID_SETTINGS			40113
#define ID_RC_FIRST			40101
#define ID_SK_EDITOR		40121
#define ID_SH_EDITOR		40122
#define ID_SH_CHECK			40123
#define ID_SH_COPY			40124
#define ID_FRANKENLAB		40125
#define ID_WINGCLIP			40141
#define ID_ANIMEDIT			40142
#define ID_STUDIO_DOCK		40126
#define ID_STUDIO_BAR		40127
#define ID_SH_FIXES			40128
#define ID_PK3_MERGE		40129
#define ID_LY_FLOAT			40131
#define ID_LY_RIGHT			40132
#define ID_LY_LEFT			40133
#define ID_LY_TOP			40134
#define ID_LY_BOTTOM		40135
#define ID_LY_RESET			40136
#define ID_RC_LAST			40142
#define ID_SB_ICONS			40150		// the Studio toolbar: its look and place (in this order)
#define ID_SB_BESIDE		40151
#define ID_SB_ROW			40152
#define ID_SB_LEFT			40153
#define ID_SB_RIGHT			40154
#define ID_SB_BOTTOM		40155
#define ID_SB_FLOAT			40156

// adds the Recolor menu and the "Open from pk3" item. Call once the main frame has its menu.
void RecolorUI_InstallMenu(CWnd *pMainFrame);
bool RecolorUI_HandleCommand(UINT nID);
void RecolorUI_UpdateCommandUI(CCmdUI *pCmdUI);
void RecolorUI_Shutdown(void);
bool RecolorUI_SaveLayersNow(void);					// asks where, saves the layers; false if cancelled or failed
bool RecolorUI_RestoreLayers(const char *psPath);	// loads layers kept by the auto-save (left marked unsaved)

// small modal "type a line of text" box
bool PromptText(CWnd *pParent, const char *psTitle, const char *psPrompt, CString &strText);

// pk3 browser / registration (pk3browser.cpp)
void Pk3Browser_Open(CWnd *pParent, const char *psPk3Preselect = NULL);
void Settings_Open(CWnd *pParent);		// settings_ui.cpp

#endif	// #ifndef RECOLOR_UI_H
