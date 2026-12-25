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

// modern Windows controls (visual styles) for the whole program
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
