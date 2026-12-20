// Filename:-	dockhost.h
//
// Replaces the fixed two-pane splitter of the main window. It holds the model tree and the 3D (render) view and lets the
// user choose where the render view goes: docked to the left, right, top or bottom of the tree (with a draggable bar
// between them), or floating in a window of its own that can be moved to another screen. The choice is remembered.
//

#ifndef DOCKHOST_H
#define DOCKHOST_H

class CFloatRender;

class CDockHost : public CWnd
{
public:
	enum { SIDE_RIGHT = 0, SIDE_LEFT = 1, SIDE_TOP = 2, SIDE_BOTTOM = 3 };	// where the render view is, relative to the tree

	CDockHost();

	// creates the host as the main frame's client pane, plus the tree view and the render view inside it
	BOOL CreateHost(CFrameWnd *pFrame, CCreateContext *pContext);

	void Float(void);					// take the render view out into its own window
	void Attach(int iSide = -1);		// put it back in the main window, on iSide (or where it was)
	void ResetLayout(void);				// render view on the right, default bar position
	void RestoreFromSettings(void);		// float again if it was floating last time (called once the main window exists)
	void PrepareForExit(void);			// bring the render view home so the window tears down normally

	bool IsFloating(void) const { return m_bFloating; }
	int  Side(void) const { return m_side; }

	// the main frame used to ask its splitter to repaint; that now means the 3D view
	void Invalidate(BOOL bErase = TRUE) { if (m_pRender && m_pRender->m_hWnd) m_pRender->Invalidate(bErase); }

	void SaveState(void);
	void Layout(void);

	CView	*m_pTree;
	CView	*m_pRender;

	// the Studio pane (studio.cpp) on the right edge, shown while it has tools in it
	CWnd	*m_pStudio;
	int		m_sw;					// its width
	bool	m_bStudio;				// shown
	void	ShowStudio(bool bShow) { m_bStudio = bShow; if (m_pStudio && m_pStudio->m_hWnd) m_pStudio->ShowWindow(bShow ? SW_SHOW : SW_HIDE); Layout(); }

protected:
	int				m_side, m_tw, m_th;		// tree width (for left/right) and height (for top/bottom), in pixels
	bool			m_bFloating, m_bDrag, m_bDragS;
	CRect			m_bar, m_sbar;		// the bar between tree and 3D view, and the one left of the Studio pane
	CFloatRender	*m_pFloat;

	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC *) { return TRUE; }
	afx_msg BOOL OnSetCursor(CWnd *pWnd, UINT nHitTest, UINT message);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnCaptureChanged(CWnd *pWnd);
	DECLARE_MESSAGE_MAP()
};

extern CDockHost *g_pDockHost;

// menu plumbing (commands live in recolor_ui.h as ID_LY_*)
bool Dock_HandleCommand(UINT nID);
void Dock_UpdateCommandUI(CCmdUI *pCmdUI);
void Dock_InstallMenu(CMenu *pMenu);

#endif	// #ifndef DOCKHOST_H
