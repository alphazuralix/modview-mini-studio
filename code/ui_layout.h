// Filename:-	ui_layout.h
//
// Shared window chrome for the windows added to ModView (layers panel, texture view, skin editor, shader editor,
// pk3 browser, settings, picker boxes):
//
//  - a settings file (ModView_layout.ini next to ModViewMiniStudio.exe, or in Documents if that folder can't be written to)
//    that remembers window sizes/positions and the dock layout between runs. It never touches the registry.
//  - CAutoLayout: puts a margin around everything in a window, sizes the window to fit its content, and lets the
//    user resize it, with the controls stretching or moving along (anchored) in a sensible way.
//

#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

#include <string>
#include <vector>
#include <utility>

// ---- the settings file
std::string	Ini_Path(void);
int			Ini_GetInt(const char *psSection, const char *psKey, int iDefault);
void		Ini_SetInt(const char *psSection, const char *psKey, int iValue);
std::string	Ini_GetString(const char *psSection, const char *psKey, const char *psDefault);
void		Ini_SetString(const char *psSection, const char *psKey, const char *psValue);

// ---- margins + resizing
#define UI_MARGIN	12		// space between the window border and the controls, in pixels

class CAutoLayout
{
public:
	// controls that take the extra height when the window gets taller: (control id, weight). The controls below them move down.
	typedef std::vector< std::pair<UINT, float> > Growers_t;

	CAutoLayout() : m_cx0(0), m_cy0(0), m_minOuter(0, 0) {}

	// Call once, after every child has been created. Gives the content a UI_MARGIN border, sizes the window to fit,
	// remembers the layout for OnSize, and restores the size/position saved under psKey last time.
	// The window should have been created with WS_THICKFRAME so it can be resized.
	// Returns true if a position saved earlier was restored (dialogs centre themselves when it returns false).
	bool Finish(CWnd *pWnd, const char *psKey, const Growers_t &growers = Growers_t());

	void OnSize(CWnd *pWnd, int cx, int cy);			// from WM_SIZE
	void OnGetMinMaxInfo(MINMAXINFO *p) const;			// from WM_GETMINMAXINFO: can't get smaller than the content
	void SaveRect(CWnd *pWnd) const;					// remembers the size/position (call when moved/resized/closed)

	bool Ready(void) const { return m_cx0 > 0; }

private:
	struct Item_t
	{
		HWND	h;
		CRect	r0;					// position in the window's client area at the minimum size
		float	fl, fr, ft, fb;		// how much of the extra width/height moves the left/right/top/bottom edge
		int		dropH;				// combo boxes: the extra height of the drop-down list
	};
	std::vector<Item_t>	m_items;
	int					m_cx0, m_cy0;	// client size at the minimum size
	CSize				m_minOuter;
	std::string			m_key;
};

// For a dialog or window class: put UI_LAYOUT_DECLARE(CBase) in the class body and UI_LAYOUT_MAP() in its message map,
// then call m_lay.Finish(...) once the controls exist (OnInitDialog / end of creation).
#define UI_LAYOUT_DECLARE(BASE) \
	CAutoLayout m_lay; \
	afx_msg void OnSize(UINT n, int cx, int cy) { BASE::OnSize(n, cx, cy); m_lay.OnSize(this, cx, cy); } \
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { m_lay.OnGetMinMaxInfo(p); } \
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM) { m_lay.SaveRect(this); return 0; }
#define UI_LAYOUT_MAP() \
	ON_WM_SIZE() \
	ON_WM_GETMINMAXINFO() \
	ON_MESSAGE(WM_EXITSIZEMOVE, OnExitSizeMove)

#endif	// #ifndef UI_LAYOUT_H
