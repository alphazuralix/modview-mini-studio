// Filename:-	dockhost.cpp
//
// See dockhost.h
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "modviewdoc.h"
#include "modviewtreeview.h"
#include "modviewview.h"
#include "recolor_ui.h"
#include "ui_layout.h"
#include "dockhost.h"
#include "studio.h"
#include <algorithm>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

extern bool g_bInSizeMove;					// mainfrm.cpp: skips rendering while a window is being resized
extern void ModelList_ForceRedraw(void);

CDockHost *g_pDockHost = NULL;

#define BAR_SIZE		6
#define MIN_TREE		80
#define MIN_RENDER		120
#define DEF_TREE_W		150
#define DEF_TREE_H		190

// ============================================================================================ floating window

class CFloatRender : public CWnd
{
public:
	CView *m_pView;

	CFloatRender() : m_pView(NULL) {}

	BOOL CreateFloat(CWnd *pOwner)
	{
		CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)::GetStockObject(BLACK_BRUSH));
		CRect r(100, 100, 100 + 900, 100 + 700);
		return CreateEx(0, cls, "ModView - 3D view", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_CLIPCHILDREN,
						r, pOwner, 0);
	}

	void FitView(void)
	{
		if (!m_pView || !m_pView->m_hWnd) return;
		CRect rc; GetClientRect(&rc);
		m_pView->MoveWindow(0, 0, rc.Width(), rc.Height(), TRUE);
	}

	void SaveRect(void)
	{
		if (!IsWindowVisible() || IsIconic()) return;
		CRect r; GetWindowRect(&r);
		Ini_SetInt("Dock", "fx", r.left); Ini_SetInt("Dock", "fy", r.top);
		Ini_SetInt("Dock", "fw", r.Width()); Ini_SetInt("Dock", "fh", r.Height());
		Ini_SetInt("Dock", "fmax", IsZoomed() ? 1 : 0);
	}

	afx_msg void OnSize(UINT n, int cx, int cy) { CWnd::OnSize(n, cx, cy); FitView(); }
	afx_msg void OnClose() { if (g_pDockHost) g_pDockHost->Attach(); }
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { p->ptMinTrackSize.x = 260; p->ptMinTrackSize.y = 200; }
	afx_msg BOOL OnEraseBkgnd(CDC *) { return TRUE; }
	afx_msg void OnSetFocus(CWnd *) { if (m_pView) m_pView->SetFocus(); }
	afx_msg LRESULT OnEnterSizeMove(WPARAM, LPARAM) { g_bInSizeMove = true; return 0; }
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM)
	{
		g_bInSizeMove = false;
		SaveRect();
		ModelList_ForceRedraw();
		return 0;
	}
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CFloatRender, CWnd)
	ON_WM_SIZE()
	ON_WM_CLOSE()
	ON_WM_GETMINMAXINFO()
	ON_WM_ERASEBKGND()
	ON_WM_SETFOCUS()
	ON_MESSAGE(WM_ENTERSIZEMOVE, OnEnterSizeMove)
	ON_MESSAGE(WM_EXITSIZEMOVE, OnExitSizeMove)
END_MESSAGE_MAP()

// ============================================================================================ host

BEGIN_MESSAGE_MAP(CDockHost, CWnd)
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SETCURSOR()
	ON_WM_LBUTTONDOWN()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONUP()
	ON_WM_CAPTURECHANGED()
END_MESSAGE_MAP()

CDockHost::CDockHost()
	: m_pTree(NULL), m_pRender(NULL), m_side(SIDE_RIGHT), m_tw(DEF_TREE_W), m_th(DEF_TREE_H),
	  m_bFloating(false), m_bDrag(false), m_bDragS(false), m_pFloat(NULL), m_pStudio(NULL), m_sw(460), m_bStudio(false)
{
	m_bar.SetRectEmpty();
	m_sbar.SetRectEmpty();
}

// studio.cpp: the pane got its first tool / lost its last one
void Studio_PaneChanged(bool bShown) { if (g_pDockHost) g_pDockHost->ShowStudio(bShown); }
void Studio_WantWidth(int iWidth)
{
	if (!g_pDockHost || !g_pDockHost->m_hWnd) return;
	CRect rc; g_pDockHost->GetClientRect(&rc);
	int cap = rc.Width() * 6 / 10;
	if (iWidth > cap) iWidth = cap;
	if (iWidth > g_pDockHost->m_sw) { g_pDockHost->m_sw = iWidth; g_pDockHost->Layout(); }
}

BOOL CDockHost::CreateHost(CFrameWnd *pFrame, CCreateContext *pContext)
{
	CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
	// the main frame lays out whatever child has this id as its client area
	if (!CreateEx(0, cls, "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, CRect(0, 0, 10, 10), pFrame, AFX_IDW_PANE_FIRST, pContext))
		return FALSE;

	// the saved layout
	m_side = Ini_GetInt("Dock", "side", SIDE_RIGHT);
	if (m_side < 0 || m_side > 3) m_side = SIDE_RIGHT;
	m_tw = Ini_GetInt("Dock", "tw", DEF_TREE_W);
	m_th = Ini_GetInt("Dock", "th", DEF_TREE_H);
	if (m_tw < MIN_TREE || m_tw > 4000) m_tw = DEF_TREE_W;
	if (m_th < MIN_TREE || m_th > 4000) m_th = DEF_TREE_H;

	// the two views, created like a splitter pane would (no border: the bar is drawn here)
	const DWORD style = (AFX_WS_DEFAULT_VIEW & ~WS_BORDER) | WS_CLIPSIBLINGS;
	CRect rc(0, 0, 100, 100);

	CWnd *pT = (CWnd *)RUNTIME_CLASS(CModViewTreeView)->CreateObject();
	if (!pT || !pT->Create(NULL, NULL, style, rc, this, AFX_IDW_PANE_FIRST + 16, pContext)) { delete pT; return FALSE; }
	m_pTree = (CView *)pT;

	CWnd *pR = (CWnd *)RUNTIME_CLASS(CModViewView)->CreateObject();
	if (!pR || !pR->Create(NULL, NULL, style, rc, this, AFX_IDW_PANE_FIRST + 17, pContext)) { delete pR; return FALSE; }
	m_pRender = (CView *)pR;

	g_pDockHost = this;
	m_sw = Ini_GetInt("Dock", "sw", 460);
	if (m_sw < 260 || m_sw > 3000) m_sw = 460;
	m_pStudio = Studio_CreatePane(this);
	pFrame->SetActiveView(m_pRender, FALSE);
	return TRUE;
}

void CDockHost::Layout(void)
{
	if (!m_hWnd || !m_pTree || !m_pRender) return;
	CRect rc; GetClientRect(&rc);
	int cx = rc.Width(), cy = rc.Height();
	if (cx <= 0 || cy <= 0) return;

	// the Studio pane takes the right edge; tree and 3D view share what is left
	m_sbar.SetRectEmpty();
	if (m_bStudio && m_pStudio && m_pStudio->m_hWnd)
	{
		int maxS = std::max(260, cx - MIN_TREE - BAR_SIZE - (m_bFloating ? 0 : MIN_RENDER + BAR_SIZE));
		m_sw = std::max(260, std::min(m_sw, maxS));
		m_pStudio->MoveWindow(cx - m_sw, 0, m_sw, cy, TRUE);
		m_sbar.SetRect(cx - m_sw - BAR_SIZE, 0, cx - m_sw, cy);
		InvalidateRect(m_sbar, FALSE);
		cx -= m_sw + BAR_SIZE;
		if (cx < 40) cx = 40;
	}

	if (m_bFloating)
	{
		m_bar.SetRectEmpty();
		m_pTree->MoveWindow(0, 0, cx, cy, TRUE);
		return;
	}

	bool horiz = (m_side == SIDE_RIGHT || m_side == SIDE_LEFT);
	int total = horiz ? cx : cy;
	int &t = horiz ? m_tw : m_th;
	int maxT = std::max(MIN_TREE, total - MIN_RENDER - BAR_SIZE);
	t = std::max(MIN_TREE, std::min(t, maxT));

	CRect rT, rR;
	switch (m_side)
	{
		case SIDE_RIGHT:	rT.SetRect(0, 0, t, cy);						m_bar.SetRect(t, 0, t + BAR_SIZE, cy);					rR.SetRect(t + BAR_SIZE, 0, cx, cy); break;
		case SIDE_LEFT:		rR.SetRect(0, 0, cx - t - BAR_SIZE, cy);		m_bar.SetRect(cx - t - BAR_SIZE, 0, cx - t, cy);		rT.SetRect(cx - t, 0, cx, cy); break;
		case SIDE_TOP:		rR.SetRect(0, 0, cx, cy - t - BAR_SIZE);		m_bar.SetRect(0, cy - t - BAR_SIZE, cx, cy - t);		rT.SetRect(0, cy - t, cx, cy); break;
		default:			rT.SetRect(0, 0, cx, t);						m_bar.SetRect(0, t, cx, t + BAR_SIZE);					rR.SetRect(0, t + BAR_SIZE, cx, cy); break;
	}
	m_pTree->MoveWindow(rT, TRUE);
	m_pRender->MoveWindow(rR, TRUE);
	InvalidateRect(m_bar, FALSE);
}

void CDockHost::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	Layout();
}

void CDockHost::OnPaint()
{
	CPaintDC dc(this);
	for (int k = 0; k < 2; k++)
	{
		const CRect &bar = k ? m_sbar : m_bar;
		if (bar.IsRectEmpty()) continue;
		dc.FillSolidRect(bar, ::GetSysColor(COLOR_BTNFACE));
		// a thin groove in the middle of the bar
		CRect g = bar;
		if (bar.Width() < bar.Height()) { g.left = g.CenterPoint().x - 1; g.right = g.left + 2; g.DeflateRect(0, 2); }
		else { g.top = g.CenterPoint().y - 1; g.bottom = g.top + 2; g.DeflateRect(2, 0); }
		dc.FillSolidRect(g, ::GetSysColor(COLOR_3DSHADOW));
	}
}

BOOL CDockHost::OnSetCursor(CWnd *pWnd, UINT nHitTest, UINT message)
{
	CPoint pt; ::GetCursorPos(&pt); ScreenToClient(&pt);
	if (m_bDragS || m_sbar.PtInRect(pt)) { ::SetCursor(::LoadCursor(NULL, IDC_SIZEWE)); return TRUE; }
	if (!m_bFloating && (m_bDrag || m_bar.PtInRect(pt)))
	{
		bool horiz = (m_side == SIDE_RIGHT || m_side == SIDE_LEFT);
		::SetCursor(::LoadCursor(NULL, horiz ? IDC_SIZEWE : IDC_SIZENS));
		return TRUE;
	}
	return CWnd::OnSetCursor(pWnd, nHitTest, message);
}

void CDockHost::OnLButtonDown(UINT nFlags, CPoint pt)
{
	if (m_sbar.PtInRect(pt))
	{
		m_bDragS = true;
		g_bInSizeMove = true;
		SetCapture();
		return;
	}
	if (!m_bFloating && m_bar.PtInRect(pt))
	{
		m_bDrag = true;
		g_bInSizeMove = true;		// same reason as when the main window is resized: no rendering while the surface changes
		SetCapture();
		return;
	}
	CWnd::OnLButtonDown(nFlags, pt);
}

void CDockHost::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (m_bDragS)
	{
		CRect rc; GetClientRect(&rc);
		m_sw = rc.Width() - pt.x - BAR_SIZE / 2;
		Layout();
		return;
	}
	if (m_bDrag)
	{
		CRect rc; GetClientRect(&rc);
		switch (m_side)
		{
			case SIDE_RIGHT:	m_tw = pt.x - BAR_SIZE / 2; break;
			case SIDE_LEFT:		m_tw = rc.Width() - pt.x - BAR_SIZE / 2; break;
			case SIDE_TOP:		m_th = rc.Height() - pt.y - BAR_SIZE / 2; break;
			default:			m_th = pt.y - BAR_SIZE / 2; break;
		}
		Layout();
		return;
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CDockHost::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (m_bDrag || m_bDragS) { ReleaseCapture(); return; }
	CWnd::OnLButtonUp(nFlags, pt);
}

void CDockHost::OnCaptureChanged(CWnd *pWnd)
{
	if (m_bDrag || m_bDragS)
	{
		m_bDrag = m_bDragS = false;
		g_bInSizeMove = false;
		SaveState();
		ModelList_ForceRedraw();
	}
	CWnd::OnCaptureChanged(pWnd);
}

void CDockHost::SaveState(void)
{
	Ini_SetInt("Dock", "side", m_side);
	Ini_SetInt("Dock", "floating", m_bFloating ? 1 : 0);
	Ini_SetInt("Dock", "tw", m_tw);
	Ini_SetInt("Dock", "th", m_th);
	Ini_SetInt("Dock", "sw", m_sw);
	if (m_pFloat) m_pFloat->SaveRect();
}

void CDockHost::Float(void)
{
	if (m_bFloating || !m_pRender) return;
	CFrameWnd *pFrame = GetParentFrame();

	if (!m_pFloat)
	{
		m_pFloat = new CFloatRender;
		if (!m_pFloat->CreateFloat(pFrame)) { delete m_pFloat; m_pFloat = NULL; return; }
	}
	m_pFloat->m_pView = m_pRender;
	m_pRender->SetParent(m_pFloat);
	m_bFloating = true;

	// where it goes: where it was last time, else beside the main window's current position
	CRect r;
	int fx = Ini_GetInt("Dock", "fx", -32000), fy = Ini_GetInt("Dock", "fy", -32000);
	int fw = Ini_GetInt("Dock", "fw", 0), fh = Ini_GetInt("Dock", "fh", 0);
	bool bSaved = false;
	if (fw >= 260 && fh >= 200 && fx != -32000)
	{
		POINT pt = { fx + 40, fy + 10 };
		bSaved = ::MonitorFromPoint(pt, MONITOR_DEFAULTTONULL) != NULL;
	}
	if (bSaved) r.SetRect(fx, fy, fx + fw, fy + fh);
	else
	{
		CRect mf; pFrame->GetWindowRect(&mf);
		r.SetRect(mf.left + 80, mf.top + 60, mf.left + 80 + 900, mf.top + 60 + 700);
	}
	m_pFloat->SetWindowPos(NULL, r.left, r.top, r.Width(), r.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
	if (bSaved && Ini_GetInt("Dock", "fmax", 0)) m_pFloat->ShowWindow(SW_SHOWMAXIMIZED);
	else m_pFloat->ShowWindow(SW_SHOWNA);
	m_pFloat->FitView();
	m_pRender->ShowWindow(SW_SHOW);

	Layout();
	SaveState();
	ModelList_ForceRedraw();
}

void CDockHost::Attach(int iSide)
{
	if (!m_pRender) return;
	if (iSide >= 0 && iSide <= 3) m_side = iSide;

	if (m_bFloating)
	{
		if (m_pFloat) m_pFloat->SaveRect();
		m_pRender->SetParent(this);
		if (m_pFloat) m_pFloat->ShowWindow(SW_HIDE);
		m_bFloating = false;
	}
	Layout();
	m_pRender->SetFocus();
	SaveState();
	ModelList_ForceRedraw();
}

void CDockHost::ResetLayout(void)
{
	m_tw = DEF_TREE_W; m_th = DEF_TREE_H;
	Attach(SIDE_RIGHT);
}

void CDockHost::RestoreFromSettings(void)
{
	if (Ini_GetInt("Dock", "floating", 0)) Float();
}

void CDockHost::PrepareForExit(void)
{
	Studio_ReleaseAll();		// the tools are torn down as the windows they were made as
	// bring the view back under the main window so it is torn down with it, and close the floating window
	if (m_bFloating && m_pRender) { m_pRender->SetParent(this); m_bFloating = false; }
	if (m_pFloat)
	{
		if (m_pFloat->m_hWnd) m_pFloat->DestroyWindow();
		delete m_pFloat;
		m_pFloat = NULL;
	}
}

// ============================================================================================ menu

bool Dock_HandleCommand(UINT nID)
{
	if (!g_pDockHost) return false;
	switch (nID)
	{
		case ID_LY_FLOAT:	if (g_pDockHost->IsFloating()) g_pDockHost->Attach(); else g_pDockHost->Float(); return true;
		case ID_LY_RIGHT:	g_pDockHost->Attach(CDockHost::SIDE_RIGHT); return true;
		case ID_LY_LEFT:	g_pDockHost->Attach(CDockHost::SIDE_LEFT); return true;
		case ID_LY_TOP:		g_pDockHost->Attach(CDockHost::SIDE_TOP); return true;
		case ID_LY_BOTTOM:	g_pDockHost->Attach(CDockHost::SIDE_BOTTOM); return true;
		case ID_LY_RESET:
		{
			if (AfxMessageBox("Put the 3D view back on the right of the model tree, move the toolbars back to the top, and forget the "
							  "remembered sizes and positions of the other windows?", MB_YESNO | MB_ICONQUESTION) != IDYES) return true;
			g_pDockHost->ResetLayout();
			extern void Layout_ResetAll(void);		// mainfrm.cpp
			Layout_ResetAll();
			return true;
		}
	}
	return false;
}

void Dock_UpdateCommandUI(CCmdUI *pCmdUI)
{
	if (!g_pDockHost) { pCmdUI->Enable(FALSE); return; }
	switch (pCmdUI->m_nID)
	{
		case ID_LY_FLOAT:	pCmdUI->SetCheck(g_pDockHost->IsFloating() ? 1 : 0); break;
		case ID_LY_RIGHT:	pCmdUI->SetRadio(!g_pDockHost->IsFloating() && g_pDockHost->Side() == CDockHost::SIDE_RIGHT); break;
		case ID_LY_LEFT:	pCmdUI->SetRadio(!g_pDockHost->IsFloating() && g_pDockHost->Side() == CDockHost::SIDE_LEFT); break;
		case ID_LY_TOP:		pCmdUI->SetRadio(!g_pDockHost->IsFloating() && g_pDockHost->Side() == CDockHost::SIDE_TOP); break;
		case ID_LY_BOTTOM:	pCmdUI->SetRadio(!g_pDockHost->IsFloating() && g_pDockHost->Side() == CDockHost::SIDE_BOTTOM); break;
	}
}

void Dock_InstallMenu(CMenu *pMenu)
{
	CMenu ly;
	ly.CreatePopupMenu();
	ly.AppendMenu(MF_STRING, ID_LY_FLOAT, "&Float the 3D view (detach it into its own window)");
	ly.AppendMenu(MF_SEPARATOR);
	ly.AppendMenu(MF_STRING, ID_LY_RIGHT, "Dock the 3D view on the &right of the model tree");
	ly.AppendMenu(MF_STRING, ID_LY_LEFT, "Dock the 3D view on the &left of the model tree");
	ly.AppendMenu(MF_STRING, ID_LY_TOP, "Dock the 3D view &above the model tree");
	ly.AppendMenu(MF_STRING, ID_LY_BOTTOM, "Dock the 3D view &below the model tree");
	ly.AppendMenu(MF_SEPARATOR);
	ly.AppendMenu(MF_STRING, ID_LY_RESET, "&Reset layout...");

	// right after the View menu
	int iPos = (int)pMenu->GetMenuItemCount() - 1;
	for (int i = 0; i < (int)pMenu->GetMenuItemCount(); i++)
	{
		CString s; pMenu->GetMenuString(i, s, MF_BYPOSITION);
		s.Remove('&');
		if (s.CompareNoCase("View") == 0) { iPos = i + 1; break; }
	}
	pMenu->InsertMenu(iPos, MF_BYPOSITION | MF_POPUP | MF_STRING, (UINT_PTR)ly.Detach(), "&Layout");
}
