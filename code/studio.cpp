// Filename:-	studio.cpp
//
// The Studio pane: one workspace on the side of the main window where the Mini-Studio tools (layers, texture view,
// skin editor, shader editor, Frankenlab) open as tabs, instead of each in a window of its own.
//
// A tool keeps being its own window: the pane only takes it in (child of the pane, no frame) and gives it back on
// "Pop out" (a normal window again). A tool closing itself (its own Close button / Esc) is noticed and its tab goes.
// Pages that aren't the current tab stay "visible" but are parked out of sight, because several tools use "is my
// window visible" to mean "am I open".
//

#include "stdafx.h"
#include "includes.h"
#include "ui_layout.h"
#include "studio.h"
#include <string>
#include <vector>
#include <set>
#include <algorithm>

namespace {

#define IDS_TABS	1700
#define IDS_POPOUT	1701
#define IDS_CLOSE	1702
#define IDS_HINT	1703
#define TIMER_PRUNE	1

struct Page_t
{
	HWND		h;
	std::string	title;
	LONG_PTR	style, exStyle;		// as a window of its own
	CRect		rect;				// where it was as a window of its own (screen)
};

const char *HintFor(const std::string &title)
{
	if (title == "Layers") return "Recolor: Add a layer, pick its kind (hue, colorize, replace a color, brightness), limit it to surfaces or a color, and watch the model. Export... (toolbar or Studio menu) when it looks right.";
	if (title == "Texture view") return "The flat texture with your layers on it. Click the model in pick mode to see where that spot is on the texture.";
	if (title == "Skin editor") return "Each line: a surface and the texture or shader it wears. Change lines and watch the model; Check for the game tells what would keep it out of the character menu.";
	if (title == "Shader editor") return "Write what you want in words, tick the effects, or write the shader by hand. Check & tidy repairs broken text; Try it shows it on the ticked surfaces.";
	if (title == "Frankenlab") return "Mix skins: whole parts at the top, single surfaces below, then save it as a new skin. Other models only show up if they share this model's surfaces.";
	if (title == "Wing Clipper") return "Open a wing model of yours (.obj, .glm, .md3), move the sliders until it sits right, tick Run to watch it beat, then save it as a new character.";
	if (title == "Animations") return "Pick an animation and a body part, go to a frame and move a slider: that sets a key. Between keys the movement is blended; one key alone changes the whole animation.";
	return "";
}

class CStudioPane : public CWnd
{
public:
	CTabCtrl	m_tabs;
	CButton		m_pop, m_close;
	CStatic		m_hint;
	std::vector<Page_t> m_pages;
	std::set<HWND> m_popped;		// tools the user took out: they stay windows of their own while open

	BOOL CreatePane(CWnd *pParent)
	{
		CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
		if (!CreateEx(WS_EX_CONTROLPARENT, cls, "", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), pParent, 0)) return FALSE;
		m_tabs.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | TCS_SINGLELINE | TCS_FOCUSNEVER, CRect(0, 0, 10, 10), this, IDS_TABS);
		m_pop.Create("Pop out", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDS_POPOUT);
		m_close.Create("Close", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, IDS_CLOSE);
		m_hint.Create("", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, CRect(0, 0, 10, 10), this, IDS_HINT);
		HFONT f = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
		NONCLIENTMETRICS ncm = { sizeof(ncm) };
		static HFONT s_ui = NULL;
		if (!s_ui && ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) s_ui = ::CreateFontIndirect(&ncm.lfMessageFont);
		if (s_ui) f = s_ui;
		m_tabs.SendMessage(WM_SETFONT, (WPARAM)f); m_pop.SendMessage(WM_SETFONT, (WPARAM)f);
		m_close.SendMessage(WM_SETFONT, (WPARAM)f); m_hint.SendMessage(WM_SETFONT, (WPARAM)f);
		SetTimer(TIMER_PRUNE, 400, NULL);
		return TRUE;
	}

	CRect PageRect()
	{
		CRect rc; GetClientRect(&rc);
		CRect r(rc.left + 2, rc.top + 30, rc.right - 2, rc.bottom - 44);
		if (r.bottom < r.top + 40) r.bottom = r.top + 40;
		return r;
	}
	void LayoutPane()
	{
		if (!m_tabs.m_hWnd || !m_hint.m_hWnd) return;		// still being created
		CRect rc; GetClientRect(&rc);
		int w = rc.Width();
		m_tabs.MoveWindow(2, 4, (std::max)(40, w - 2 - 120), 26);
		m_pop.MoveWindow(w - 116, 4, 60, 23);
		m_close.MoveWindow(w - 52, 4, 50, 23);
		m_hint.MoveWindow(6, rc.bottom - 40, w - 12, 38);
		ShowCurrent();
	}
	int Current() { int i = m_tabs.GetCurSel(); return (i >= 0 && i < (int)m_pages.size()) ? i : -1; }
	void ShowCurrent()
	{
		if (!m_tabs.m_hWnd || !m_hint.m_hWnd) return;
		CRect pr = PageRect();
		int cur = Current();
		for (size_t i = 0; i < m_pages.size(); i++)
		{
			if (!::IsWindow(m_pages[i].h)) continue;
			if ((int)i == cur) ::SetWindowPos(m_pages[i].h, HWND_TOP, pr.left, pr.top, pr.Width(), pr.Height(), SWP_SHOWWINDOW | SWP_NOACTIVATE);
			else ::SetWindowPos(m_pages[i].h, HWND_BOTTOM, -30000, -30000, pr.Width(), pr.Height(), SWP_NOACTIVATE);	// parked, still "open"
		}
		m_hint.SetWindowText(cur >= 0 ? HintFor(m_pages[cur].title) : "");
		m_pop.EnableWindow(cur >= 0);
		m_close.EnableWindow(cur >= 0);
	}
	int Find(HWND h) { for (size_t i = 0; i < m_pages.size(); i++) if (m_pages[i].h == h) return (int)i; return -1; }

	void Adopt(HWND h, const char *psTitle)
	{
		if (!h || !::IsWindow(h)) return;
		if (m_popped.count(h)) return;			// the user wants this one as a window of its own
		int at = Find(h);
		if (at < 0)
		{
			Page_t p;
			p.h = h; p.title = psTitle;
			p.style = ::GetWindowLongPtr(h, GWL_STYLE); p.exStyle = ::GetWindowLongPtr(h, GWL_EXSTYLE);
			::GetWindowRect(h, &p.rect);
			LONG_PTR st = (p.style & ~(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | DS_MODALFRAME)) | WS_CHILD | WS_VISIBLE;
			LONG_PTR ex = (p.exStyle & ~(WS_EX_TOOLWINDOW | WS_EX_APPWINDOW | WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE)) | WS_EX_CONTROLPARENT;
			::ShowWindow(h, SW_HIDE);
			::SetParent(h, m_hWnd);
			::SetWindowLongPtr(h, GWL_STYLE, st);
			::SetWindowLongPtr(h, GWL_EXSTYLE, ex);
			::SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
			m_pages.push_back(p);
			m_tabs.InsertItem((int)m_pages.size() - 1, psTitle);
			Studio_WantWidth(p.rect.Width() + 8);		// room for the tool as it was laid out
			at = (int)m_pages.size() - 1;
			if (m_pages.size() == 1) Studio_PaneChanged(true);		// the pane appears
		}
		m_tabs.SetCurSel(at);
		ShowCurrent();
	}

	// back to a window of its own
	void Release(int i, bool bShow)
	{
		Page_t p = m_pages[i];
		m_pages.erase(m_pages.begin() + i);
		m_tabs.DeleteItem(i);
		if (::IsWindow(p.h))
		{
			::ShowWindow(p.h, SW_HIDE);
			::SetWindowLongPtr(p.h, GWL_STYLE, p.style & ~WS_VISIBLE);
			::SetWindowLongPtr(p.h, GWL_EXSTYLE, p.exStyle);
			::SetParent(p.h, NULL);
			CWnd *pMain = AfxGetMainWnd();
			if (pMain) ::SetWindowLongPtr(p.h, GWLP_HWNDPARENT, (LONG_PTR)pMain->m_hWnd);	// owned by the main window again
			::SetWindowPos(p.h, HWND_TOP, p.rect.left, p.rect.top, p.rect.Width(), p.rect.Height(), SWP_FRAMECHANGED | SWP_NOACTIVATE);
			if (bShow) { ::ShowWindow(p.h, SW_SHOW); ::SetForegroundWindow(p.h); }
		}
		if (!m_pages.empty()) { m_tabs.SetCurSel((std::min)(i, (int)m_pages.size() - 1)); ShowCurrent(); }
		else { ShowCurrent(); Studio_PaneChanged(false); }
	}

	afx_msg void OnSize(UINT n, int cx, int cy) { CWnd::OnSize(n, cx, cy); LayoutPane(); }
	afx_msg void OnTabChange(NMHDR *, LRESULT *pRes) { *pRes = 0; ShowCurrent(); }
	afx_msg void OnPopOut()
	{
		int cur = Current(); if (cur < 0) return;
		m_popped.insert(m_pages[cur].h);
		Release(cur, true);
	}
	afx_msg void OnCloseTab()
	{
		int cur = Current(); if (cur < 0) return;
		::SendMessage(m_pages[cur].h, WM_CLOSE, 0, 0);		// the tool's own close (asks about unsaved work, puts the skin back ...)
		Prune();
	}
	// a tool that closed itself (hidden or destroyed) loses its tab; a popped-out tool that closed may dock again
	void Prune()
	{
		for (size_t i = 0; i < m_pages.size(); )
		{
			HWND h = m_pages[i].h;
			if (!::IsWindow(h)) { m_pages.erase(m_pages.begin() + i); m_tabs.DeleteItem((int)i); if (m_pages.empty()) Studio_PaneChanged(false); else { m_tabs.SetCurSel(0); ShowCurrent(); } continue; }
			if (!::IsWindowVisible(h)) { Release((int)i, false); continue; }
			i++;
		}
		for (std::set<HWND>::iterator it = m_popped.begin(); it != m_popped.end(); )
		{
			if (!::IsWindow(*it) || !::IsWindowVisible(*it)) it = m_popped.erase(it); else ++it;
		}
	}
	afx_msg void OnTimer(UINT_PTR id) { if (id == TIMER_PRUNE) Prune(); }
	afx_msg void OnDestroy() { KillTimer(TIMER_PRUNE); CWnd::OnDestroy(); }
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CStudioPane, CWnd)
	ON_WM_SIZE()
	ON_WM_TIMER()
	ON_WM_DESTROY()
	ON_NOTIFY(TCN_SELCHANGE, IDS_TABS, OnTabChange)
	ON_BN_CLICKED(IDS_POPOUT, OnPopOut)
	ON_BN_CLICKED(IDS_CLOSE, OnCloseTab)
END_MESSAGE_MAP()

CStudioPane *g_pPane = NULL;

}	// anonymous namespace


CWnd *Studio_CreatePane(CWnd *pParent)
{
	if (g_pPane) return g_pPane;
	g_pPane = new CStudioPane;
	if (!g_pPane->CreatePane(pParent)) { delete g_pPane; g_pPane = NULL; }
	return g_pPane;
}

bool Studio_Docking(void) { return Ini_GetInt("Studio", "dock", 1) != 0; }

void Studio_SetDocking(bool bOn)
{
	Ini_SetInt("Studio", "dock", bOn ? 1 : 0);
	if (!g_pPane) return;
	if (!bOn) while (!g_pPane->m_pages.empty()) g_pPane->Release(0, true);
	g_pPane->m_popped.clear();
}

void Studio_Adopt(CWnd *pTool, const char *psTitle)
{
	if (!g_pPane || !pTool || !Studio_Docking()) return;
	g_pPane->Adopt(pTool->m_hWnd, psTitle);
}

bool Studio_HasPages(void) { return g_pPane && !g_pPane->m_pages.empty(); }

void Studio_ReleaseAll(void)
{
	if (!g_pPane) return;
	while (!g_pPane->m_pages.empty()) g_pPane->Release(0, false);
}


// ============================================================================================ the Studio toolbar
//
// A second toolbar with labelled buttons for the Mini-Studio tools; it docks to any edge like the main one.
// The buttons send their commands to the main window, the same as the Studio menu.

#include "recolor_ui.h"

// modern Windows controls (visual styles) for the whole program
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

struct BarButton_t { UINT id; const char *label, *tip; };
const BarButton_t g_bar[] = {
	{ ID_PK3_OPEN,		"Open pk3",			"Open a model straight out of a pk3 (File > Open from pk3)" },
	{ ID_RC_PANEL,		"Layers",			"Recolor layers: change colors of the model without touching the files" },
	{ ID_RC_TEXVIEW,	"Texture",			"The flat texture with the recolor on it" },
	{ ID_RC_PICKMODE,	"Pick",				"Pick mode: click the model to select a surface or a color" },
	{ ID_RC_EXPORT,		"Export...",		"Export the recolor: as an extra skin, a new character, a new version of the pk3, or into the pk3" },
	{ 0, NULL, NULL },
	{ ID_SK_EDITOR,		"Skin editor",		"Edit and optimize the model's .skin files, check them for the game's character menu" },
	{ ID_FRANKENLAB,	"Frankenlab",		"Mix a new skin from the skins you have: whole parts or single surfaces" },
	{ ID_WINGCLIP,		"Wing Clipper",		"Put wings from a model file on this character and make them flap" },
	{ ID_ANIMEDIT,		"Animations",		"Change the poses in an animation, bone by bone, for this character only" },
	{ 0, NULL, NULL },
	{ ID_SH_EDITOR,		"Shader editor",	"Make or edit shaders (glow, shine, see-through ...) and try them on the model" },
	{ ID_SH_CHECK,		"Check shaders",	"Check and tidy up the shaders of a pk3 (broken braces, stray text, duplicates, missing images)" },
	{ ID_SH_COPY,		"Copy shaders",		"Copy shaders from another pk3 into this model's pk3, without changing yours" },
	{ ID_SH_FIXES,		"Shader fix",		"Shader fixes: learn a fix from a good shader file and apply it to every model on that mesh" },
	{ ID_PK3_MERGE,		"Merge pk3s",		"Merge several pk3s into one: clashing names get renamed, nothing is overwritten" },
	{ 0, NULL, NULL },
	{ ID_SETTINGS,		"Settings",			"Settings: the .pk3 right-click entry, the skeleton copy ..." },
};
const int g_nBar = sizeof(g_bar) / sizeof(g_bar[0]);

class CStudioBar : public CControlBar
{
public:
	std::vector<CButton *> m_btns;
	std::vector<int> m_w;			// button widths
	CToolTipCtrl m_tips;

	BOOL CreateBar(CFrameWnd *pFrame)
	{
		CString cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
		m_dwStyle = CBRS_TOP | CBRS_GRIPPER | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_FIXED | CBRS_BORDER_ANY;
		if (!CWnd::Create(cls, "Studio", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), pFrame, AFX_IDW_CONTROLBAR_FIRST + 40)) return FALSE;
		SetBarStyle(m_dwStyle);
		m_tips.Create(this, TTS_ALWAYSTIP);
		HFONT f = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
		NONCLIENTMETRICS ncm = { sizeof(ncm) };
		static HFONT s_ui = NULL;
		if (!s_ui && ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) s_ui = ::CreateFontIndirect(&ncm.lfMessageFont);
		if (s_ui) f = s_ui;
		CClientDC dc(this);
		HGDIOBJ old = dc.SelectObject(f);
		for (int i = 0; i < g_nBar; i++)
		{
			if (!g_bar[i].id) { m_btns.push_back(NULL); m_w.push_back(8); continue; }
			CButton *b = new CButton;
			b->Create(g_bar[i].label, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, g_bar[i].id);
			b->SendMessage(WM_SETFONT, (WPARAM)f);
			m_tips.AddTool(b, g_bar[i].tip);
			m_btns.push_back(b);
			m_w.push_back(dc.GetTextExtent(g_bar[i].label).cx + 20);
		}
		dc.SelectObject(old);
		m_tips.Activate(TRUE);
		return TRUE;
	}
	virtual ~CStudioBar() { for (size_t i = 0; i < m_btns.size(); i++) delete m_btns[i]; }

	bool Horz() { return (m_dwStyle & CBRS_ORIENT_HORZ) != 0; }
	virtual CSize CalcFixedLayout(BOOL bStretch, BOOL bHorz)
	{
		CRect border(0, 0, 0, 0); CalcInsideRect(border, bHorz);		// negative insets: the gripper and borders
		int total = 0, widest = 0;
		for (size_t i = 0; i < m_w.size(); i++) { total += m_w[i] + 2; widest = (std::max)(widest, m_w[i]); }
		if (bHorz) return CSize(total + 4 - border.Width(), 28 - border.Height());
		int n = 0; for (size_t i = 0; i < m_btns.size(); i++) n += m_btns[i] ? 24 : 8;
		return CSize(widest + 4 - border.Width(), n + 4 - border.Height());
	}
	virtual void OnUpdateCmdUI(CFrameWnd *, BOOL) {}
	void LayoutButtons()
	{
		CRect rc; GetClientRect(&rc); CalcInsideRect(rc, Horz());
		int x = rc.left + 2, y = rc.top + 2;
		for (size_t i = 0; i < m_btns.size(); i++)
		{
			if (!m_btns[i]) { if (Horz()) x += m_w[i]; else y += 8; continue; }
			if (Horz()) { m_btns[i]->MoveWindow(x, y, m_w[i], 23); x += m_w[i] + 2; }
			else { m_btns[i]->MoveWindow(x, y, rc.Width() - 4, 22); y += 24; }
		}
	}
	afx_msg void OnSize(UINT n, int cx, int cy) { CControlBar::OnSize(n, cx, cy); LayoutButtons(); }
	afx_msg void OnWindowPosChanged(WINDOWPOS *wp) { CControlBar::OnWindowPosChanged(wp); LayoutButtons(); }
	virtual BOOL PreTranslateMessage(MSG *pMsg) { if (m_tips.m_hWnd) m_tips.RelayEvent(pMsg); return CControlBar::PreTranslateMessage(pMsg); }
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CStudioBar, CControlBar)
	ON_WM_SIZE()
	ON_WM_WINDOWPOSCHANGED()
END_MESSAGE_MAP()

CStudioBar *g_pBar = NULL;

}	// anonymous namespace

CControlBar *Studio_CreateBar(CFrameWnd *pFrame)
{
	if (g_pBar) return g_pBar;
	g_pBar = new CStudioBar;
	if (!g_pBar->CreateBar(pFrame)) { delete g_pBar; g_pBar = NULL; }
	return g_pBar;
}

CControlBar *Studio_Bar(void) { return g_pBar; }
