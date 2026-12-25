// Filename:-	recolor_ui.cpp
//
// Layers panel + flat texture view for the recolor feature.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "MainFrm.h"
#include "model.h"
#include "textures.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "skin_editor.h"
#include "edit_common.h"
#include "shader_editor.h"
#include "ui_layout.h"
#include "studio.h"
#include "shader_tools.h"
#include "pk3.h"
#include "generic_stuff.h"
#include <commctrl.h>
#include <string>
#include <vector>
#include <set>
#include <algorithm>

class CRecolorPanel;
class CTexView;
static CRecolorPanel	*g_pPanel = NULL;
static CTexView			*g_pTexView = NULL;

static HFONT GuiFont(void)
{
	static HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
	return hf;
}

static std::string LowerStr(const CString &s)
{
	std::string r((LPCSTR)s);
	for (size_t i = 0; i < r.size(); i++) r[i] = (char)tolower((unsigned char)r[i]);
	return r;
}

// ============================================================================================ flat texture view

#define IDT_COMBO	3001
#define IDT_LAYERS	3002
#define IDT_OUTLINE	3003
#define IDT_DIM		3004
#define IDT_INFO	3005

class CTexView : public CWnd
{
public:
	CComboBox	m_combo;
	CButton		m_chkLayers, m_chkOutline, m_chkDim;
	CStatic		m_info;

	std::vector<std::string>	m_textures;
	std::string					m_cur;
	std::vector<unsigned char>	m_bgra;
	int			m_w, m_h;
	bool		m_hasMark;
	float		m_markU, m_markV;
	std::string	m_markSurf;

	CTexView() : m_w(0), m_h(0), m_hasMark(false), m_markU(0), m_markV(0) {}

	BOOL CreateView(CWnd *pOwner)
	{
		CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)GetStockObject(BLACK_BRUSH));
		CRect r(60, 120, 60 + 600, 120 + 640);
		{
			int sx = Ini_GetInt("Win_Texture", "x", -32000), sy = Ini_GetInt("Win_Texture", "y", -32000);
			int sw = Ini_GetInt("Win_Texture", "w", 0), sh = Ini_GetInt("Win_Texture", "h", 0);
			if (sw >= 400 && sh >= 300 && sx != -32000)
			{
				POINT pt = { sx + 40, sy + 10 };
				if (::MonitorFromPoint(pt, MONITOR_DEFAULTTONULL)) r = CRect(sx, sy, sx + sw, sy + sh);
			}
		}
		if (!CreateEx(WS_EX_TOOLWINDOW, cls, "Texture view", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, r, pOwner, 0))
			return FALSE;

		m_combo.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(12, 10, 270, 310), this, IDT_COMBO);
		m_chkLayers.Create("With layers", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(278, 11, 372, 31), this, IDT_LAYERS);
		m_chkOutline.Create("UV outline", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(380, 11, 466, 31), this, IDT_OUTLINE);
		m_chkDim.Create("Dim outside", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(474, 11, 570, 31), this, IDT_DIM);
		m_info.Create("", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, CRect(12, 38, 408, 56), this, IDT_INFO);
		m_chkLayers.SetCheck(BST_CHECKED);
		m_chkOutline.SetCheck(BST_CHECKED);
		m_chkDim.SetCheck(BST_UNCHECKED);
		::SendMessage(m_combo.m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
		::SendMessage(m_chkLayers.m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
		::SendMessage(m_chkOutline.m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
		::SendMessage(m_chkDim.m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
		::SendMessage(m_info.m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
		return TRUE;
	}

	void FillTextures(void)
	{
		std::vector<std::string> tex = Recolor_ModelTextures();
		if (tex == m_textures && m_combo.GetCount() == (int)tex.size()) return;
		m_textures = tex;
		m_combo.ResetContent();
		int iSel = -1;
		for (size_t i = 0; i < tex.size(); i++)
		{
			m_combo.AddString(tex[i].c_str());
			if (tex[i] == m_cur) iSel = (int)i;
		}
		if (iSel < 0 && !tex.empty()) iSel = 0;
		m_combo.SetCurSel(iSel);
		m_cur = iSel >= 0 ? tex[iSel] : std::string();
	}

	void SelectTexture(const std::string &t)
	{
		FillTextures();
		for (size_t i = 0; i < m_textures.size(); i++)
			if (m_textures[i] == t) { m_combo.SetCurSel((int)i); m_cur = t; break; }
	}

	void Rebuild(void);
	void DrawContent(CDC &dc, CRect rcClient);

	afx_msg void OnPaint()
	{
		CPaintDC dc(this);
		CRect rc; GetClientRect(&rc);
		DrawContent(dc, rc);
	}
	afx_msg BOOL OnEraseBkgnd(CDC *) { return TRUE; }
	afx_msg void OnClose() { SaveRect(); ShowWindow(SW_HIDE); }
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM) { SaveRect(); return 0; }
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { p->ptMinTrackSize.x = 420; p->ptMinTrackSize.y = 260; }
	void SaveRect(void)
	{
		if (!IsWindowVisible() || IsIconic()) return;
		CRect r; GetWindowRect(&r);
		Ini_SetInt("Win_Texture", "x", r.left); Ini_SetInt("Win_Texture", "y", r.top);
		Ini_SetInt("Win_Texture", "w", r.Width()); Ini_SetInt("Win_Texture", "h", r.Height());
	}
	afx_msg void OnComboChange()
	{
		int i = m_combo.GetCurSel();
		if (i >= 0 && i < (int)m_textures.size()) m_cur = m_textures[i];
		Rebuild();
	}
	afx_msg void OnOption() { Rebuild(); }
	afx_msg void OnSize(UINT n, int cx, int cy)
	{
		CWnd::OnSize(n, cx, cy);
		Invalidate(FALSE);
	}
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CTexView, CWnd)
	ON_WM_GETMINMAXINFO()
	ON_MESSAGE(WM_EXITSIZEMOVE, OnExitSizeMove)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_CLOSE()
	ON_WM_SIZE()
	ON_CBN_SELCHANGE(IDT_COMBO, OnComboChange)
	ON_BN_CLICKED(IDT_LAYERS, OnOption)
	ON_BN_CLICKED(IDT_OUTLINE, OnOption)
	ON_BN_CLICKED(IDT_DIM, OnOption)
END_MESSAGE_MAP()


// ============================================================================================ layers panel

#define IDC_LIST		2001
#define IDC_ADDTYPE		2002
#define IDC_ADD			2003
#define IDC_DEL			2004
#define IDC_UP			2005
#define IDC_DOWN		2006
#define IDC_DUP			2007
#define IDC_NAME		2008
#define IDC_OPACITY		2010
#define IDC_OPACITYV	2009
#define IDC_P0			2011		// 2011..2013 sliders
#define IDC_V0			2021		// 2021..2023 value labels
#define IDC_L0			2031		// 2031..2033 name labels
#define IDC_SWATCH		2040
#define IDC_SWATCHLBL	2041
#define IDC_USESEL		2042
#define IDC_SELSWATCH	2043
#define IDC_TOL			2044
#define IDC_TOLV		2045
#define IDC_FEATHER		2046
#define IDC_FEATHERV	2047
#define IDC_SURFLIST	2048
#define IDC_PICKMODE	2050
#define IDC_PICK_SURF	2051
#define IDC_PICK_COLOR	2052
#define IDC_PICK_BOTH	2053
#define IDC_STATUS		2054
#define IDC_BTN_TEX		2060
#define IDC_BTN_SAVE	2061
#define IDC_BTN_LOAD	2062
#define IDC_BTN_EXPORT	2063
#define IDC_SELLBL		2064
#define IDC_SURFLBL		2065
#define IDC_TOLLBL		2066
#define IDC_FEATHERLBL	2067
#define IDC_RLO			2070
#define IDC_RLOV		2071
#define IDC_RLOLBL		2072
#define IDC_RHI			2073
#define IDC_RHIV		2074
#define IDC_RHILBL		2075
#define IDC_RANGELBL	2076
#define IDC_SMOOTH		2077
#define IDC_SMOOTHV		2078
#define IDC_SMOOTHLBL	2079
#define IDC_OPLBL		2068
#define IDC_NAMELBL		2069

class CRecolorPanel : public CWnd
{
public:
	CListCtrl	m_list, m_surfList;
	CComboBox	m_addType;
	CButton		m_add, m_del, m_up, m_down, m_dup;
	CEdit		m_name;
	CSliderCtrl	m_opacity, m_p[3], m_tol, m_feather, m_rLo, m_rHi, m_smooth;
	CStatic		m_opacityV, m_v[3], m_l[3], m_tolV, m_featherV, m_rLoV, m_rHiV, m_rLoLbl, m_rHiLbl, m_rangeLbl, m_smoothV, m_smoothLbl;
	CStatic		m_swatch, m_swatchLbl, m_selSwatch, m_selLbl, m_surfLbl, m_tolLbl, m_featherLbl, m_opLbl, m_nameLbl, m_status;
	CButton		m_useSel, m_pickMode, m_pickSurf, m_pickColor, m_pickBoth;
	CButton		m_btnTex, m_btnSave, m_btnLoad, m_btnExport;
	CBrush		m_brSwatch, m_brSel;

	int			m_iSel;
	bool		m_bUpdating;
	CAutoLayout	m_lay;
	std::vector<std::string>	m_listedSurfs;		// surface names the checklist shows, to notice a different model

	enum { TIMER_APPLY = 1, TIMER_WATCH = 2 };

	CRecolorPanel() : m_iSel(-1), m_bUpdating(false) {}

	BOOL CreatePanel(CWnd *pOwner);
	RecolorLayer_t *Cur() { return RecolorLayers_Get(m_iSel); }

	void RefreshList(void);
	void LoadControls(void);
	void ShowForType(int iType);
	void Edited(bool bSurfacesChanged = false)
	{
		RecolorLayer_t *L = Cur();
		if (L && bSurfacesChanged) L->maskGen++;
		Recolor_Changed();
	}
	void SetSlider(CSliderCtrl &s, CStatic &v, int lo, int hi, int val)
	{
		s.SetRange(lo, hi, TRUE);
		s.SetPos(val);
		CString t; t.Format("%d", val);
		v.SetWindowText(t);
	}
	void SetColorBrush(CBrush &br, unsigned c) { br.DeleteObject(); br.CreateSolidBrush((COLORREF)c); }
	void OnPick(const RecolorPick_t &p);
	std::set<std::string> OverlaySurfaces()
	{
		RecolorLayer_t *L = Cur();
		return L ? L->surfaces : std::set<std::string>();
	}

	afx_msg void OnClose()
	{
		m_lay.SaveRect(this);
		ShowWindow(SW_HIDE);
		// pick mode takes over the left mouse button in the 3D view; with the panel gone nothing would show it is on
		g_bRecolorPickMode = false;
		m_pickMode.SetCheck(BST_UNCHECKED);
	}
	afx_msg void OnTimer(UINT_PTR nID)
	{
		if (nID == TIMER_APPLY) { KillTimer(TIMER_APPLY); Edited(); return; }
		if (nID == TIMER_WATCH)
		{
			// another model (or a skin with other surfaces) was loaded: the checklist must show the new surfaces,
			// or ticking one would pick a surface by its old position
			if (!IsWindowVisible() || m_bUpdating) return;
			const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
			bool bSame = surfs.size() == m_listedSurfs.size();
			for (size_t i = 0; bSame && i < surfs.size(); i++) bSame = surfs[i].name == m_listedSurfs[i];
			if (!bSame) LoadControls();
			return;
		}
		CWnd::OnTimer(nID);
	}
	afx_msg void OnSize(UINT n, int cx, int cy) { CWnd::OnSize(n, cx, cy); m_lay.OnSize(this, cx, cy);  }
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { m_lay.OnGetMinMaxInfo(p); }
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM) { m_lay.SaveRect(this); return 0; }
	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar *pSB);
	afx_msg HBRUSH OnCtlColor(CDC *pDC, CWnd *pWnd, UINT nCtlColor);
	afx_msg void OnAdd();
	afx_msg void OnDel();
	afx_msg void OnUp();
	afx_msg void OnDown();
	afx_msg void OnDup();
	afx_msg void OnNameChange();
	afx_msg void OnSwatch();
	afx_msg void OnSelSwatch();
	afx_msg void OnUseSel();
	afx_msg void OnPickMode();
	afx_msg void OnTexView() { RecolorUI_HandleCommand(ID_RC_TEXVIEW); }
	afx_msg void OnSave() { RecolorUI_HandleCommand(ID_RC_SAVE); }
	afx_msg void OnLoad() { RecolorUI_HandleCommand(ID_RC_LOAD); }
	afx_msg void OnExport() { RecolorUI_HandleCommand(ID_RC_EXPORT); }
	afx_msg void OnListChanged(NMHDR *pNMHDR, LRESULT *pResult);
	afx_msg void OnSurfListChanged(NMHDR *pNMHDR, LRESULT *pResult);
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CRecolorPanel, CWnd)
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_MESSAGE(WM_EXITSIZEMOVE, OnExitSizeMove)
	ON_WM_CLOSE()
	ON_WM_TIMER()
	ON_WM_HSCROLL()
	ON_WM_CTLCOLOR()
	ON_BN_CLICKED(IDC_ADD, OnAdd)
	ON_BN_CLICKED(IDC_DEL, OnDel)
	ON_BN_CLICKED(IDC_UP, OnUp)
	ON_BN_CLICKED(IDC_DOWN, OnDown)
	ON_BN_CLICKED(IDC_DUP, OnDup)
	ON_EN_CHANGE(IDC_NAME, OnNameChange)
	ON_CONTROL(STN_CLICKED, IDC_SWATCH, OnSwatch)
	ON_CONTROL(STN_CLICKED, IDC_SELSWATCH, OnSelSwatch)
	ON_BN_CLICKED(IDC_USESEL, OnUseSel)
	ON_BN_CLICKED(IDC_PICKMODE, OnPickMode)
	ON_BN_CLICKED(IDC_BTN_TEX, OnTexView)
	ON_BN_CLICKED(IDC_BTN_SAVE, OnSave)
	ON_BN_CLICKED(IDC_BTN_LOAD, OnLoad)
	ON_BN_CLICKED(IDC_BTN_EXPORT, OnExport)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_LIST, OnListChanged)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_SURFLIST, OnSurfListChanged)
END_MESSAGE_MAP()

static void SetFonts(CWnd *pParent)
{
	for (CWnd *c = pParent->GetWindow(GW_CHILD); c; c = c->GetWindow(GW_HWNDNEXT))
		::SendMessage(c->m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
}

BOOL CRecolorPanel::CreatePanel(CWnd *pOwner)
{
	CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
	const int W = 408, H = 790;
	CRect r(40, 60, 40 + W + 16, 60 + H);
	if (!CreateEx(WS_EX_TOOLWINDOW, cls, "Recolor layers", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, r, pOwner, 0))
		return FALSE;

	const DWORD vis = WS_CHILD | WS_VISIBLE;
	int y = 8;

	// ---- layer list
	m_list.Create(vis | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOCOLUMNHEADER, CRect(8, y, W, y + 130), this, IDC_LIST);
	m_list.SetExtendedStyle(LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
	m_list.InsertColumn(0, "Layer", LVCFMT_LEFT, 250);
	m_list.InsertColumn(1, "Type", LVCFMT_LEFT, 130);
	y += 136;

	m_addType.Create(vis | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(8, y, 150, y + 200), this, IDC_ADDTYPE);
	for (int t = 0; t < RC_NUMTYPES; t++) m_addType.AddString(RecolorType_Name(t));
	m_addType.SetCurSel(0);
	m_add.Create("Add", vis | BS_PUSHBUTTON, CRect(156, y, 200, y + 22), this, IDC_ADD);
	m_del.Create("Delete", vis | BS_PUSHBUTTON, CRect(204, y, 256, y + 22), this, IDC_DEL);
	m_up.Create("Up", vis | BS_PUSHBUTTON, CRect(260, y, 298, y + 22), this, IDC_UP);
	m_down.Create("Down", vis | BS_PUSHBUTTON, CRect(302, y, 346, y + 22), this, IDC_DOWN);
	m_dup.Create("Copy", vis | BS_PUSHBUTTON, CRect(350, y, W, y + 22), this, IDC_DUP);
	y += 30;

	// ---- name + opacity
	m_nameLbl.Create("Name", vis | SS_LEFT, CRect(8, y + 3, 60, y + 19), this, IDC_NAMELBL);
	m_name.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(64, y, W, y + 20), this, IDC_NAME);
	y += 26;
	m_opLbl.Create("Opacity", vis | SS_LEFT, CRect(8, y + 2, 64, y + 18), this, IDC_OPLBL);
	m_opacity.Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(64, y, W - 40, y + 22), this, IDC_OPACITY);
	m_opacityV.Create("100", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_OPACITYV);
	y += 28;

	// ---- type specific parameters
	for (int i = 0; i < 3; i++)
	{
		m_l[i].Create("", vis | SS_LEFT, CRect(8, y + 3, 84, y + 19), this, IDC_L0 + i);
		m_p[i].Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(84, y, W - 40, y + 22), this, IDC_P0 + i);
		m_v[i].Create("0", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_V0 + i);
		y += 26;
	}
	m_swatchLbl.Create("Color", vis | SS_LEFT, CRect(8, y + 4, 150, y + 20), this, IDC_SWATCHLBL);
	m_swatch.Create("", vis | SS_NOTIFY | SS_SUNKEN, CRect(156, y, 220, y + 22), this, IDC_SWATCH);
	y += 32;

	// ---- selection: color range
	m_useSel.Create("Only pixels near this color", vis | BS_AUTOCHECKBOX, CRect(8, y, 210, y + 20), this, IDC_USESEL);
	m_selSwatch.Create("", vis | SS_NOTIFY | SS_SUNKEN, CRect(216, y, 280, y + 22), this, IDC_SELSWATCH);
	m_selLbl.Create("(click to change)", vis | SS_LEFT, CRect(286, y + 4, W, y + 20), this, IDC_SELLBL);
	y += 28;
	m_tolLbl.Create("Tolerance", vis | SS_LEFT, CRect(8, y + 3, 84, y + 19), this, IDC_TOLLBL);
	m_tol.Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(84, y, W - 40, y + 22), this, IDC_TOL);
	m_tolV.Create("35", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_TOLV);
	y += 26;
	m_featherLbl.Create("Feather", vis | SS_LEFT, CRect(8, y + 3, 84, y + 19), this, IDC_FEATHERLBL);
	m_feather.Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(84, y, W - 40, y + 22), this, IDC_FEATHER);
	m_featherV.Create("40", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_FEATHERV);
	y += 30;

	// ---- selection: brightness range (any color), e.g. only the near-black pixels
	m_rangeLbl.Create("Only pixels this bright (0 = black, 100 = white; full range = all):", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_RANGELBL);
	y += 18;
	m_rLoLbl.Create("From", vis | SS_LEFT, CRect(8, y + 3, 84, y + 19), this, IDC_RLOLBL);
	m_rLo.Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(84, y, W - 40, y + 22), this, IDC_RLO);
	m_rLoV.Create("0", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_RLOV);
	y += 26;
	m_rHiLbl.Create("To", vis | SS_LEFT, CRect(8, y + 3, 84, y + 19), this, IDC_RHILBL);
	m_rHi.Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(84, y, W - 40, y + 22), this, IDC_RHI);
	m_rHiV.Create("100", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_RHIV);
	y += 26;
	m_smoothLbl.Create("Smooth", vis | SS_LEFT, CRect(8, y + 3, 84, y + 19), this, IDC_SMOOTHLBL);
	m_smooth.Create(vis | TBS_HORZ | TBS_NOTICKS, CRect(84, y, W - 40, y + 22), this, IDC_SMOOTH);
	m_smoothV.Create("0", vis | SS_RIGHT, CRect(W - 36, y + 3, W, y + 19), this, IDC_SMOOTHV);
	y += 30;

	// ---- selection: surfaces
	m_surfLbl.Create("Surfaces (tick some to limit the layer to them; none = whole model)", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_SURFLBL);
	y += 18;
	m_surfList.Create(vis | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_NOCOLUMNHEADER, CRect(8, y, W, y + 120), this, IDC_SURFLIST);
	m_surfList.SetExtendedStyle(LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
	m_surfList.InsertColumn(0, "Surface", LVCFMT_LEFT, 380);
	y += 128;

	// ---- pick tool
	m_pickMode.Create("Pick mode: click the model to select", vis | BS_AUTOCHECKBOX, CRect(8, y, W, y + 20), this, IDC_PICKMODE);
	y += 22;
	m_pickSurf.Create("Surface", vis | BS_AUTORADIOBUTTON | WS_GROUP, CRect(24, y, 110, y + 20), this, IDC_PICK_SURF);
	m_pickColor.Create("Color", vis | BS_AUTORADIOBUTTON, CRect(116, y, 190, y + 20), this, IDC_PICK_COLOR);
	m_pickBoth.Create("Both", vis | BS_AUTORADIOBUTTON, CRect(196, y, 270, y + 20), this, IDC_PICK_BOTH);
	m_pickSurf.SetCheck(BST_CHECKED);
	y += 24;
	m_status.Create("Turn on pick mode, then click the model.", vis | SS_LEFT | SS_NOPREFIX, CRect(8, y, W, y + 32), this, IDC_STATUS);
	y += 38;

	// ---- bottom buttons
	m_btnTex.Create("Texture view", vis | BS_PUSHBUTTON, CRect(8, y, 108, y + 26), this, IDC_BTN_TEX);
	m_btnSave.Create("Save layers", vis | BS_PUSHBUTTON, CRect(112, y, 204, y + 26), this, IDC_BTN_SAVE);
	m_btnLoad.Create("Load layers", vis | BS_PUSHBUTTON, CRect(208, y, 300, y + 26), this, IDC_BTN_LOAD);
	m_btnExport.Create("Export...", vis | BS_PUSHBUTTON, CRect(304, y, W, y + 26), this, IDC_BTN_EXPORT);

	SetFonts(this);
	m_opacity.SetRange(0, 100);
	m_tol.SetRange(0, 100);
	m_feather.SetRange(0, 100);
	m_rLo.SetRange(0, 100);
	m_rHi.SetRange(0, 100);
	m_smooth.SetRange(0, 8);

	{
		CAutoLayout::Growers_t g;
		g.push_back(std::make_pair((UINT)IDC_SURFLIST, 1.0f));
		g.push_back(std::make_pair((UINT)IDC_LIST, 0.5f));
		m_lay.Finish(this, "Win_Layers", g);
	}

	SetTimer(TIMER_WATCH, 500, NULL);
	RefreshList();
	return TRUE;
}

void CRecolorPanel::RefreshList(void)
{
	m_bUpdating = true;
	m_list.DeleteAllItems();
	for (int i = 0; i < RecolorLayers_Count(); i++)
	{
		RecolorLayer_t *L = RecolorLayers_Get(i);
		m_list.InsertItem(i, L->name.c_str());
		m_list.SetItemText(i, 1, RecolorType_Name(L->type));
		m_list.SetCheck(i, L->visible);
	}
	if (m_iSel >= RecolorLayers_Count()) m_iSel = RecolorLayers_Count() - 1;
	if (m_iSel < 0 && RecolorLayers_Count() > 0) m_iSel = 0;
	if (m_iSel >= 0) m_list.SetItemState(m_iSel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
	m_bUpdating = false;
	LoadControls();
}

void CRecolorPanel::ShowForType(int iType)
{
	static const char *sl[RC_NUMTYPES][3] = {
		{ "Hue", "Saturation", "Brightness" },
		{ "Strength", "", "" },
		{ "", "", "" },
		{ "Brightness", "Contrast", "" }
	};
	static const char *colLbl[RC_NUMTYPES] = { "", "Tint color", "Replace with color", "" };

	for (int i = 0; i < 3; i++)
	{
		bool b = sl[iType][i][0] != 0;
		m_l[i].SetWindowText(sl[iType][i]);
		m_l[i].ShowWindow(b ? SW_SHOW : SW_HIDE);
		m_p[i].ShowWindow(b ? SW_SHOW : SW_HIDE);
		m_v[i].ShowWindow(b ? SW_SHOW : SW_HIDE);
	}
	bool bCol = colLbl[iType][0] != 0;
	m_swatchLbl.SetWindowText(colLbl[iType]);
	m_swatchLbl.ShowWindow(bCol ? SW_SHOW : SW_HIDE);
	m_swatch.ShowWindow(bCol ? SW_SHOW : SW_HIDE);

	m_useSel.SetWindowText(iType == RC_REPLACE ? "Color to replace (picked or clicked)" : "Only pixels near this color");
	m_useSel.EnableWindow(iType != RC_REPLACE);
}

void CRecolorPanel::LoadControls(void)
{
	m_bUpdating = true;
	RecolorLayer_t *L = Cur();
	BOOL bOn = L != NULL;
	CWnd *ctl[] = { &m_name, &m_opacity, &m_p[0], &m_p[1], &m_p[2], &m_swatch, &m_useSel, &m_selSwatch, &m_tol, &m_feather, &m_rLo, &m_rHi, &m_smooth, &m_surfList, &m_del, &m_up, &m_down, &m_dup };
	for (size_t i = 0; i < sizeof(ctl) / sizeof(ctl[0]); i++) ctl[i]->EnableWindow(bOn);

	if (!L)
	{
		m_name.SetWindowText("");
		ShowForType(RC_HSV);
		for (int i = 0; i < 3; i++) { m_l[i].ShowWindow(SW_HIDE); m_p[i].ShowWindow(SW_HIDE); m_v[i].ShowWindow(SW_HIDE); }
		m_swatch.ShowWindow(SW_HIDE); m_swatchLbl.ShowWindow(SW_HIDE);
		m_surfList.DeleteAllItems();
		m_listedSurfs.clear();
		{
			const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
			for (size_t i = 0; i < surfs.size(); i++) m_listedSurfs.push_back(surfs[i].name);
		}
		m_bUpdating = false;
		return;
	}

	m_name.SetWindowText(L->name.c_str());
	SetSlider(m_opacity, m_opacityV, 0, 100, L->opacity);
	ShowForType(L->type);
	switch (L->type)
	{
		case RC_HSV:		SetSlider(m_p[0], m_v[0], -180, 180, L->hue); SetSlider(m_p[1], m_v[1], -100, 100, L->sat); SetSlider(m_p[2], m_v[2], -100, 100, L->val); break;
		case RC_COLORIZE:	SetSlider(m_p[0], m_v[0], 0, 100, L->amount); break;
		case RC_BRIGHTCON:	SetSlider(m_p[0], m_v[0], -100, 100, L->bright); SetSlider(m_p[1], m_v[1], -100, 100, L->contrast); break;
	}
	SetColorBrush(m_brSwatch, L->color);
	SetColorBrush(m_brSel, L->selColor);
	m_swatch.Invalidate(); m_selSwatch.Invalidate();
	m_useSel.SetCheck((L->useColorSel || L->type == RC_REPLACE) ? BST_CHECKED : BST_UNCHECKED);
	SetSlider(m_tol, m_tolV, 0, 100, L->tolerance);
	SetSlider(m_feather, m_featherV, 0, 100, L->feather);
	SetSlider(m_rLo, m_rLoV, 0, 100, L->rangeLo);
	SetSlider(m_rHi, m_rHiV, 0, 100, L->rangeHi);
	SetSlider(m_smooth, m_smoothV, 0, 8, L->smooth);

	// surface checklist
	m_surfList.DeleteAllItems();
	m_listedSurfs.clear();
	const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
	int n = 0;
	for (size_t i = 0; i < surfs.size(); i++)
	{
		std::string label = surfs[i].name;
		if (!surfs[i].textures.empty()) label += "   [" + surfs[i].textures[0] + "]";
		else if (surfs[i].shader == "*off") label += "   [off]";
		m_surfList.InsertItem(n, label.c_str());
		m_surfList.SetItemData(n, (DWORD_PTR)i);
		m_surfList.SetCheck(n, L->surfaces.count(surfs[i].name) ? TRUE : FALSE);
		m_listedSurfs.push_back(surfs[i].name);
		n++;
	}
	m_bUpdating = false;
}

void CRecolorPanel::OnListChanged(NMHDR *pNMHDR, LRESULT *pResult)
{
	*pResult = 0;
	if (m_bUpdating) return;
	NMLISTVIEW *p = (NMLISTVIEW *)pNMHDR;
	if (!(p->uChanged & LVIF_STATE)) return;

	if ((p->uNewState & LVIS_SELECTED) && !(p->uOldState & LVIS_SELECTED))
	{
		m_iSel = p->iItem;
		LoadControls();
		if (g_pTexView) g_pTexView->Rebuild();
	}
	if ((p->uNewState ^ p->uOldState) & LVIS_STATEIMAGEMASK)
	{
		RecolorLayer_t *L = RecolorLayers_Get(p->iItem);
		if (L)
		{
			L->visible = ((p->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2;
			Recolor_Changed();		// the real-time check/uncheck
		}
	}
}

void CRecolorPanel::OnSurfListChanged(NMHDR *pNMHDR, LRESULT *pResult)
{
	*pResult = 0;
	if (m_bUpdating) return;
	NMLISTVIEW *p = (NMLISTVIEW *)pNMHDR;
	if (!(p->uChanged & LVIF_STATE)) return;
	if (!((p->uNewState ^ p->uOldState) & LVIS_STATEIMAGEMASK)) return;

	RecolorLayer_t *L = Cur();
	const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
	size_t idx = (size_t)m_surfList.GetItemData(p->iItem);
	if (!L || idx >= surfs.size()) return;

	bool bChecked = ((p->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2;
	if (bChecked) L->surfaces.insert(surfs[idx].name); else L->surfaces.erase(surfs[idx].name);
	Edited(true);
}

void CRecolorPanel::OnHScroll(UINT, UINT, CScrollBar *pSB)
{
	if (m_bUpdating || !pSB) return;
	RecolorLayer_t *L = Cur();
	if (!L) return;

	int id = pSB->GetDlgCtrlID();
	CSliderCtrl *s = (CSliderCtrl *)pSB;
	int pos = s->GetPos();
	CString t; t.Format("%d", pos);

	if (id == IDC_OPACITY)		{ L->opacity = pos; m_opacityV.SetWindowText(t); }
	else if (id == IDC_TOL)		{ L->tolerance = pos; m_tolV.SetWindowText(t); }
	else if (id == IDC_FEATHER)	{ L->feather = pos; m_featherV.SetWindowText(t); }
	else if (id == IDC_SMOOTH)	{ L->smooth = pos; m_smoothV.SetWindowText(t); }
	else if (id == IDC_RLO)		{ L->rangeLo = pos; if (L->rangeHi < pos) { L->rangeHi = pos; SetSlider(m_rHi, m_rHiV, 0, 100, pos); } m_rLoV.SetWindowText(t); }
	else if (id == IDC_RHI)		{ L->rangeHi = pos; if (L->rangeLo > pos) { L->rangeLo = pos; SetSlider(m_rLo, m_rLoV, 0, 100, pos); } m_rHiV.SetWindowText(t); }
	else if (id >= IDC_P0 && id <= IDC_P0 + 2)
	{
		int i = id - IDC_P0;
		m_v[i].SetWindowText(t);
		switch (L->type)
		{
			case RC_HSV:		if (i == 0) L->hue = pos; else if (i == 1) L->sat = pos; else L->val = pos; break;
			case RC_COLORIZE:	L->amount = pos; break;
			case RC_BRIGHTCON:	if (i == 0) L->bright = pos; else L->contrast = pos; break;
		}
	}
	else return;

	// a drag sends many messages; recolor once for the newest value instead of once per message
	SetTimer(TIMER_APPLY, 30, NULL);
}

HBRUSH CRecolorPanel::OnCtlColor(CDC *pDC, CWnd *pWnd, UINT nCtlColor)
{
	int id = pWnd->GetDlgCtrlID();
	if (id == IDC_SWATCH && m_brSwatch.GetSafeHandle()) return (HBRUSH)m_brSwatch.GetSafeHandle();
	if (id == IDC_SELSWATCH && m_brSel.GetSafeHandle()) return (HBRUSH)m_brSel.GetSafeHandle();
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CRecolorPanel::OnAdd()
{
	int t = m_addType.GetCurSel();
	if (t < 0) t = 0;
	m_iSel = RecolorLayers_Add(t);
	RefreshList();
	Edited();
}

void CRecolorPanel::OnDel()
{
	if (!Cur()) return;
	RecolorLayers_Delete(m_iSel);
	RefreshList();
	Edited();
}

void CRecolorPanel::OnUp()   { if (Cur()) { m_iSel = RecolorLayers_Move(m_iSel, -1); RefreshList(); Edited(); } }
void CRecolorPanel::OnDown() { if (Cur()) { m_iSel = RecolorLayers_Move(m_iSel, +1); RefreshList(); Edited(); } }
void CRecolorPanel::OnDup()  { if (Cur()) { m_iSel = RecolorLayers_Duplicate(m_iSel); RefreshList(); Edited(true); } }

void CRecolorPanel::OnNameChange()
{
	if (m_bUpdating) return;
	RecolorLayer_t *L = Cur();
	if (!L) return;
	CString s; m_name.GetWindowText(s);
	L->name = (LPCSTR)s;
	m_bUpdating = true;
	m_list.SetItemText(m_iSel, 0, s);
	m_bUpdating = false;
}

void CRecolorPanel::OnSwatch()
{
	RecolorLayer_t *L = Cur();
	if (!L) return;
	CColorDialog dlg((COLORREF)L->color, CC_FULLOPEN | CC_ANYCOLOR, this);
	if (dlg.DoModal() != IDOK) return;
	L->color = (unsigned)dlg.GetColor();
	SetColorBrush(m_brSwatch, L->color);
	m_swatch.Invalidate();
	Edited();
}

void CRecolorPanel::OnSelSwatch()
{
	RecolorLayer_t *L = Cur();
	if (!L) return;
	CColorDialog dlg((COLORREF)L->selColor, CC_FULLOPEN | CC_ANYCOLOR, this);
	if (dlg.DoModal() != IDOK) return;
	L->selColor = (unsigned)dlg.GetColor();
	SetColorBrush(m_brSel, L->selColor);
	m_selSwatch.Invalidate();
	Edited();
}

void CRecolorPanel::OnUseSel()
{
	RecolorLayer_t *L = Cur();
	if (!L || m_bUpdating) return;
	L->useColorSel = m_useSel.GetCheck() == BST_CHECKED;
	Edited();
}

void CRecolorPanel::OnPickMode()
{
	g_bRecolorPickMode = m_pickMode.GetCheck() == BST_CHECKED;
}

void CRecolorPanel::OnPick(const RecolorPick_t &p)
{
	if (!p.hit)
	{
		m_status.SetWindowText("Nothing under the cursor.");
		return;
	}

	CString s;
	s.Format("Surface: %s   Texture: %s   Color: #%02X%02X%02X", p.surfName.c_str(), p.texture.empty() ? "(none)" : p.texture.c_str(),
			 GetRValue(p.color), GetGValue(p.color), GetBValue(p.color));
	m_status.SetWindowText(s);

	RecolorLayer_t *L = Cur();
	if (L)
	{
		bool bSurf = m_pickSurf.GetCheck() == BST_CHECKED || m_pickBoth.GetCheck() == BST_CHECKED;
		bool bColor = m_pickColor.GetCheck() == BST_CHECKED || m_pickBoth.GetCheck() == BST_CHECKED;
		if (bSurf && !p.surfName.empty()) { L->surfaces.insert(p.surfName); L->maskGen++; }
		if (bColor) { L->selColor = p.color; if (L->type != RC_REPLACE) L->useColorSel = true; }
		LoadControls();
		Recolor_Changed();
	}
	else
	{
		m_status.SetWindowText(s + "\r\n(Add or select a layer to apply the pick to.)");
	}

	if (g_pTexView)
	{
		g_pTexView->m_hasMark = true;
		g_pTexView->m_markU = p.u; g_pTexView->m_markV = p.v;
		g_pTexView->m_markSurf = p.surfName;
		if (!p.texture.empty()) g_pTexView->SelectTexture(p.texture);
		g_pTexView->Rebuild();
	}
}


// ============================================================================================ flat view drawing

void CTexView::Rebuild(void)
{
	FillTextures();
	m_bgra.clear(); m_w = m_h = 0;
	if (m_cur.empty()) { Invalidate(FALSE); return; }

	std::vector<unsigned char> rgba;
	int w = 0, h = 0;
	if (Recolor_GetTexturePixels(m_cur, m_chkLayers.GetCheck() == BST_CHECKED, rgba, w, h))
	{
		// optionally dim everything outside the selected layer's surfaces so you can see what it covers
		RecolorLayer_t *L = g_pPanel ? g_pPanel->Cur() : NULL;
		if (m_chkDim.GetCheck() == BST_CHECKED && L && !L->surfaces.empty())
		{
			std::vector<unsigned char> mask;
			if (Recolor_BuildLayerMask(*L, m_cur, w, h, mask))
				for (int i = 0; i < w * h; i++)
					if (!mask[i]) { rgba[i*4] /= 4; rgba[i*4+1] /= 4; rgba[i*4+2] /= 4; }
		}
		for (int i = 0; i < w * h; i++) std::swap(rgba[i*4], rgba[i*4+2]);		// RGBA -> BGRA
		m_bgra.swap(rgba);
		m_w = w; m_h = h;
	}

	CString info;
	if (m_w) info.Format("%s   %d x %d", m_cur.c_str(), m_w, m_h); else info = "(texture not loaded)";
	m_info.SetWindowText(info);
	Invalidate(FALSE);
}

void CTexView::DrawContent(CDC &dc, CRect rc)
{
	CRect top(0, 0, rc.Width(), 62);
	dc.FillSolidRect(top, GetSysColor(COLOR_BTNFACE));

	CRect area(rc.left, 62, rc.right, rc.bottom);
	dc.FillSolidRect(area, RGB(30, 30, 30));
	if (!m_w || m_bgra.empty() || area.Width() < 8 || area.Height() < 8) return;

	// fit, keeping the aspect ratio
	double sx = (area.Width() - 8) / (double)m_w, sy = (area.Height() - 8) / (double)m_h;
	double sc = min(sx, sy);
	int dw = (int)(m_w * sc), dh = (int)(m_h * sc);
	int ox = area.left + (area.Width() - dw) / 2, oy = area.top + (area.Height() - dh) / 2;

	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = m_w;
	bi.bmiHeader.biHeight = -m_h;			// top-down
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	::SetStretchBltMode(dc.m_hDC, COLORONCOLOR);
	::StretchDIBits(dc.m_hDC, ox, oy, dw, dh, 0, 0, m_w, m_h, &m_bgra[0], &bi, DIB_RGB_COLORS, SRCCOPY);

	// UV outlines of the selected layer's surfaces
	if (m_chkOutline.GetCheck() == BST_CHECKED)
	{
		std::set<std::string> names = g_pPanel ? g_pPanel->OverlaySurfaces() : std::set<std::string>();
		if (!m_markSurf.empty() && m_hasMark) names.insert(m_markSurf);

		const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
		CPen pen(PS_SOLID, 1, RGB(255, 230, 40));
		CPen *pOld = dc.SelectObject(&pen);
		int sv = dc.SaveDC();
		dc.IntersectClipRect(ox, oy, ox + dw, oy + dh);
		for (size_t i = 0; i < surfs.size(); i++)
		{
			if (!names.count(surfs[i].name)) continue;
			bool bUses = std::find(surfs[i].textures.begin(), surfs[i].textures.end(), m_cur) != surfs[i].textures.end();
			if (!bUses) continue;
			std::vector<float> uv;
			if (!Recolor_GetSurfaceUVs(surfs[i].name, uv)) continue;
			for (size_t t = 0; t + 5 < uv.size(); t += 6)
			{
				float ou = floorf(min(uv[t], min(uv[t+2], uv[t+4]))), ov = floorf(min(uv[t+1], min(uv[t+3], uv[t+5])));
				POINT p[3];
				for (int k = 0; k < 3; k++)
				{
					p[k].x = ox + (int)((uv[t + k*2] - ou) * dw);
					p[k].y = oy + (int)((uv[t + k*2 + 1] - ov) * dh);
				}
				dc.MoveTo(p[0]); dc.LineTo(p[1]); dc.LineTo(p[2]); dc.LineTo(p[0]);
			}
		}
		dc.RestoreDC(sv);
		dc.SelectObject(pOld);
	}

	// where the last click on the model landed
	if (m_hasMark)
	{
		int mx = ox + (int)((m_markU - floorf(m_markU)) * dw), my = oy + (int)((m_markV - floorf(m_markV)) * dh);
		CPen pen(PS_SOLID, 2, RGB(255, 0, 255));
		CPen *pOld = dc.SelectObject(&pen);
		dc.MoveTo(mx - 8, my); dc.LineTo(mx + 9, my);
		dc.MoveTo(mx, my - 8); dc.LineTo(mx, my + 9);
		dc.SelectObject(pOld);
	}
}


// ============================================================================================ menu + commands

static void EnsurePanel(void)
{
	if (g_pPanel) return;
	g_pPanel = new CRecolorPanel;
	if (!g_pPanel->CreatePanel(AfxGetMainWnd())) { delete g_pPanel; g_pPanel = NULL; return; }
	g_pfnRecolorPickResult = [](const RecolorPick_t &p) { if (g_pPanel) g_pPanel->OnPick(p); };
	g_pfnRecolorUIRefresh = []() { if (g_pTexView && g_pTexView->IsWindowVisible()) g_pTexView->Rebuild(); if (g_pPanel && g_pPanel->IsWindowVisible()) { /* surface list may have changed with the skin */ } };
}

static void EnsureTexView(void)
{
	if (g_pTexView) return;
	g_pTexView = new CTexView;
	if (!g_pTexView->CreateView(AfxGetMainWnd())) { delete g_pTexView; g_pTexView = NULL; }
}

static void ShowPanel(void)
{
	EnsurePanel();
	if (!g_pPanel) return;
	g_pPanel->ShowWindow(SW_SHOW);
	g_pPanel->RefreshList();
	Studio_Adopt(g_pPanel, "Layers");
}

static void ShowTexView(void)
{
	EnsurePanel();
	EnsureTexView();
	if (!g_pTexView) return;
	g_pTexView->ShowWindow(SW_SHOW);
	g_pTexView->Rebuild();
	Studio_Adopt(g_pTexView, "Texture view");
}

bool PromptText(CWnd *pParent, const char *psTitle, const char *psPrompt, CString &strText);

static CString PickFile(bool bSave, const char *psFilter, const char *psDefExt, const char *psDefName, const char *psInitialDir = NULL)
{
	CFileDialog dlg(!bSave, psDefExt, psDefName, OFN_HIDEREADONLY | (bSave ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST), psFilter, AfxGetMainWnd());
	if (psInitialDir && psInitialDir[0]) dlg.m_ofn.lpstrInitialDir = psInitialDir;
	if (dlg.DoModal() != IDOK) return CString();
	return dlg.GetPathName();
}

// File dialog + save of the layers; true only when they were written
bool RecolorUI_SaveLayersNow(void)
{
	CString p = PickFile(true, "Recolor layers (*.mvrecolor)|*.mvrecolor||", "mvrecolor", "layers.mvrecolor");
	if (p.IsEmpty()) return false;
	if (!Recolor_SaveLayers(p)) { AfxMessageBox("Could not write that file."); return false; }
	Recolor_MarkClean();
	return true;
}

// Puts back layers kept by the auto-save; they stay marked unsaved
bool RecolorUI_RestoreLayers(const char *psPath)
{
	if (!Recolor_LoadLayers(psPath)) return false;
	ShowPanel();
	if (g_pPanel) { g_pPanel->m_iSel = 0; g_pPanel->RefreshList(); }
	Recolor_Changed();
	return true;
}

bool RecolorUI_HandleCommand(UINT nID)
{
	switch (nID)
	{
		case ID_RC_PANEL:	ShowPanel(); return true;
		case ID_RC_TEXVIEW:	ShowTexView(); return true;
		case ID_RC_PICKMODE:
			ShowPanel();
			if (g_pPanel)
			{
				g_bRecolorPickMode = !g_bRecolorPickMode;
				g_pPanel->m_pickMode.SetCheck(g_bRecolorPickMode ? BST_CHECKED : BST_UNCHECKED);
			}
			return true;
		case ID_RC_SAVE:
		{
			RecolorUI_SaveLayersNow();
			return true;
		}
		case ID_RC_LOAD:
		{
			CString p = PickFile(false, "Recolor layers (*.mvrecolor)|*.mvrecolor||", "mvrecolor", "");
			if (!p.IsEmpty())
			{
				if (!Recolor_LoadLayers(p)) AfxMessageBox("That is not a recolor layers file.");
				else { Recolor_MarkClean(); ShowPanel(); if (g_pPanel) { g_pPanel->m_iSel = 0; g_pPanel->RefreshList(); } Recolor_Changed(); }
			}
			return true;
		}
		case ID_RC_EXPORT:		{ extern void ExportDlg_Show(CWnd *); ExportDlg_Show(AfxGetMainWnd()); return true; }
		case ID_SK_EDITOR:		SkinEditor_Show(); return true;
		case ID_SH_EDITOR:		ShaderEditor_Show(); return true;
		case ID_SH_CHECK:		ShaderTools_CheckPk3(AfxGetMainWnd()); return true;
		case ID_SH_COPY:		ShaderTools_CopyShaders(AfxGetMainWnd()); return true;
		case ID_SH_FIXES:		{ extern void ShaderFix_Show(CWnd *); ShaderFix_Show(AfxGetMainWnd()); return true; }
		case ID_PK3_MERGE:		{ extern void Pk3Merge_Show(CWnd *); Pk3Merge_Show(AfxGetMainWnd()); return true; }
		case ID_STUDIO_DOCK:	Studio_SetDocking(!Studio_Docking()); return true;
		case ID_STUDIO_BAR:
		{
			CFrameWnd *pF = (CFrameWnd *)AfxGetMainWnd();
			if (Studio_Bar() && pF) { bool bShow = !(Studio_Bar()->GetStyle() & WS_VISIBLE); pF->ShowControlBar(Studio_Bar(), bShow, FALSE); Ini_SetInt("Studio", "bar", bShow ? 1 : 0); }
			return true;
		}
		case ID_FRANKENLAB:		{ extern void Frankenlab_Show(CWnd *); Frankenlab_Show(AfxGetMainWnd()); return true; }
		case ID_WINGCLIP:		{ extern void WingClip_Show(CWnd *); WingClip_Show(AfxGetMainWnd()); return true; }
		case ID_ANIMEDIT:		{ extern void AnimEdit_Show(CWnd *); AnimEdit_Show(AfxGetMainWnd()); return true; }
		case ID_PK3_OPEN:		Pk3Browser_Open(AfxGetMainWnd()); return true;
		case ID_SETTINGS:		Settings_Open(AfxGetMainWnd()); return true;
	}
	return false;
}

void RecolorUI_UpdateCommandUI(CCmdUI *pCmdUI)
{
	if (pCmdUI->m_nID == ID_RC_PICKMODE) pCmdUI->SetCheck(g_bRecolorPickMode ? 1 : 0);
	if (pCmdUI->m_nID == ID_STUDIO_DOCK) pCmdUI->SetCheck(Studio_Docking() ? 1 : 0);
	if (pCmdUI->m_nID == ID_STUDIO_BAR) pCmdUI->SetCheck(Studio_Bar() && (Studio_Bar()->GetStyle() & WS_VISIBLE) ? 1 : 0);
}

void RecolorUI_InstallMenu(CWnd *pMainFrame)
{
	CMenu *pMenu = pMainFrame->GetMenu();
	if (!pMenu) return;

	// File menu: Open from pk3 (right after Open)
	CMenu *pFile = pMenu->GetSubMenu(0);
	if (pFile)
	{
		int iPos = 0;
		for (int i = 0; i < (int)pFile->GetMenuItemCount(); i++)
			if (pFile->GetMenuItemID(i) == ID_FILE_OPEN) { iPos = i + 1; break; }
		pFile->InsertMenu(iPos, MF_BYPOSITION | MF_STRING, ID_PK3_OPEN, "Open from &pk3...");
		pFile->InsertMenu(iPos + 1, MF_BYPOSITION | MF_STRING, ID_SETTINGS, "&Settings...");
		pFile->InsertMenu(iPos + 2, MF_BYPOSITION | MF_SEPARATOR);
	}

	// one Studio menu for everything Mini-Studio adds, in the order the work goes
	CMenu st;
	st.CreatePopupMenu();
	st.AppendMenu(MF_STRING, ID_RC_PANEL, "Recolor &layers...");
	st.AppendMenu(MF_STRING, ID_RC_TEXVIEW, "&Texture view...");
	st.AppendMenu(MF_STRING, ID_RC_PICKMODE, "&Pick mode (click the model)");
	st.AppendMenu(MF_STRING, ID_RC_SAVE, "&Save layers...");
	st.AppendMenu(MF_STRING, ID_RC_LOAD, "Loa&d layers...");
	st.AppendMenu(MF_STRING, ID_RC_EXPORT, "&Export recolor...");
	st.AppendMenu(MF_SEPARATOR);
	st.AppendMenu(MF_STRING, ID_SK_EDITOR, "S&kin editor / optimizer...");
	st.AppendMenu(MF_STRING, ID_FRANKENLAB, "&Frankenlab (mix skins)...");
	st.AppendMenu(MF_STRING, ID_WINGCLIP, "&Wing Clipper (put wings on the model)...");
	st.AppendMenu(MF_STRING, ID_ANIMEDIT, "&Animation editor...");
	st.AppendMenu(MF_SEPARATOR);
	st.AppendMenu(MF_STRING, ID_SH_EDITOR, "S&hader maker / editor...");
	st.AppendMenu(MF_STRING, ID_SH_CHECK, "&Check and tidy the shaders of a pk3...");
	st.AppendMenu(MF_STRING, ID_SH_COPY, "C&opy shaders from another pk3...");
	st.AppendMenu(MF_STRING, ID_SH_FIXES, "Shader fi&xes (learn a fix, apply it to every model on the mesh)...");
	st.AppendMenu(MF_SEPARATOR);
	st.AppendMenu(MF_STRING, ID_PK3_MERGE, "&Merge pk3s (no overwrites)...");
	st.AppendMenu(MF_SEPARATOR);
	st.AppendMenu(MF_STRING, ID_STUDIO_DOCK, "Open the tools in the Studio &pane (tabs)");
	CMenu bar; bar.CreatePopupMenu(); Studio_BarFillMenu(&bar);
	st.AppendMenu(MF_POPUP | MF_STRING, (UINT_PTR)bar.Detach(), "Studio tool&bar");

	int iHelp = (int)pMenu->GetMenuItemCount() - 1;		// before Help
	pMenu->InsertMenu(iHelp, MF_BYPOSITION | MF_POPUP | MF_STRING, (UINT_PTR)st.Detach(), "&Studio");
	pMainFrame->DrawMenuBar();
}

void RecolorUI_Shutdown(void)
{
	g_pfnRecolorPickResult = NULL;
	g_pfnRecolorUIRefresh = NULL;
	SkinEditor_Shutdown();
	ShaderEditor_Shutdown();
	if (g_pTexView) { g_pTexView->DestroyWindow(); delete g_pTexView; g_pTexView = NULL; }
	if (g_pPanel) { g_pPanel->DestroyWindow(); delete g_pPanel; g_pPanel = NULL; }
}


// ============================================================================================ tiny input box

namespace {

class CPromptDlg : public CDialog
{
public:
	CString m_title, m_prompt, m_text;
	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		SetWindowText(m_title);
		SetDlgItemText(1001, m_prompt);
		SetDlgItemText(1002, m_text);
		GetDlgItem(1002)->SetFocus();
		((CEdit *)GetDlgItem(1002))->SetSel(0, -1);
		return FALSE;
	}
	virtual void OnOK() { GetDlgItemText(1002, m_text); CDialog::OnOK(); }
};

void PutWord(std::vector<WORD> &v, WORD w) { v.push_back(w); }
void PutStr(std::vector<WORD> &v, const wchar_t *s) { do { v.push_back(*s); } while (*s++); }
void Align4(std::vector<WORD> &v) { while ((v.size() * 2) % 4) v.push_back(0); }
void PutItem(std::vector<WORD> &v, DWORD style, short x, short y, short cx, short cy, WORD id, WORD cls, const wchar_t *text)
{
	Align4(v);
	PutWord(v, LOWORD(style)); PutWord(v, HIWORD(style));
	PutWord(v, 0); PutWord(v, 0);					// ex style
	PutWord(v, x); PutWord(v, y); PutWord(v, cx); PutWord(v, cy);
	PutWord(v, id);
	PutWord(v, 0xFFFF); PutWord(v, cls);			// predefined class
	PutStr(v, text);
	PutWord(v, 0);									// no creation data
}

}	// anonymous namespace

bool PromptText(CWnd *pParent, const char *psTitle, const char *psPrompt, CString &strText)
{
	std::vector<WORD> t;
	DWORD style = DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU;
	PutWord(t, LOWORD(style)); PutWord(t, HIWORD(style));
	PutWord(t, 0); PutWord(t, 0);					// ex style
	PutWord(t, 4);									// item count
	PutWord(t, 0); PutWord(t, 0); PutWord(t, 220); PutWord(t, 70);
	PutWord(t, 0); PutWord(t, 0);					// no menu, default class
	PutStr(t, L"");									// title (set at init)
	PutWord(t, 8); PutStr(t, L"MS Shell Dlg");		// font

	PutItem(t, WS_CHILD | WS_VISIBLE | SS_LEFT, 8, 8, 204, 10, 1001, 0x0082, L"");
	PutItem(t, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 8, 22, 204, 12, 1002, 0x0081, L"");
	PutItem(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 100, 46, 50, 14, IDOK, 0x0080, L"OK");
	PutItem(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 160, 46, 50, 14, IDCANCEL, 0x0080, L"Cancel");

	CPromptDlg dlg;
	dlg.m_title = psTitle; dlg.m_prompt = psPrompt; dlg.m_text = strText;
	if (!dlg.InitModalIndirect((LPCDLGTEMPLATE)&t[0], pParent)) return false;
	if (dlg.DoModal() != IDOK) return false;
	strText = dlg.m_text;
	return true;
}
