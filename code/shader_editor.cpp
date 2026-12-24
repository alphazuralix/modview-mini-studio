// Filename:-	shader_editor.cpp
//
// Shader maker / editor. A form builds the usual Jedi Academy player-model shader (lit base texture, specular, chrome,
// glow, see-through, ...) as plain shader text; the text can be edited by hand, loaded from an existing shader, tried on
// chosen surfaces of the model on screen at once (through the skin editor), and saved into a new pk3 or as a loose file.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "model.h"
#include "textures.h"
#include "shader.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "pk3.h"
#include "files.h"
#include "generic_stuff.h"
#include "edit_common.h"
#include "skin_editor.h"
#include "shader_editor.h"
#include "ui_layout.h"
#include "studio.h"
#include "shader_tools.h"
#include "plainshader.h"
#include <string>
#include <vector>
#include <set>
#include <algorithm>

namespace {

}
std::string RecolorFx_RimTGA(void);			// recolor_export.cpp: the pictures the effects are made of
std::string RecolorFx_LightningTGA(void);
std::string RecolorFx_FireTGA(const unsigned char *c1, const unsigned char *c2);
namespace {

std::string Low(const std::string &s) { std::string o = s; for (size_t i = 0; i < o.size(); i++) o[i] = (char)tolower((unsigned char)o[i]); return o; }
std::string Trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && isspace((unsigned char)s[a])) a++;
	while (b > a && isspace((unsigned char)s[b - 1])) b--;
	return s.substr(a, b - a);
}
std::string NoExt(const std::string &n)
{
	size_t d = n.find_last_of('.'), s = n.find_last_of('/');
	if (d != std::string::npos && (s == std::string::npos || d > s)) return n.substr(0, d);
	return n;
}
std::string Slashes(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }

// shader names defined at the top level of the text; false if the braces don't balance
bool ParseNames(const std::string &text, std::vector<std::string> &names, std::string &problem)
{
	names.clear();
	problem.clear();
	int depth = 0;
	size_t i = 0;
	while (i < text.size())
	{
		char c = text[i];
		if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') { while (i < text.size() && text[i] != '\n') i++; continue; }
		if (c == '/' && i + 1 < text.size() && text[i + 1] == '*')		// block comment: its words are not shader names
		{
			size_t e = text.find("*/", i + 2);
			i = e == std::string::npos ? text.size() : e + 2;
			continue;
		}
		if (c == '{') { depth++; i++; continue; }
		if (c == '}') { depth--; if (depth < 0) { problem = "There is a '}' with no matching '{'."; return false; } i++; continue; }
		if (isspace((unsigned char)c)) { i++; continue; }
		size_t j = i;
		while (j < text.size() && !isspace((unsigned char)text[j]) && text[j] != '{' && text[j] != '}') j++;
		if (depth == 0) names.push_back(text.substr(i, j - i));
		i = j;
	}
	if (depth != 0) { problem = "The braces don't balance: a '{' is missing its '}'."; return false; }
	return true;
}

enum {
	IDC_NAME = 6001, IDC_BASE, IDC_BASEBROWSE, IDC_LOAD, IDC_BOTH, IDC_CUT, IDC_SMOOTH, IDC_SPEC, IDC_SPECTEX, IDC_SPECBR,
	IDC_CHROME, IDC_CHROMETEX, IDC_GLOW, IDC_GLOWTEX, IDC_GLOWBR, IDC_PULSE, IDC_SCROLL, IDC_SCX, IDC_SCY, IDC_BUILD,
	IDC_TEXT, IDC_SURFS, IDC_PREVIEW, IDC_SAVE, IDC_CLOSE, IDC_STATUS, IDC_TIDY,
	IDC_L1, IDC_L2, IDC_L3, IDC_L4, IDC_L5, IDC_L6, IDC_L7, IDC_USE, IDC_WORDS, IDC_TRANSLATE, IDC_WORDHELP, IDC_L8
};

HFONT GuiFont(void) { static HFONT f = NULL; if (!f) f = (HFONT)::GetStockObject(DEFAULT_GUI_FONT); return f; }
HFONT MonoFont(void)
{
	static HFONT f = NULL;
	if (!f) f = ::CreateFontA(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, FIXED_PITCH | FF_MODERN, "Consolas");
	return f ? f : GuiFont();
}

class CShaderEd : public CWnd
{
public:
	CEdit		m_words, m_name, m_base, m_specTex, m_chromeTex, m_glowTex, m_scx, m_scy, m_text;
	CButton		m_translate, m_wordHelp, m_baseBr, m_load, m_both, m_cut, m_smooth, m_spec, m_specBr, m_chrome, m_glow, m_glowBr, m_pulse, m_scroll, m_build, m_preview, m_save, m_close, m_tidy;
	CListCtrl	m_surfs;
	CComboBox	m_use;			// which shader of the text the "Try it" button applies
	CStatic		m_status, m_l1, m_l2, m_l3, m_l4, m_l5, m_l6, m_l7, m_l8;
	bool		m_bPreviewOn;
	CAutoLayout	m_lay;
	std::string	m_modelKey;		// the model the surface list was filled for
	FileBundle_t m_fx;				// pictures the plain-words shaders use (rim light, bolts, fire); saved along when the text names them
	std::string	m_autoBase;		// the base texture OpenForModel filled in by itself
	std::string	m_fromWords;		// the text the last translation gave: as long as nobody changed it, the next one takes its place
	std::string	m_clean;		// the text as last saved (or loaded unchanged), to tell whether there is unsaved work
	bool IsDirty(void) { std::string t = GetText(); return !Trim(t).empty() && t != m_clean; }
	bool SaveNow(void);
	void FitColumns(void)
	{
		if (!m_surfs.m_hWnd) return;
		CRect rc; m_surfs.GetClientRect(&rc);
		if (rc.Width() > 80) m_surfs.SetColumnWidth(0, rc.Width());
	}

	CShaderEd() : m_bPreviewOn(false) {}

	BOOL CreatePanel(CWnd *pOwner);
	void OpenForModel(void);
	std::string BuildText(void);
	std::string GetText(void) { CString t; m_text.GetWindowText(t); return (LPCSTR)t; }
	void SetStatus(const std::string &s) { m_status.SetWindowText(s.c_str()); }
	void PickTexture(CEdit &target, const char *title);
	std::vector<std::string> TickedSurfaces(void);
	void RefreshUse(const char *psPreferred = NULL);
	bool PutText(const std::string &t, const char *psAsk);

	afx_msg void OnClose() { m_lay.SaveRect(this); ShowWindow(SW_HIDE); }
	afx_msg void OnTimer(UINT_PTR nID)
	{
		if (nID != 1) { CWnd::OnTimer(nID); return; }
		if (!IsWindowVisible() || Edit_ModelKey() == m_modelKey || Edit_ModelKey().empty()) return;
		OpenForModel();		// another model: its surfaces in the list (the shader text stays)
		SetStatus("Another model was opened; the surface list now shows its surfaces.");
	}
	afx_msg void OnSize(UINT n, int cx, int cy) { CWnd::OnSize(n, cx, cy); m_lay.OnSize(this, cx, cy); FitColumns(); }
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { m_lay.OnGetMinMaxInfo(p); }
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM) { m_lay.SaveRect(this); return 0; }
	afx_msg void OnBaseBrowse() { PickTexture(m_base, "Pick the base texture"); }
	afx_msg void OnSpecBrowse() { PickTexture(m_specTex, "Pick the specular texture"); }
	afx_msg void OnGlowBrowse() { PickTexture(m_glowTex, "Pick the glow texture"); }
	afx_msg void OnLoad();
	afx_msg void OnBuild();
	afx_msg void OnPreview();
	afx_msg void OnSaveClick();
	afx_msg void OnTidy()
	{
		CString t; m_text.GetWindowText(t);
		std::string s = (LPCSTR)t;
		if (s.find_first_not_of(" \t\r\n") == std::string::npos) { AfxMessageBox("There is no shader text to check yet."); return; }
		if (ShaderTools_TidyText(this, s)) { m_text.SetWindowText(s.c_str()); RefreshUse(); }
	}
	afx_msg void OnTranslate();
	afx_msg void OnWordHelp() { ::MessageBox(m_hWnd, PlainShader_Help(), "Words I know", MB_OK | MB_ICONINFORMATION); }
	void AddPictures(const std::string &text, FileBundle_t &files);
	void TickBase(const std::string &baseIn, int &ticked);
	afx_msg void OnCloseClick() { OnClose(); }
	afx_msg void OnTextChange() { RefreshUse(); }
	afx_msg void OnUseDrop() { RefreshUse(); }
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CShaderEd, CWnd)
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_MESSAGE(WM_EXITSIZEMOVE, OnExitSizeMove)
	ON_WM_CLOSE()
	ON_WM_TIMER()
	ON_BN_CLICKED(IDC_BASEBROWSE, OnBaseBrowse)
	ON_BN_CLICKED(IDC_SPECBR, OnSpecBrowse)
	ON_BN_CLICKED(IDC_GLOWBR, OnGlowBrowse)
	ON_BN_CLICKED(IDC_LOAD, OnLoad)
	ON_BN_CLICKED(IDC_BUILD, OnBuild)
	ON_BN_CLICKED(IDC_TRANSLATE, OnTranslate)
	ON_BN_CLICKED(IDC_WORDHELP, OnWordHelp)
	ON_BN_CLICKED(IDC_PREVIEW, OnPreview)
	ON_BN_CLICKED(IDC_SAVE, OnSaveClick)
	ON_BN_CLICKED(IDC_TIDY, OnTidy)
	ON_BN_CLICKED(IDC_CLOSE, OnCloseClick)
	ON_EN_CHANGE(IDC_TEXT, OnTextChange)
	ON_CBN_DROPDOWN(IDC_USE, OnUseDrop)
END_MESSAGE_MAP()

CShaderEd *g_pSh = NULL;

BOOL CShaderEd::CreatePanel(CWnd *pOwner)
{
	CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
	const int W = 560, H = 836;
	CRect r(90, 50, 90 + W + 16, 50 + H);
	if (!CreateEx(WS_EX_TOOLWINDOW, cls, "Shader editor", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, r, pOwner, 0))
		return FALSE;

	const DWORD vis = WS_CHILD | WS_VISIBLE;
	int y = 8;

	m_l1.Create("Shader name", vis | SS_LEFT, CRect(8, y + 3, 90, y + 19), this, IDC_L1);
	m_name.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(94, y, W, y + 22), this, IDC_NAME);
	y += 28;
	m_l2.Create("Base texture", vis | SS_LEFT, CRect(8, y + 3, 90, y + 19), this, IDC_L2);
	m_base.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(94, y, 330, y + 22), this, IDC_BASE);
	m_baseBr.Create("Browse...", vis | BS_PUSHBUTTON, CRect(336, y, 408, y + 22), this, IDC_BASEBROWSE);
	m_load.Create("Load existing shader...", vis | BS_PUSHBUTTON, CRect(414, y, W, y + 22), this, IDC_LOAD);
	y += 30;

	m_l8.Create("Say it in words (for example: blue glow around the body, slow pulse):", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_L8);
	y += 18;
	m_words.Create(vis | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, CRect(8, y, 410, y + 56), this, IDC_WORDS);
	m_translate.Create("Turn into a shader", vis | BS_PUSHBUTTON, CRect(416, y, W, y + 26), this, IDC_TRANSLATE);
	m_wordHelp.Create("Words I know...", vis | BS_PUSHBUTTON, CRect(416, y + 30, W, y + 56), this, IDC_WORDHELP);
	y += 66;

	m_both.Create("Show both sides (cull none)", vis | BS_AUTOCHECKBOX, CRect(8, y, 270, y + 20), this, IDC_BOTH);
	m_cut.Create("Cut out transparent pixels (alphaFunc GE128)", vis | BS_AUTOCHECKBOX, CRect(276, y, W, y + 20), this, IDC_CUT);
	y += 22;
	m_smooth.Create("Smooth see-through (alpha blend)", vis | BS_AUTOCHECKBOX, CRect(8, y, 270, y + 20), this, IDC_SMOOTH);
	y += 26;

	m_spec.Create("Specular highlights", vis | BS_AUTOCHECKBOX, CRect(8, y + 2, 150, y + 22), this, IDC_SPEC);
	m_specTex.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(156, y, 440, y + 22), this, IDC_SPECTEX);
	m_specBr.Create("Browse...", vis | BS_PUSHBUTTON, CRect(446, y, W, y + 22), this, IDC_SPECBR);
	y += 28;
	m_chrome.Create("Chrome / shiny reflection", vis | BS_AUTOCHECKBOX, CRect(8, y + 2, 150, y + 22), this, IDC_CHROME);
	m_chromeTex.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(156, y, 440, y + 22), this, IDC_CHROMETEX);
	y += 28;
	m_glow.Create("Glow", vis | BS_AUTOCHECKBOX, CRect(8, y + 2, 150, y + 22), this, IDC_GLOW);
	m_glowTex.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(156, y, 440, y + 22), this, IDC_GLOWTEX);
	m_glowBr.Create("Browse...", vis | BS_PUSHBUTTON, CRect(446, y, W, y + 22), this, IDC_GLOWBR);
	y += 28;
	m_pulse.Create("Pulse the glow", vis | BS_AUTOCHECKBOX, CRect(156, y, 290, y + 20), this, IDC_PULSE);
	m_scroll.Create("Scroll the glow:", vis | BS_AUTOCHECKBOX, CRect(296, y, 410, y + 20), this, IDC_SCROLL);
	m_l3.Create("x", vis | SS_LEFT, CRect(414, y + 3, 424, y + 19), this, IDC_L3);
	m_scx.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(426, y, 470, y + 22), this, IDC_SCX);
	m_l4.Create("y", vis | SS_LEFT, CRect(476, y + 3, 486, y + 19), this, IDC_L4);
	m_scy.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(488, y, 532, y + 22), this, IDC_SCY);
	y += 32;

	m_build.Create("Build the text from the form", vis | BS_PUSHBUTTON, CRect(8, y, 220, y + 24), this, IDC_BUILD);
	m_l5.Create("(replaces the text below)", vis | SS_LEFT, CRect(228, y + 5, W, y + 21), this, IDC_L5);
	y += 30;

	m_text.Create(vis | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN, CRect(8, y, W, y + 190), this, IDC_TEXT);
	y += 196;

	m_l7.Create("Shader to apply", vis | SS_LEFT, CRect(8, y + 4, 106, y + 20), this, IDC_L7);
	m_use.Create(vis | WS_VSCROLL | CBS_DROPDOWNLIST, CRect(110, y, W, y + 220), this, IDC_USE);
	y += 30;

	m_l6.Create("Tick the surfaces that should use it (needs the skin editor, it opens by itself):", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_L6);
	y += 18;
	m_surfs.Create(vis | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_NOCOLUMNHEADER | LVS_SHOWSELALWAYS, CRect(8, y, W, y + 110), this, IDC_SURFS);
	m_surfs.SetExtendedStyle(LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
	m_surfs.InsertColumn(0, "Surface", LVCFMT_LEFT, 500);
	y += 116;

	m_preview.Create("Try it on the model", vis | BS_PUSHBUTTON, CRect(8, y, 150, y + 26), this, IDC_PREVIEW);
	m_save.Create("Save shader...", vis | BS_PUSHBUTTON, CRect(156, y, 270, y + 26), this, IDC_SAVE);
	m_tidy.Create("Check && tidy...", vis | BS_PUSHBUTTON, CRect(276, y, 390, y + 26), this, IDC_TIDY);
	m_close.Create("Close", vis | BS_PUSHBUTTON, CRect(W - 90, y, W, y + 26), this, IDC_CLOSE);
	y += 34;
	m_status.Create("", vis | SS_LEFT | SS_NOPREFIX, CRect(8, y, W, y + 56), this, IDC_STATUS);

	for (CWnd *c = GetWindow(GW_CHILD); c; c = c->GetWindow(GW_HWNDNEXT))
		::SendMessage(c->m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);
	::SendMessage(m_text.m_hWnd, WM_SETFONT, (WPARAM)MonoFont(), TRUE);

	{
		CAutoLayout::Growers_t g;
		g.push_back(std::make_pair((UINT)IDC_TEXT, 2.0f));
		g.push_back(std::make_pair((UINT)IDC_SURFS, 1.0f));
		m_lay.Finish(this, "Win_Shader", g);
		FitColumns();
	}

	m_chromeTex.SetWindowText("gfx/effects/chr_inv");
	m_scx.SetWindowText("0");
	m_scy.SetWindowText("0.5");
	m_spec.SetCheck(BST_CHECKED);
	SetTimer(1, 500, NULL);
	return TRUE;
}

void CShaderEd::OpenForModel(void)
{
	m_surfs.DeleteAllItems();
	m_modelKey = Edit_ModelKey();
	std::vector<std::string> sf = SkinEditor_ModelSurfaces();
	for (size_t i = 0; i < sf.size(); i++) m_surfs.InsertItem((int)i, sf[i].c_str());

	CString n; m_name.GetWindowText(n);
	if (n.IsEmpty())
	{
		std::string folder = Edit_ModelFolder();
		m_name.SetWindowText((folder + "/" + Edit_ModelName() + "_fx").c_str());
	}
	// the texture to start from: what the torso wears (or the first surface that has one)
	CString b; m_base.GetWindowText(b);
	const std::vector<RecolorSurface_t> &rs = Recolor_Surfaces();
	std::string folder = Low(Edit_ModelFolder());
	if (b.IsEmpty() || (Low((LPCSTR)b) == Low(m_autoBase) && Low((LPCSTR)b).compare(0, folder.size() + 1, folder + "/") != 0))
	{
		std::string first, torso;
		for (size_t i = 0; i < rs.size(); i++)
		{
			if (rs[i].textures.empty() || rs[i].textures[0].empty() || rs[i].textures[0][0] == '*') continue;
			if (first.empty()) first = rs[i].textures[0];
			if (torso.empty() && Low(rs[i].name).compare(0, 5, "torso") == 0) torso = rs[i].textures[0];
		}
		m_autoBase = NoExt(torso.empty() ? first : torso);
		m_base.SetWindowText(m_autoBase.c_str());
	}
	CString t; m_text.GetWindowText(t);
	if (t.IsEmpty() && !m_bPreviewOn) SetStatus("Write what you want in words, or fill in the form and press 'Build the text from the form', or load an existing shader to edit it.");
}

void CShaderEd::PickTexture(CEdit &target, const char *title)
{
	std::vector<std::string> items;
	std::set<std::string> seen;
	std::vector< std::pair<std::string, std::string> > found;
	const char *exts[] = { ".tga", ".jpg", ".png" };
	std::string folder = Edit_ModelFolder();
	for (int e = 0; e < 3; e++)
	{
		found.clear();
		Pk3_ListEntries(exts[e], found);
		for (size_t i = 0; i < found.size(); i++)
		{
			std::string n = NoExt(Slashes(found[i].first));
			if (seen.insert(Low(n)).second) items.push_back(n);
		}
		int cnt = 0;
		char **pp = Sys_ListFiles(va("%s%s", gamedir, folder.c_str()), exts[e], NULL, &cnt, qfalse);
		if (pp)
		{
			for (int i = 0; i < cnt; i++)
			{
				std::string n = NoExt(folder + "/" + pp[i]);
				if (seen.insert(Low(n)).second) items.push_back(n);
			}
			Sys_FreeFileList(pp);
		}
	}
	std::sort(items.begin(), items.end());
	std::string pick;
	if (PickFromList(this, title, items, folder.c_str(), pick)) target.SetWindowText(pick.c_str());
}

std::string CShaderEd::BuildText(void)
{
	CString cn, cb, cs, cc, cg, sx, sy;
	m_name.GetWindowText(cn); m_base.GetWindowText(cb); m_specTex.GetWindowText(cs); m_chromeTex.GetWindowText(cc);
	m_glowTex.GetWindowText(cg); m_scx.GetWindowText(sx); m_scy.GetWindowText(sy);
	std::string name = Slashes(Trim((LPCSTR)cn)), base = NoExt(Slashes(Trim((LPCSTR)cb)));
	std::string spec = NoExt(Slashes(Trim((LPCSTR)cs))), chrome = NoExt(Slashes(Trim((LPCSTR)cc))), glow = NoExt(Slashes(Trim((LPCSTR)cg)));
	std::string x = Trim((LPCSTR)sx), yv = Trim((LPCSTR)sy);
	if (x.empty()) x = "0";
	if (yv.empty()) yv = "0";

	const char *N = "\r\n";
	std::string t = name + N + "{" + N;
	if (m_both.GetCheck() == BST_CHECKED) t += std::string("\tcull none") + N;

	t += std::string("\t{") + N + "\t\tmap " + base + N;
	if (m_cut.GetCheck() == BST_CHECKED) t += std::string("\t\talphaFunc GE128") + N;
	if (m_smooth.GetCheck() == BST_CHECKED) t += std::string("\t\tblendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA") + N;
	t += std::string("\t\trgbGen lightingDiffuse") + N + "\t}" + N;

	if (m_chrome.GetCheck() == BST_CHECKED && !chrome.empty())
		t += std::string("\t{") + N + "\t\tmap " + chrome + N + "\t\tblendFunc GL_DST_COLOR GL_SRC_COLOR" + N + "\t\ttcGen environment" + N + "\t}" + N;

	if (m_glow.GetCheck() == BST_CHECKED && !glow.empty())
	{
		t += std::string("\t{") + N + "\t\tmap " + glow + N + "\t\tblendFunc GL_ONE GL_ONE" + N + "\t\tglow" + N;
		if (m_pulse.GetCheck() == BST_CHECKED) t += std::string("\t\trgbGen wave sin 0.6 0.4 0 0.8") + N;
		else t += std::string("\t\trgbGen identity") + N;
		if (m_scroll.GetCheck() == BST_CHECKED) t += "\t\ttcMod scroll " + x + " " + yv + N;
		t += std::string("\t}") + N;
	}

	if (m_spec.GetCheck() == BST_CHECKED && !spec.empty())
		t += std::string("\t{") + N + "\t\tmap " + spec + N + "\t\tblendFunc GL_SRC_ALPHA GL_ONE" + N + "\t\tdetail" + N + "\t\talphaGen lightingSpecular" + N + "\t}" + N;

	t += std::string("}") + N;
	return t;
}

void CShaderEd::OnBuild()
{
	CString cn, cb; m_name.GetWindowText(cn); m_base.GetWindowText(cb);
	if (Trim((LPCSTR)cn).empty()) { SetStatus("Give the shader a name first (a path like models/players/kyle/kyle_torso_fx)."); return; }
	if (Trim((LPCSTR)cb).empty()) { SetStatus("Pick the base texture first."); return; }
	if (!PutText(BuildText(), "the new shader built from the form")) return;
	RefreshUse(Trim((LPCSTR)cn).c_str());

	int ticked = 0;
	TickBase((LPCSTR)cb, ticked);
	SetStatus("Text built. " + std::to_string((long long)ticked) + " surface(s) that use this texture are ticked below; press 'Try it on the model'.");
}

// ticks the surfaces that use a base texture, as a starting point
void CShaderEd::TickBase(const std::string &baseIn, int &ticked)
{
	std::string base = Low(NoExt(Slashes(Trim(baseIn))));
	const std::vector<RecolorSurface_t> &rs = Recolor_Surfaces();
	ticked = 0;
	for (int i = 0; i < m_surfs.GetItemCount(); i++)
	{
		bool use = false;
		CString nm = m_surfs.GetItemText(i, 0);
		for (size_t k = 0; k < rs.size(); k++)
			if (Low(rs[k].name) == Low((LPCSTR)nm))
				for (size_t t = 0; t < rs[k].textures.size(); t++) if (Low(rs[k].textures[t]) == base) use = true;
		m_surfs.SetCheck(i, use);
		if (use) ticked++;
	}
}

// "blue glow around the body, pulsing" -> shader text
void CShaderEd::OnTranslate()
{
	CString cw, cn, cb; m_words.GetWindowText(cw); m_name.GetWindowText(cn); m_base.GetWindowText(cb);
	if (Trim((LPCSTR)cw).empty()) { SetStatus("Write what the shader should look like first, one effect per line or separated by commas. 'Words I know' has examples."); return; }
	std::string base = NoExt(Slashes(Trim((LPCSTR)cb)));
	PlainShader_t p = PlainShader_Translate((LPCSTR)cw, Slashes(Trim((LPCSTR)cn)), base, Edit_ModelFolder());
	std::string say;
	for (size_t i = 0; i < p.notes.size(); i++) say += (say.empty() ? "" : " ") + p.notes[i];
	if (p.text.empty()) { SetStatus(say.empty() ? "Nothing in there was understood." : say); return; }

	std::string t; for (size_t i = 0; i < p.text.size(); i++) { if (p.text[i] == '\n' && (i == 0 || p.text[i - 1] != '\r')) t += '\r'; t += p.text[i]; }		// line ends an edit box understands
	if (!m_fromWords.empty() && GetText() == m_fromWords) m_text.SetWindowText(t.c_str());
	else if (!PutText(t, "the new shader made from your words")) return;
	m_fromWords = GetText() == t ? t : std::string();

	// the pictures it is made of: there for the preview at once, and saved along with the shader
	std::string folder = Edit_ModelFolder();
	auto have = [&](const std::string &rel) { for (size_t i = 0; i < m_fx.size(); i++) if (m_fx[i].first == rel) return true; return false; };
	if (p.bRim && !have(folder + "/ministudio_fx_rim.tga")) m_fx.push_back(std::make_pair(folder + "/ministudio_fx_rim.tga", RecolorFx_RimTGA()));
	if (p.bBolts && !have(folder + "/ministudio_lightning.tga")) m_fx.push_back(std::make_pair(folder + "/ministudio_lightning.tga", RecolorFx_LightningTGA()));
	for (size_t i = 0; i < p.fires.size(); i++) if (!have(p.fires[i].path + ".tga")) m_fx.push_back(std::make_pair(p.fires[i].path + ".tga", RecolorFx_FireTGA(p.fires[i].c1, p.fires[i].c2)));
	Pk3_SetOverlay("shaderwords", m_fx);

	std::vector<std::string> names; std::string problem;
	if (ParseNames(t, names, problem) && !names.empty()) RefreshUse(names[0].c_str());
	int ticked = 0; TickBase(base, ticked);
	std::string did; for (size_t i = 0; i < p.did.size(); i++) did += (i ? "; " : "") + p.did[i];
	SetStatus("Understood: " + did + "." + (say.empty() ? "" : " " + say) + (ticked ? " Press 'Try it on the model'." : " Tick the surfaces below and press 'Try it on the model'."));
}

// adds the made pictures the text uses to files about to be saved
void CShaderEd::AddPictures(const std::string &text, FileBundle_t &files)
{
	std::string low = Low(text);
	for (size_t i = 0; i < m_fx.size(); i++)
	{
		size_t at = low.find(Low(NoExt(m_fx[i].first)));
		bool uses = false;
		for (; at != std::string::npos && !uses; at = low.find(Low(NoExt(m_fx[i].first)), at + 1))		// the whole name, not the start of a longer one
		{ size_t e = at + NoExt(m_fx[i].first).size(); uses = e >= low.size() || isspace((unsigned char)low[e]) || low[e] == '.'; }
		if (uses) files.push_back(m_fx[i]);
	}
}

void CShaderEd::OnLoad()
{
	std::vector<std::string> names;
	Shader_ListNames(names);
	std::sort(names.begin(), names.end());
	std::string pick;
	if (!PickFromList(this, "Load an existing shader", names, Edit_ModelFolder().c_str(), pick)) return;
	std::string blk;
	if (!Shader_GetBlockText(pick.c_str(), blk)) { SetStatus("Could not read that shader."); return; }
	std::string text = pick + "\r\n";
	// the block comes with the file's own line endings; make them edit-box friendly
	std::string fixed;
	for (size_t i = 0; i < blk.size(); i++)
	{
		if (blk[i] == '\r') continue;
		if (blk[i] == '\n') fixed += "\r\n"; else fixed += blk[i];
	}
	size_t a = 0;
	while (a < fixed.size() && (fixed[a] == '\r' || fixed[a] == '\n' || fixed[a] == ' ' || fixed[a] == '\t')) a++;
	text += fixed.substr(a);
	if (!PutText(text, "the loaded shader")) return;
	if (GetText() == text) m_clean = text;		// just what is already in the game files: nothing to lose yet
	m_name.SetWindowText(pick.c_str());
	RefreshUse(pick.c_str());
	SetStatus("Loaded '" + pick + "'. Edit the text and try it on the model. The form is not filled in from it; it is only for building new ones.");
}

// Puts a shader into the text box. An empty box just gets it; otherwise ask whether to replace the text or add it after the shaders already there.
bool CShaderEd::PutText(const std::string &t, const char *psAsk)
{
	CString old; m_text.GetWindowText(old);
	if (Trim((LPCSTR)old).empty()) { m_text.SetWindowText(t.c_str()); return true; }
	std::string q = std::string("The text box already holds shader text. What should happen to ") + psAsk + "?\n\n"
		"YES = add it after the shaders that are already there (keep them)\n"
		"NO = replace everything in the text box with it\n"
		"CANCEL = do nothing";
	int a = ::MessageBox(m_hWnd, q.c_str(), "Shader text", MB_YESNOCANCEL | MB_ICONQUESTION);
	if (a == IDCANCEL) return false;
	if (a == IDYES)
	{
		std::string all = (LPCSTR)old;
		while (!all.empty() && (all[all.size() - 1] == '\r' || all[all.size() - 1] == '\n' || all[all.size() - 1] == ' ' || all[all.size() - 1] == '\t')) all.erase(all.size() - 1);
		m_text.SetWindowText((all + "\r\n\r\n" + t).c_str());
	}
	else m_text.SetWindowText(t.c_str());
	return true;
}

// Fills the "Shader to apply" list with the shader names found in the text, keeping the current choice (or choosing psPreferred).
void CShaderEd::RefreshUse(const char *psPreferred)
{
	if (!m_use.m_hWnd) return;
	CString cur;
	int sel = m_use.GetCurSel();
	if (sel >= 0) m_use.GetLBText(sel, cur);
	std::string want = psPreferred ? Low(Slashes(Trim(psPreferred))) : Low(std::string((LPCSTR)cur));

	std::vector<std::string> names; std::string problem;
	m_use.ResetContent();
	if (!ParseNames(GetText(), names, problem)) return;		// text still being typed: leave the list empty
	int pick = 0;
	for (size_t i = 0; i < names.size(); i++)
	{
		m_use.AddString(names[i].c_str());
		if (Low(names[i]) == want) pick = (int)i;
	}
	if (!names.empty()) m_use.SetCurSel(pick);
}

std::vector<std::string> CShaderEd::TickedSurfaces(void)
{
	std::vector<std::string> v;
	for (int i = 0; i < m_surfs.GetItemCount(); i++)
		if (m_surfs.GetCheck(i)) v.push_back((LPCSTR)m_surfs.GetItemText(i, 0));
	return v;
}

void CShaderEd::OnPreview()
{
	std::string text = GetText();
	std::vector<std::string> names; std::string problem;
	if (!ParseNames(text, names, problem)) { SetStatus(problem); return; }
	if (names.empty()) { SetStatus("The text holds no shader yet. Build it from the form first."); return; }

	RefreshUse();
	std::string use = names[0];
	int sel = m_use.GetCurSel();
	if (sel >= 0) { CString c; m_use.GetLBText(sel, c); use = (LPCSTR)c; }

	Shader_SetPreviewText(text.c_str());
	m_bPreviewOn = true;

	std::vector<std::string> surfs = TickedSurfaces();
	if (surfs.empty()) { SetStatus("The shader '" + use + "' is loaded, but no surface is ticked, so nothing uses it yet. Tick surfaces below and press the button again."); return; }
	SkinEditor_AssignShader(surfs, use);
	SetStatus("Showing '" + use + "' on " + std::to_string((long long)surfs.size()) + " surface(s). Pick another shader in 'Shader to apply', tick other surfaces and press the button again to use several shaders. "
			  "The change lives in the skin editor's table until you save there.");
}

void CShaderEd::OnSaveClick()
{
	SaveNow();
}

bool CShaderEd::SaveNow(void)
{
	std::string text = GetText();
	std::vector<std::string> names; std::string problem;
	if (!ParseNames(text, names, problem)) { SetStatus(problem); AfxMessageBox(("The shader text can't be saved yet: " + problem).c_str(), MB_ICONWARNING); return false; }
	if (names.empty()) { SetStatus("The text holds no shader yet."); return false; }

	CString fname = (Edit_ModelName() + "_custom").c_str();
	if (!PromptText(this, "Save shader", "Name of the shader file (it goes in the shaders folder as <name>.shader):", fname)) return false;
	std::string base = Edit_CleanName(fname);
	if (base.empty()) { SetStatus("The file name needs at least one letter or digit."); return false; }

	FileBundle_t files;
	files.push_back(std::make_pair("shaders/" + base + ".shader", text));
	AddPictures(text, files);
	std::string report;
	bool ok = Bundle_Save(this, ("zzz_" + Edit_ModelName() + "_shaders.pk3").c_str(), files, report);
	SetStatus(report);
	if (ok)
	{
		m_clean = text;
		AfxMessageBox((report + "\nThe skin that uses it has to name the shader (skin editor > Shaders...) and be saved too.").c_str(), MB_ICONINFORMATION);
	}
	else if (report != "Not saved.") AfxMessageBox(report.c_str(), MB_ICONWARNING);
	return ok;
}

}	// anonymous namespace

// ============================================================================================ public

void ShaderEditor_Show(void)
{
	if (!g_pSh)
	{
		g_pSh = new CShaderEd();
		if (!g_pSh->CreatePanel(AfxGetMainWnd())) { delete g_pSh; g_pSh = NULL; return; }
	}
	if (Model_GetPrimaryHandle() == 0)
	{
		AfxMessageBox("Open a model first.");
		return;
	}
	g_pSh->ShowWindow(SW_SHOW);
	g_pSh->OpenForModel();
	Studio_Adopt(g_pSh, "Shader editor");
}

void ShaderEditor_Shutdown(void)
{
	Shader_SetPreviewText(NULL);
	if (g_pSh) { g_pSh->DestroyWindow(); delete g_pSh; g_pSh = NULL; }
}

bool ShaderEditor_IsDirty(void)
{
	return g_pSh && g_pSh->m_hWnd && g_pSh->IsDirty();
}

std::string ShaderEditor_Text(void)
{
	return (g_pSh && g_pSh->m_hWnd) ? g_pSh->GetText() : std::string();
}

bool ShaderEditor_SaveNow(void)
{
	if (!ShaderEditor_IsDirty()) return true;
	g_pSh->ShowWindow(SW_SHOW);
	return g_pSh->SaveNow();
}

bool ShaderEditor_RestoreText(const std::string &text)
{
	ShaderEditor_Show();
	if (!g_pSh || !g_pSh->m_hWnd || !g_pSh->IsWindowVisible()) return false;
	g_pSh->m_text.SetWindowText(text.c_str());
	g_pSh->m_clean.clear();
	g_pSh->RefreshUse();
	g_pSh->SetStatus("Brought back from the auto-save. This text is still not saved: press Save to keep it.");
	return true;
}

void ShaderEditor_AddPictures(const std::string &text, FileBundle_t &files)
{
	if (g_pSh && g_pSh->m_hWnd) g_pSh->AddPictures(text, files);
}

bool ShaderEditor_GetFile(std::string &fileName, std::string &text, std::vector<std::string> &names)
{
	if (!g_pSh || !g_pSh->m_bPreviewOn) return false;
	text = g_pSh->GetText();
	std::string problem;
	if (!ParseNames(text, names, problem) || names.empty()) return false;
	fileName = Edit_ModelName() + "_custom.shader";
	return true;
}
