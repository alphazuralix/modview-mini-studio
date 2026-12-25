// Filename:-	studiobar.cpp
//
// The Studio toolbar: labelled (or icon) buttons for the Mini-Studio tools. It docks to any edge, sits next to the main
// toolbar or on a row of its own, or floats. It only takes the room it really has: when not all buttons fit, arrows at both
// ends (and the mouse wheel) step through them. The buttons send their commands to the main window, like the Studio menu.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "recolor_ui.h"
#include "ui_layout.h"
#include "studio.h"
#include "edit_common.h"
#include <afxpriv.h>
#include <objidl.h>
#include <gdiplus.h>
#include <vector>
#include <string>
#include <algorithm>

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
	{ ID_SH_FIXES,		"Shader fix",		"Learn a fix from a good shader file and apply it to every model on that mesh" },
	{ ID_PK3_MERGE,		"Merge pk3s",		"Merge several pk3s into one: clashing names get renamed, nothing is overwritten" },
	{ 0, NULL, NULL },
	{ ID_SETTINGS,		"Settings",			"The .pk3 right-click entry, the skeleton copy, saving, the look of this toolbar" },
};
const int g_nBar = sizeof(g_bar) / sizeof(g_bar[0]);

enum { IDB_PREV = 100, IDB_NEXT };			// the arrows (handled here, not commands of the main window)
enum { GRIP = 12, ARROW = 20, SEP = 8, ICON_W = 28, FLOAT_W = 480, LEAST = 290 };
#define WM_BAR_ROW (WM_APP + 71)			// wParam: 1 to a row of its own, 0 back beside the main toolbar

// ---- the icons, drawn here so there are no picture files to keep in step (20 x 20)

using namespace Gdiplus;

Color C(unsigned rgb) { return Color(255, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }

void Poly(Graphics &g, const float *p, int n, unsigned fill, unsigned line)
{
	std::vector<PointF> v; for (int i = 0; i < n; i++) v.push_back(PointF(p[i * 2], p[i * 2 + 1]));
	SolidBrush b(C(fill)); Pen pen(C(line), 1.0f); pen.SetLineJoin(LineJoinRound);
	g.FillPolygon(&b, &v[0], n); g.DrawPolygon(&pen, &v[0], n);
}
void Lines(Graphics &g, const float *p, int n, unsigned c, float w)
{
	std::vector<PointF> v; for (int i = 0; i < n; i++) v.push_back(PointF(p[i * 2], p[i * 2 + 1]));
	Pen pen(C(c), w); pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound);
	g.DrawLines(&pen, &v[0], n);
}
void Ball(Graphics &g, float x, float y, float d, unsigned c)
{
	GraphicsPath path; path.AddEllipse(x, y, d, d);
	PathGradientBrush b(&path); b.SetCenterPoint(PointF(x + d * 0.35f, y + d * 0.3f)); b.SetCenterColor(Color(255, 255, 255, 255));
	Color edge = C(c); int n = 1; b.SetSurroundColors(&edge, &n);
	g.FillEllipse(&b, x, y, d, d);
	Pen pen(C(0x2a3550), 1.0f); g.DrawEllipse(&pen, x, y, d, d);
}
#define POLY(fill, line, ...)	{ const float p[] = { __VA_ARGS__ }; Poly(g, p, sizeof(p) / sizeof(p[0]) / 2, fill, line); }
#define LINES(c, w, ...)		{ const float p[] = { __VA_ARGS__ }; Lines(g, p, sizeof(p) / sizeof(p[0]) / 2, c, w); }

void DrawTool(Graphics &g, UINT id)
{
	switch (id)
	{
		case ID_PK3_OPEN:		// a folder
			POLY(0xe9a93a, 0x7a5210, 2,16, 2,4, 7,4, 9,6, 16,6, 16,16)
			POLY(0xffd27a, 0x7a5210, 2,16, 5,9, 19,9, 16,16)
			break;
		case ID_RC_PANEL:		// three sheets
			POLY(0xe0584c, 0x6b1f18, 10,10, 18,14, 10,18, 2,14)
			POLY(0x55b567, 0x1f5a2b, 10,6, 18,10, 10,14, 2,10)
			POLY(0x4f8fe6, 0x1d3f78, 10,2, 18,6, 10,10, 2,6)
			break;
		case ID_RC_TEXVIEW:		// a picture
			POLY(0xcfe6ff, 0x44505f, 2,3, 18,3, 18,17, 2,17)
			POLY(0x55b567, 0x2f7a40, 3,16, 8,8, 12,13, 14,11, 17,16)
			{ SolidBrush b(C(0xffb52e)); g.FillEllipse(&b, 12.0f, 5.0f, 3.5f, 3.5f); }
			break;
		case ID_RC_PICKMODE:	// an eyedropper
			LINES(0x37414f, 4.0f, 4,16, 11,9)
			LINES(0x9fd0ff, 2.0f, 4,16, 11,9)
			LINES(0x37414f, 5.0f, 13,7, 15.5f,4.5f)
			LINES(0x37414f, 2.5f, 9,6.5f, 13.5f,11)
			break;
		case ID_RC_EXPORT:		// out of a tray
			LINES(0x44505f, 2.0f, 3,11, 3,17, 17,17, 17,11)
			LINES(0x2f9a48, 2.4f, 10,13, 10,3)
			LINES(0x2f9a48, 2.4f, 6,7, 10,3, 14,7)
			break;
		case ID_SK_EDITOR:		// a shirt
			POLY(0x4f8fe6, 0x1d3f78, 7,3, 10,5, 13,3, 18.5f,6, 16.5f,10.5f, 14,9, 14,17, 6,17, 6,9, 3.5f,10.5f, 1.5f,6)
			break;
		case ID_FRANKENLAB:		// a flask
			POLY(0xf2f7f5, 0x3c4a46, 8,2, 12,2, 12,8, 17.5f,16, 16,18, 4,18, 2.5f,16, 8,8)
			POLY(0x5fd06f, 0x2c7a38, 6,12, 14,12, 17,16, 16,17.5f, 4,17.5f, 3,16)
			{ SolidBrush b(C(0xffffff)); g.FillEllipse(&b, 7.0f, 13.5f, 2.2f, 2.2f); g.FillEllipse(&b, 11.0f, 14.5f, 1.8f, 1.8f); }
			break;
		case ID_WINGCLIP:		// a wing
			POLY(0xf4f8ff, 0x4a6188, 2,15, 3,8, 8,4, 18.5f,2, 17.5f,6, 15,7, 16,10, 12.5f,10.5f, 13,13.5f, 9.5f,13.5f, 9,16.5f, 5.5f,15.5f)
			LINES(0x8fa6cc, 1.0f, 15,7, 8,8)
			LINES(0x8fa6cc, 1.0f, 12.5f,10.5f, 7,11)
			break;
		case ID_ANIMEDIT:		// someone running
			{ SolidBrush b(C(0x7a3fb8)); g.FillEllipse(&b, 11.0f, 1.0f, 4.5f, 4.5f); }
			LINES(0x7a3fb8, 2.4f, 11.5f,7, 9,11.5f)
			LINES(0x7a3fb8, 1.9f, 5,10.5f, 7,7.5f, 11.5f,7, 13,9.5f, 16,9)
			LINES(0x7a3fb8, 2.1f, 9,11.5f, 12.5f,13.5f, 12,18)
			LINES(0x7a3fb8, 2.1f, 9,11.5f, 7,15, 3,15.5f)
			break;
		case ID_SH_EDITOR:		// a shiny ball and a pencil
			Ball(g, 1.5f, 1.5f, 14, 0x2f5fd0);
			LINES(0x6b3d08, 4.4f, 10.5f,16.5f, 16.5f,10.5f)
			LINES(0xffb52e, 2.6f, 10.5f,16.5f, 16.5f,10.5f)
			break;
		case ID_SH_CHECK:		// ... and a tick
			Ball(g, 1.5f, 1.5f, 14, 0x2f5fd0);
			LINES(0xffffff, 5.0f, 8.5f,13, 11.5f,16, 17,9)
			LINES(0x229a3c, 2.8f, 8.5f,13, 11.5f,16, 17,9)
			break;
		case ID_SH_COPY:		// two of them
			Ball(g, 1.5f, 1.5f, 11, 0x9aa7bd);
			Ball(g, 7.0f, 7.0f, 11, 0x2f5fd0);
			break;
		case ID_SH_FIXES:		// ... and a spanner
			Ball(g, 1.5f, 1.5f, 14, 0x2f5fd0);
			LINES(0xffffff, 5.4f, 11,11, 17,17)
			LINES(0x4b5563, 3.2f, 11,11, 17,17)
			{ Pen w(C(0xffffff), 4.6f), p(C(0x4b5563), 2.6f); g.DrawArc(&w, 6.0f, 6.0f, 6.0f, 6.0f, -45.0f, 270.0f); g.DrawArc(&p, 6.0f, 6.0f, 6.0f, 6.0f, -45.0f, 270.0f); }
			break;
		case ID_PK3_MERGE:		// two boxes into one
			POLY(0xffd27a, 0x7a5210, 1,2, 6,2, 6,7, 1,7)
			POLY(0xffd27a, 0x7a5210, 1,13, 6,13, 6,18, 1,18)
			LINES(0x44505f, 1.6f, 7.5f,5, 10,10, 7.5f,15)
			POLY(0xe9a93a, 0x7a5210, 12,6, 19,6, 19,14, 12,14)
			LINES(0x7a5210, 1.0f, 12,9, 19,9)
			break;
		case ID_SETTINGS:		// a cog
		{
			GraphicsState st = g.Save();
			SolidBrush b(C(0x5b6676)), hole(Color(0, 0, 0, 0));
			g.TranslateTransform(10, 10);
			for (int i = 0; i < 8; i++) { g.FillRectangle(&b, -1.9f, -9.0f, 3.8f, 5.0f); g.RotateTransform(45); }
			g.FillEllipse(&b, -6.3f, -6.3f, 12.6f, 12.6f);
			g.SetCompositingMode(CompositingModeSourceCopy);
			g.FillEllipse(&hole, -2.6f, -2.6f, 5.2f, 5.2f);
			g.Restore(st);
			break;
		}
		case IDB_PREV:		LINES(0x333a45, 2.2f, 12,5, 7,10, 12,15) break;
		case IDB_NEXT:		LINES(0x333a45, 2.2f, 8,5, 13,10, 8,15) break;
		case IDB_PREV + 10:	LINES(0x333a45, 2.2f, 5,12, 10,7, 15,12) break;		// the same, for a bar on its side
		case IDB_NEXT + 10:	LINES(0x333a45, 2.2f, 5,8, 10,13, 15,8) break;
	}
}
HICON MakeIcon(UINT id)
{
	if (!GdiPlus_Ready()) return NULL;
	Bitmap bmp(20, 20, PixelFormat32bppARGB);
	{ Graphics g(&bmp); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf); g.Clear(Color(0, 0, 0, 0)); DrawTool(g, id); }
	HICON h = NULL;
	return bmp.GetHICON(&h) == Ok ? h : NULL;
}

// ---- the bar

class CStudioBar : public CControlBar
{
public:
	std::vector<CButton *> m_btns;	// NULL: a gap
	std::vector<HICON> m_icon;
	std::vector<int> m_w;			// button widths with labels
	CButton m_prev, m_next;
	HICON m_arrow[4];
	CToolTipCtrl m_tips;
	CRect m_grip;
	int m_first, m_last;			// the first button shown when not all fit, and the last one that did
	bool m_bIcons, m_bArrows, m_bLaying;
	bool m_bAuto, m_bAsked;			// it went to a row of its own by itself, as the window got too narrow; a WM_BAR_ROW is on its way

	CStudioBar() : m_grip(0, 0, 0, 0), m_first(0), m_last(0), m_bIcons(false), m_bArrows(false), m_bLaying(false), m_bAuto(false), m_bAsked(false) { memset(m_arrow, 0, sizeof(m_arrow)); }
	virtual ~CStudioBar()
	{
		for (size_t i = 0; i < m_btns.size(); i++) delete m_btns[i];
		for (size_t i = 0; i < m_icon.size(); i++) if (m_icon[i]) ::DestroyIcon(m_icon[i]);
		for (int i = 0; i < 4; i++) if (m_arrow[i]) ::DestroyIcon(m_arrow[i]);
	}

	BOOL CreateBar(CFrameWnd *pFrame)
	{
		CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
		m_dwStyle = CBRS_TOP | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_FIXED | CBRS_BORDER_ANY;		// the grip is our own, wide enough to find
		if (!CWnd::Create(cls, "Mini-Studio tools", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 10, 10), pFrame, AFX_IDW_CONTROLBAR_FIRST + 40)) return FALSE;
		SetBarStyle(m_dwStyle);
		m_tips.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX);
		m_tips.SetMaxTipWidth(420);
		HFONT f = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
		NONCLIENTMETRICS ncm = { sizeof(ncm) };
		static HFONT s_ui = NULL;
		if (!s_ui && ::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) s_ui = ::CreateFontIndirect(&ncm.lfMessageFont);
		if (s_ui) f = s_ui;
		CClientDC dc(this);
		HGDIOBJ old = dc.SelectObject(f);
		for (int i = 0; i < g_nBar; i++)
		{
			m_icon.push_back(NULL);
			if (!g_bar[i].id) { m_btns.push_back(NULL); m_w.push_back(SEP); continue; }
			CButton *b = new CButton;
			b->Create(g_bar[i].label, WS_CHILD | BS_PUSHBUTTON, CRect(0, 0, 10, 10), this, g_bar[i].id);
			b->SendMessage(WM_SETFONT, (WPARAM)f);
			std::string name = g_bar[i].label; while (!name.empty() && name[name.size() - 1] == '.') name.erase(name.size() - 1);
			m_tips.AddTool(b, (name + ": " + g_bar[i].tip).c_str());
			m_btns.push_back(b);
			m_w.push_back(dc.GetTextExtent(g_bar[i].label).cx + 20);
		}
		dc.SelectObject(old);
		m_prev.Create("Previous tools", WS_CHILD | BS_PUSHBUTTON | BS_ICON, CRect(0, 0, 10, 10), this, IDB_PREV);
		m_next.Create("More tools", WS_CHILD | BS_PUSHBUTTON | BS_ICON, CRect(0, 0, 10, 10), this, IDB_NEXT);
		m_tips.AddTool(&m_prev, "Previous tools (or turn the mouse wheel over the toolbar)");
		m_tips.AddTool(&m_next, "More tools (or turn the mouse wheel over the toolbar)");
		m_tips.AddTool(this, "Drag to move this toolbar to another edge or let it float. Right-click for the choices.", CRect(0, 0, 0, 0), 1);
		for (int i = 0; i < 4; i++) m_arrow[i] = MakeIcon((i & 1 ? IDB_NEXT : IDB_PREV) + (i & 2 ? 10 : 0));
		m_tips.Activate(TRUE);
		SetIcons(Ini_GetInt("Studio", "icons", 0) != 0);
		return TRUE;
	}

	void SetIcons(bool bIcons)
	{
		m_bIcons = bIcons; m_first = 0;
		for (size_t i = 0; i < m_btns.size(); i++)
		{
			if (!m_btns[i]) continue;
			if (bIcons && !m_icon[i]) m_icon[i] = MakeIcon(g_bar[i].id);
			bool b = bIcons && m_icon[i];		// no icon could be made: the label stays
			m_btns[i]->ModifyStyle(b ? 0 : BS_ICON, b ? BS_ICON : 0);
			m_btns[i]->SetIcon(b ? m_icon[i] : NULL);
			m_btns[i]->Invalidate();
		}
	}

	bool Horz() const { return (m_dwStyle & CBRS_ORIENT_HORZ) != 0; }
	bool Floating() const { return (m_dwStyle & CBRS_FLOATING) != 0; }
	int Thick(bool bHorz) const { return bHorz ? 24 : m_bIcons ? ICON_W : *std::max_element(m_w.begin(), m_w.end()); }
	int Len(size_t i, bool bHorz) const { return !m_btns[i] ? SEP : bHorz ? (m_bIcons ? ICON_W : m_w[i]) + 2 : 26; }
	int Total(bool bHorz) const { int n = 0; for (size_t i = 0; i < m_btns.size(); i++) n += Len(i, bHorz); return n; }

	// the room this bar can have in its row (or column): what the bars beside it leave free
	int Room(bool bHorz)
	{
		CFrameWnd *pF = GetDockingFrame();
		if (!pF || !pF->m_hWnd) return 32000;
		CRect cr; pF->GetClientRect(&cr);
		int room = bHorz ? cr.Width() : cr.Height();
		if (!bHorz)
		{
			static const UINT others[] = { AFX_IDW_DOCKBAR_TOP, AFX_IDW_DOCKBAR_BOTTOM, AFX_IDW_STATUS_BAR };
			for (int i = 0; i < 3; i++) { CWnd *p = pF->GetDlgItem(others[i]); CRect r; if (p && p->IsWindowVisible()) { p->GetWindowRect(&r); room -= r.Height(); } }
		}
		if (m_pDockBar && !m_pDockBar->m_bFloating)
		{
			CPtrArray &a = m_pDockBar->m_arrBars;
			int me = m_pDockBar->FindBar(this), used = 0;
			auto bar = [&](int i) -> CControlBar * { void *p = a[i]; CControlBar *b = HIWORD(p) ? (CControlBar *)p : NULL; return b && b->IsVisible() ? b : NULL; };
			for (int i = me - 1; i >= 0 && a[i]; i--) if (CControlBar *b = bar(i))		// up to the far edge of the one before
			{
				CRect r; b->GetWindowRect(&r); m_pDockBar->ScreenToClient(&r);
				used = bHorz ? r.right : r.bottom;
				break;
			}
			for (int i = me + 1; me >= 0 && i < a.GetSize() && a[i]; i++) if (CControlBar *b = bar(i)) { CRect r; b->GetWindowRect(&r); used += bHorz ? r.Width() : r.Height(); }
			room -= used;
		}
		return room;
	}

	// floating: rows of at most FLOAT_W. Returns the size; with pPos also where each button goes
	CSize FloatSize(std::vector<CRect> *pPos)
	{
		int x = 0, y = 0, widest = 0, h = Thick(true) + 2;
		for (size_t i = 0; i < m_btns.size(); i++)
		{
			int n = Len(i, true);
			if (x > 0 && x + n > FLOAT_W) { x = 0; y += h; }
			if (pPos) pPos->push_back(m_btns[i] ? CRect(x, y, x + n - 2, y + h - 2) : CRect(0, 0, 0, 0));
			if (m_btns[i] || x > 0) x += n;
			widest = (std::max)(widest, x);
		}
		return CSize(widest, y + h);
	}

	virtual CSize CalcDynamicLayout(int nLength, DWORD dwMode)
	{
		if (Floating() || !(dwMode & (LM_HORZDOCK | LM_VERTDOCK)))
		{
			CRect border(0, 0, 0, 0); CalcInsideRect(border, TRUE);
			CSize s = FloatSize(NULL);
			return CSize(s.cx + 4 - border.Width(), s.cy + 4 - border.Height());
		}
		return CControlBar::CalcDynamicLayout(nLength, dwMode);
	}
	virtual CSize CalcFixedLayout(BOOL, BOOL bHorz)
	{
		CRect border(0, 0, 0, 0); CalcInsideRect(border, bHorz);		// negative insets: the borders
		int len = GRIP + Total(bHorz != 0) + 4 - (bHorz ? border.Width() : border.Height());
		int room = Room(bHorz != 0);
		if (bHorz) CheckRow(len, room);
		len = (std::min)(len, (std::max)((int)LEAST, room));
		return bHorz ? CSize(len, Thick(true) + 4 - border.Height()) : CSize(Thick(false) + 4 - border.Width(), len);
	}
	void CheckRow(int len, int room);		// too little room beside the main toolbar: ask to go to the next row, and back
	afx_msg LRESULT OnBarRow(WPARAM wParam, LPARAM);
	virtual void OnUpdateCmdUI(CFrameWnd *, BOOL) {}

	void Put(CWnd &w, bool bShow, int x = 0, int y = 0, int cx = 0, int cy = 0)
	{
		if (!bShow)
		{
			if (::GetFocus() == w.m_hWnd && AfxGetMainWnd()) AfxGetMainWnd()->SetFocus();		// the keyboard doesn't stay on a hidden button
			w.ShowWindow(SW_HIDE); return;
		}
		w.SetWindowPos(NULL, x, y, cx, cy, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
	}

	void LayoutButtons()
	{
		if (m_bLaying || !m_next.m_hWnd || m_btns.size() != (size_t)g_nBar) return;
		m_bLaying = true;
		CRect rc; GetClientRect(&rc);
		if (Floating())
		{
			CalcInsideRect(rc, TRUE);
			std::vector<CRect> pos; FloatSize(&pos);
			for (size_t i = 0; i < m_btns.size(); i++) if (m_btns[i]) Put(*m_btns[i], true, rc.left + 2 + pos[i].left, rc.top + 2 + pos[i].top, pos[i].Width(), pos[i].Height());
			Put(m_prev, false); Put(m_next, false);
			m_bArrows = false; m_first = 0; m_grip.SetRectEmpty();
		}
		else
		{
			bool h = Horz();
			if (CWnd *p = GetDockingFrame()) { CRect pr; p->GetClientRect(&pr); p->ClientToScreen(&pr); ScreenToClient(&pr); rc.IntersectRect(CRect(rc), pr); }		// only what can be seen
			CalcInsideRect(rc, h);
			int a = (h ? rc.left : rc.top) + GRIP, b = (h ? rc.right : rc.bottom) - 1, thick = (h ? rc.Height() : rc.Width()) - 4;
			m_grip = h ? CRect(rc.left, rc.top, a, rc.bottom) : CRect(rc.left, rc.top, rc.right, a);
			int n = (int)m_btns.size();
			m_bArrows = b - a < Total(h) - 2;
			if (!m_bArrows) m_first = 0;
			else
			{
				a += ARROW + 2; b -= ARROW + 2;
				int most = n, room = b - a + 2;		// never scroll further than needed to show the last button
				while (most > 0 && room - Len(most - 1, h) >= 0) room -= Len(--most, h);
				if (most >= n) most = n - 1;
				m_first = (std::max)(0, (std::min)(m_first, most));
			}
			int at = a; bool bFull = false; m_last = m_first;
			for (int i = 0; i < n; i++)
			{
				int len = Len(i, h);
				bool bShow = i >= m_first && !bFull && at + len - 2 <= b;
				if (i >= m_first && !bShow) bFull = true;
				if (m_btns[i])
				{
					if (h) Put(*m_btns[i], bShow, at, rc.top + 2, len - 2, thick); else Put(*m_btns[i], bShow, rc.left + 2, at, thick, len - 2);
				}
				else if (bShow && i == m_first && m_bArrows) len = 0;		// no gap right after the arrow
				if (bShow) { at += len; m_last = i; }
			}
			if (m_bArrows)
			{
				m_prev.SetIcon(m_arrow[h ? 0 : 2]); m_next.SetIcon(m_arrow[h ? 1 : 3]);
				if (h) { Put(m_prev, true, a - ARROW - 2, rc.top + 2, ARROW, thick); Put(m_next, true, b + 2, rc.top + 2, ARROW, thick); }
				else { Put(m_prev, true, rc.left + 2, a - ARROW - 2, thick, ARROW); Put(m_next, true, rc.left + 2, b + 2, thick, ARROW); }
				m_prev.EnableWindow(m_first > 0); m_next.EnableWindow(m_last < n - 1);
			}
			else { Put(m_prev, false); Put(m_next, false); }
		}
		if (m_tips.m_hWnd) m_tips.SetToolRect(this, 1, m_grip);
		InvalidateRect(m_grip);
		m_bLaying = false;
	}

	// a page on or back
	void Step(bool bOn)
	{
		if (!m_bArrows) return;
		int old = m_first;
		if (bOn) m_first = m_last + 1;
		else
		{
			CRect rc; GetClientRect(&rc);
			int room = (Horz() ? rc.Width() : rc.Height()) - GRIP - 2 * ARROW - 16;
			while (m_first > 0 && room - Len(m_first - 1, Horz()) >= 0) room -= Len(--m_first, Horz());
			if (m_first == old) m_first--;
		}
		LayoutButtons();
	}

	virtual void DoPaint(CDC *pDC)
	{
		CControlBar::DoPaint(pDC);
		if (m_grip.IsRectEmpty()) return;
		bool h = Horz();		// two rows of dots
		for (int i = 4; i < (h ? m_grip.Height() : m_grip.Width()) - 5; i += 4) for (int j = 2; j <= 6; j += 4)
		{
			int x = m_grip.left + (h ? j : i), y = m_grip.top + (h ? i : j);
			pDC->FillSolidRect(x + 1, y + 1, 2, 2, ::GetSysColor(COLOR_BTNHIGHLIGHT));
			pDC->FillSolidRect(x, y, 2, 2, ::GetSysColor(COLOR_BTNSHADOW));
		}
	}

	afx_msg void OnSize(UINT n, int cx, int cy) { CControlBar::OnSize(n, cx, cy); LayoutButtons(); }
	afx_msg void OnWindowPosChanged(WINDOWPOS *wp) { CControlBar::OnWindowPosChanged(wp); LayoutButtons(); }
	afx_msg void OnPrev() { Step(false); }
	afx_msg void OnNext() { Step(true); }
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt) { if (!m_bArrows) return CControlBar::OnMouseWheel(nFlags, zDelta, pt); Step(zDelta < 0); return TRUE; }
	afx_msg BOOL OnSetCursor(CWnd *pWnd, UINT nHit, UINT msg)
	{
		CPoint p; ::GetCursorPos(&p); ScreenToClient(&p);
		if (pWnd == this && m_grip.PtInRect(p)) { ::SetCursor(::LoadCursor(NULL, IDC_SIZEALL)); return TRUE; }
		return CControlBar::OnSetCursor(pWnd, nHit, msg);
	}
	afx_msg void OnContextMenu(CWnd *, CPoint pt)
	{
		CMenu m; m.CreatePopupMenu(); Studio_BarFillMenu(&m);
		if (pt.x == -1 && pt.y == -1) { CRect r; GetWindowRect(&r); pt = r.TopLeft() + CSize(12, 12); }
		m.TrackPopupMenu(TPM_LEFTALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, AfxGetMainWnd());
	}
	virtual BOOL PreTranslateMessage(MSG *pMsg) { if (m_tips.m_hWnd) m_tips.RelayEvent(pMsg); return CControlBar::PreTranslateMessage(pMsg); }
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CStudioBar, CControlBar)
	ON_WM_SIZE()
	ON_WM_WINDOWPOSCHANGED()
	ON_WM_MOUSEWHEEL()
	ON_WM_SETCURSOR()
	ON_WM_CONTEXTMENU()
	ON_MESSAGE(WM_BAR_ROW, OnBarRow)
	ON_BN_CLICKED(IDB_PREV, OnPrev)
	ON_BN_CLICKED(IDB_NEXT, OnNext)
END_MESSAGE_MAP()

CStudioBar *g_pBar = NULL;

// where it is. The numbers are kept in the settings file
enum { AT_BESIDE, AT_ROW, AT_LEFT, AT_RIGHT, AT_BOTTOM, AT_FLOAT, AT_ROW_ABOVE, AT_BEFORE };

int Where(void)
{
	if (g_pBar->Floating()) return AT_FLOAT;
	DWORD st = g_pBar->GetBarStyle();
	if (st & CBRS_ALIGN_LEFT) return AT_LEFT;
	if (st & CBRS_ALIGN_RIGHT) return AT_RIGHT;
	if (st & CBRS_ALIGN_BOTTOM) return AT_BOTTOM;
	if (!g_pBar->m_pDockBar) return AT_BESIDE;
	CPtrArray &a = g_pBar->m_pDockBar->m_arrBars;
	int me = g_pBar->m_pDockBar->FindBar(g_pBar);
	auto real = [&](int i) { return i >= 0 && i < a.GetSize() && a[i] && HIWORD(a[i]); };
	for (int i = me - 1; i >= 0 && a[i]; i--) if (real(i)) return AT_BESIDE;
	for (int i = me + 1; me >= 0 && i < a.GetSize() && a[i]; i++) if (real(i)) return AT_BEFORE;
	for (int i = 0; i < me; i++) if (real(i)) return AT_ROW;
	return AT_ROW_ABOVE;
}

void Place(CFrameWnd *pF, int where, CPoint ptFloat)
{
	CControlBar *pMain = pF->GetControlBar(AFX_IDW_TOOLBAR);
	bool bMainTop = pMain && pMain->IsVisible() && !pMain->IsFloating() && (pMain->GetBarStyle() & CBRS_ALIGN_TOP);
	CRect r(0, 0, 0, 0);
	if (bMainTop) { pF->RecalcLayout(); pMain->GetWindowRect(&r); }
	switch (where)
	{
		case AT_LEFT:	pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_LEFT); break;
		case AT_RIGHT:	pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_RIGHT); break;
		case AT_BOTTOM:	pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_BOTTOM); break;
		case AT_FLOAT:	pF->FloatControlBar(g_pBar, ptFloat); break;
		case AT_ROW_ABOVE: if (bMainTop) { r.OffsetRect(0, -2 * r.Height() - 8); pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_TOP, &r); break; }
		case AT_ROW:
			if (bMainTop && pMain->m_pDockBar) { pMain->m_pDockBar->GetWindowRect(&r); r.top = r.bottom + 40; r.bottom = r.top + 28; pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_TOP, &r); }
			else pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_TOP);
			break;
		case AT_BEFORE:	if (bMainTop) { r.OffsetRect(-4, 0); pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_TOP, &r); break; }
		default:
			if (bMainTop) { r.OffsetRect(r.Width() + 2, 0); pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_TOP, &r); }
			else pF->DockControlBar(g_pBar, AFX_IDW_DOCKBAR_TOP);
	}
	g_pBar->m_first = 0;
	g_pBar->m_bAuto = false;
	pF->RecalcLayout();
}

void CStudioBar::CheckRow(int len, int room)
{
	if (m_bAsked || !m_pDockBar || m_pDockBar->m_bFloating || !IsVisible()) return;
	int go = -1;
	if (room < (std::min)(len, (int)LEAST) && Where() == AT_BESIDE) go = 1;
	else if (m_bAuto && Where() == AT_ROW)
	{
		CFrameWnd *pF = GetDockingFrame();
		CControlBar *pMain = pF ? pF->GetControlBar(AFX_IDW_TOOLBAR) : NULL;
		CRect cr, r; if (!pMain) return;
		pF->GetClientRect(&cr); pMain->GetWindowRect(&r); pF->ScreenToClient(&r);
		if (cr.right - r.right >= (std::min)(len, (int)LEAST) + 20) go = 0;
	}
	if (go >= 0) m_bAsked = PostMessage(WM_BAR_ROW, go) != 0;		// not from inside the layout itself
}

LRESULT CStudioBar::OnBarRow(WPARAM wParam, LPARAM)
{
	CFrameWnd *pF = GetDockingFrame();
	if (pF && !Floating() && Where() == (wParam ? AT_BESIDE : AT_ROW)) { Place(pF, wParam ? AT_ROW : AT_BESIDE, CPoint(0, 0)); m_bAuto = wParam != 0; }
	m_bAsked = false;
	return 0;
}

void Relayout(void)
{
	if (g_pBar->Floating()) { CFrameWnd *pMini = g_pBar->GetParentFrame(); if (pMini) pMini->RecalcLayout(); }
	CFrameWnd *pF = g_pBar->GetDockingFrame();
	if (pF) pF->RecalcLayout();
	g_pBar->LayoutButtons();
	g_pBar->Invalidate();
}

}	// anonymous namespace


CControlBar *Studio_CreateBar(CFrameWnd *pFrame)
{
	if (g_pBar) return g_pBar;
	g_pBar = new CStudioBar;
	if (!g_pBar->CreateBar(pFrame)) { delete g_pBar; g_pBar = NULL; return NULL; }
	g_pBar->EnableDocking(CBRS_ALIGN_ANY);
	CPoint pt(Ini_GetInt("StudioBar", "fx", 240), Ini_GetInt("StudioBar", "fy", 240));
	if (!::MonitorFromPoint(CPoint(pt.x + 20, pt.y + 10), MONITOR_DEFAULTTONULL)) pt = CPoint(240, 240);
	Place(pFrame, Ini_GetInt("StudioBar", "place", AT_BESIDE), pt);
	if (!Ini_GetInt("Studio", "bar", 1)) pFrame->ShowControlBar(g_pBar, FALSE, FALSE);
	return g_pBar;
}

CControlBar *Studio_Bar(void) { return g_pBar; }

void Studio_BarSave(void)
{
	if (!g_pBar || !g_pBar->m_hWnd) return;
	int w = Where();
	if (w == AT_ROW && g_pBar->m_bAuto) w = AT_BESIDE;
	Ini_SetInt("StudioBar", "place", w);
	if (w != AT_FLOAT) return;
	CFrameWnd *pMini = g_pBar->GetParentFrame();
	CRect r; if (pMini) { pMini->GetWindowRect(&r); Ini_SetInt("StudioBar", "fx", r.left); Ini_SetInt("StudioBar", "fy", r.top); }
}

void Studio_BarReset(void)
{
	CFrameWnd *pF = g_pBar ? g_pBar->GetDockingFrame() : NULL;
	if (pF) { Place(pF, AT_BESIDE, CPoint(240, 240)); Studio_BarSave(); }
}

bool Studio_BarIcons(void) { return g_pBar ? g_pBar->m_bIcons : Ini_GetInt("Studio", "icons", 0) != 0; }
void Studio_BarSetIcons(bool bIcons)
{
	Ini_SetInt("Studio", "icons", bIcons ? 1 : 0);
	if (!g_pBar) return;
	g_pBar->SetIcons(bIcons);
	Relayout();
}

void Studio_BarFillMenu(CMenu *pMenu)
{
	pMenu->AppendMenu(MF_STRING, ID_STUDIO_BAR, "&Show the Studio toolbar");
	pMenu->AppendMenu(MF_STRING, ID_SB_ICONS, "&Icons instead of names");
	pMenu->AppendMenu(MF_SEPARATOR);
	pMenu->AppendMenu(MF_STRING, ID_SB_BESIDE, "At the top, &next to the main toolbar");
	pMenu->AppendMenu(MF_STRING, ID_SB_ROW, "At the top, on a ro&w of its own");
	pMenu->AppendMenu(MF_STRING, ID_SB_LEFT, "On the &left");
	pMenu->AppendMenu(MF_STRING, ID_SB_RIGHT, "On the &right");
	pMenu->AppendMenu(MF_STRING, ID_SB_BOTTOM, "At the &bottom");
	pMenu->AppendMenu(MF_STRING, ID_SB_FLOAT, "&Floating");
}

bool Studio_BarCommand(UINT nID)
{
	if (nID < ID_SB_ICONS || nID > ID_SB_FLOAT) return false;
	CFrameWnd *pF = (CFrameWnd *)AfxGetMainWnd();
	if (!g_pBar || !pF) return true;
	if (nID == ID_SB_ICONS) { Studio_BarSetIcons(!g_pBar->m_bIcons); return true; }
	if (!(g_pBar->GetStyle() & WS_VISIBLE)) { pF->ShowControlBar(g_pBar, TRUE, FALSE); Ini_SetInt("Studio", "bar", 1); }
	CRect r; pF->GetWindowRect(&r);
	Place(pF, AT_BESIDE + (nID - ID_SB_BESIDE), CPoint(r.left + 120, r.top + 160));
	Relayout();
	Studio_BarSave();
	return true;
}

void Studio_BarUpdateUI(CCmdUI *pCmdUI)
{
	if (!g_pBar) { pCmdUI->Enable(FALSE); return; }
	if (pCmdUI->m_nID == ID_SB_ICONS) { pCmdUI->SetCheck(g_pBar->m_bIcons ? 1 : 0); return; }
	int w = Where(); if (w == AT_BEFORE) w = AT_BESIDE; if (w == AT_ROW_ABOVE) w = AT_ROW;
	pCmdUI->SetRadio((g_pBar->GetStyle() & WS_VISIBLE) && w == (int)(pCmdUI->m_nID - ID_SB_BESIDE));
}
