// Filename:-	skin_editor.cpp
//
// Skin editor + optimizer. Shows the surface -> texture/shader lines of one .skin file in a table, applies every change to
// the model on screen at once, can tidy a skin up (duplicates, dead lines, wrong extensions, ...), check why a model might
// not show up in the multiplayer character menu, and save the result as a new pk3 or as loose files.
//
// The skin on screen is replaced by the one being edited while this window is open; closing it puts the original back.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "files.h"
#include "r_common.h"
#include "model.h"
#include "oldskins.h"
#include "textures.h"
#include "shader.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "pk3.h"
#include "generic_stuff.h"
#include "edit_common.h"
#include "skin_editor.h"
#include "shader_editor.h"
#include "ui_layout.h"
#include "studio.h"
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>

extern bool g_bReportImageLoadErrors;

namespace {

struct SkinRow { std::string surf, tex; };

std::string Low(const std::string &s) { std::string o = s; for (size_t i = 0; i < o.size(); i++) o[i] = (char)tolower((unsigned char)o[i]); return o; }
std::string Trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && isspace((unsigned char)s[a])) a++;
	while (b > a && isspace((unsigned char)s[b - 1])) b--;
	return s.substr(a, b - a);
}
std::string Slashes(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }

// the game accepts "//" and "/* */" comments in skin files; they are not kept when we save
std::string StripComments(const std::string &in)
{
	std::string out;
	size_t i = 0;
	while (i < in.size())
	{
		if (in[i] == '/' && i + 1 < in.size() && in[i + 1] == '*')
		{
			size_t e = in.find("*/", i + 2);
			if (e == std::string::npos) break;
			i = e + 2; continue;
		}
		if (in[i] == '/' && i + 1 < in.size() && in[i + 1] == '/')
		{
			bool tokStart = i == 0 || strchr(" \t\r\n,", in[i - 1]) != NULL;
			if (tokStart) { while (i < in.size() && in[i] != '\n') i++; continue; }
		}
		out += in[i++];
	}
	return out;
}

std::string NoExt(const std::string &n)
{
	size_t d = n.find_last_of('.'), s = n.find_last_of('/');
	if (d != std::string::npos && (s == std::string::npos || d > s)) return n.substr(0, d);
	return n;
}

bool ReadGameFile(const std::string &local, std::string &out)
{
	void *buf = NULL;
	int len = ri.FS_ReadFile(local.c_str(), &buf);
	if (!buf || len < 0) return false;
	out.assign((const char *)buf, len);
	ri.FS_FreeFile(buf);
	return true;
}

bool IsPartSkinName(const std::string &f)
{
	std::string l = Low(f);
	return l.compare(0, 5, "head_") == 0 || l.compare(0, 6, "torso_") == 0 || l.compare(0, 6, "lower_") == 0;
}

// ---- control ids
enum {
	IDC_FILES = 5001, IDC_NEW, IDC_RELOAD, IDC_LIST, IDC_TEXT, IDC_APPLY, IDC_OFF, IDC_BROWSE, IDC_SHADERS,
	IDC_ADDMISSING, IDC_DELROW, IDC_OPT_QUIRKS, IDC_OPT_DUP, IDC_OPT_DEAD, IDC_OPT_SORT, IDC_OPT_DROP,
	IDC_OPTIMIZE, IDC_MPCHECK, IDC_MKDEFAULT, IDC_MPNEW, IDC_STATUS, IDC_SAVE, IDC_CLOSE, IDC_LBL1, IDC_LBL2, IDC_LBL3, IDC_LBL4
};

class CSkinEd : public CWnd
{
public:
	CComboBox	m_files;
	CListCtrl	m_list;
	CEdit		m_text;
	CButton		m_new, m_reload, m_apply, m_off, m_browse, m_shaders, m_addMissing, m_delRow;
	CButton		m_oQuirks, m_oDup, m_oDead, m_oSort, m_oDrop, m_optimize, m_mpCheck, m_mkDefault, m_mpNew, m_save, m_close;
	CStatic		m_l1, m_l2, m_l3, m_l4, m_status;
	CAutoLayout	m_lay;
	void FitColumns(void)
	{
		if (!m_list.m_hWnd) return;
		CRect rc; m_list.GetClientRect(&rc);
		int w = rc.Width() - m_list.GetColumnWidth(0) - m_list.GetColumnWidth(2);
		if (w > 120) m_list.SetColumnWidth(1, w);
	}

	std::vector<SkinRow>				m_rows;
	std::string						m_tag;		// a name tag on the first line (often the model's name), kept; written as "tag,*off" (see BuildText)
	bool							m_bTagBare = false;	// the file had it as a lone word, which the game misreads
	std::string							m_file;			// "model_default.skin"
	bool								m_dirty;
	bool								m_bUpdating;
	ModelHandle_t						m_hModel;
	std::string							m_folder;
	std::vector<std::string>			m_surfs;		// lower case, model order
	std::map<std::string, std::string>	m_origShader;	// surface -> what the model uses before we touch anything
	std::map<std::string, bool>			m_texCache;
	std::string							m_prevSkin, m_prevHead, m_prevTorso, m_prevLower;
	bool								m_bSaved;		// state at open is remembered once
	std::string							m_editKey;
	std::string							m_modelKey;		// which model the editor was opened for (Edit_ModelKey)

	CSkinEd() : m_dirty(false), m_bUpdating(false), m_hModel(0), m_bSaved(false) {}

	BOOL CreatePanel(CWnd *pOwner);
	void OpenForModel(void);
	void RestoreOriginal(void);

	ModelContainer_t *Container() { return ModelContainer_FindFromModelHandle(m_hModel); }
	void SetStatus(const std::string &s) { m_status.SetWindowText(s.c_str()); }

	// ---- data
	void ListSkinFiles(void);
	bool LoadFile(const std::string &file);
	int RowsFromText(const std::string &text);
	std::string BuildText(void) const;
	bool ModelHasSurface(const std::string &s) const { return std::find(m_surfs.begin(), m_surfs.end(), Low(s)) != m_surfs.end(); }
	bool TexExists(const std::string &name);
	std::string Status(size_t i);
	void RefreshList(void);
	void Apply(void);
	void MarkDirty(void) { m_dirty = true; UpdateTitle(); }
	void UpdateTitle(void);

	// ---- actions
	std::string OptimizeRows(bool quirks, bool dup, bool dead, bool sort, bool drop);
	std::string MPReport(std::vector<std::string> &fixIcons, bool &needDefault);
	bool SaveFiles(const FileBundle_t &extra, const std::string &fileName, const std::string &defaultPk3);
	std::string SkinBaseName(const std::string &file) const
	{
		std::string b = NoExt(file);
		if (Low(b).compare(0, 6, "model_") == 0) b = b.substr(6);
		return b;
	}
	std::string KeyFor(const std::string &file) const
	{
		std::string l = Low(file);
		if (l.compare(0, 5, "head_") == 0) return "head_~edit";
		if (l.compare(0, 6, "torso_") == 0) return "torso_~edit";
		if (l.compare(0, 6, "lower_") == 0) return "lower_~edit";
		return "~edit";
	}

	afx_msg void OnClose()
	{
		if (m_dirty && IsWindowVisible())
		{
			int a = ::MessageBox(m_hWnd, ("The changes to " + m_file + " are not saved.\n\n"
										  "YES = save them now\nNO = close and throw them away\nCANCEL = keep the editor open").c_str(),
								 "Skin editor", MB_YESNOCANCEL | MB_ICONQUESTION);
			if (a == IDCANCEL) return;
			if (a == IDYES && !SaveNow()) return;
		}
		m_lay.SaveRect(this); RestoreOriginal(); m_dirty = false; UpdateTitle(); ShowWindow(SW_HIDE);
	}
	bool SaveNow(void)
	{
		if (m_rows.empty()) { SetStatus("There is nothing to save."); return false; }
		return SaveFiles(FileBundle_t(), m_file, "zzz_" + Edit_ModelName() + "_" + SkinBaseName(m_file) + ".pk3");
	}
	afx_msg void OnTimer(UINT_PTR nID)
	{
		if (nID != 1) { CWnd::OnTimer(nID); return; }
		if (!IsWindowVisible() || m_modelKey.empty() || Edit_ModelKey() == m_modelKey) return;
		// another model was opened while the editor was up: the lines on show belong to the old one
		bool bLost = m_dirty;
		m_bSaved = false;			// the old model is gone; nothing of it to put back
		m_dirty = false;
		if (Edit_ModelKey().empty()) { m_modelKey.clear(); SetStatus("The model was closed."); return; }
		OpenForModel();
		SetStatus(bLost ? "Another model was opened, so the editor switched to it. The unsaved changes to the previous model's skin were dropped."
						: "Another model was opened, so the editor switched to it.");
	}
	afx_msg void OnSize(UINT n, int cx, int cy) { CWnd::OnSize(n, cx, cy); m_lay.OnSize(this, cx, cy); FitColumns(); }
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { m_lay.OnGetMinMaxInfo(p); }
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM) { m_lay.SaveRect(this); return 0; }
	afx_msg void OnFileChange();
	afx_msg void OnNew();
	afx_msg void OnReload();
	afx_msg void OnListSel(NMHDR *pNMHDR, LRESULT *pResult);
	afx_msg void OnListDraw(NMHDR *pNMHDR, LRESULT *pResult);
	afx_msg void OnApply();
	afx_msg void OnOff();
	afx_msg void OnBrowse();
	afx_msg void OnShaders();
	afx_msg void OnAddMissing();
	afx_msg void OnDelRow();
	afx_msg void OnOptimize();
	afx_msg void OnMPCheck();
	afx_msg void OnMkDefault();
	afx_msg void OnMPNew();
	afx_msg void OnSaveClick();
	afx_msg void OnCloseClick() { OnClose(); }
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CSkinEd, CWnd)
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_MESSAGE(WM_EXITSIZEMOVE, OnExitSizeMove)
	ON_WM_CLOSE()
	ON_WM_TIMER()
	ON_CBN_SELCHANGE(IDC_FILES, OnFileChange)
	ON_BN_CLICKED(IDC_NEW, OnNew)
	ON_BN_CLICKED(IDC_RELOAD, OnReload)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_LIST, OnListSel)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_LIST, OnListDraw)
	ON_BN_CLICKED(IDC_APPLY, OnApply)
	ON_BN_CLICKED(IDC_OFF, OnOff)
	ON_BN_CLICKED(IDC_BROWSE, OnBrowse)
	ON_BN_CLICKED(IDC_SHADERS, OnShaders)
	ON_BN_CLICKED(IDC_ADDMISSING, OnAddMissing)
	ON_BN_CLICKED(IDC_DELROW, OnDelRow)
	ON_BN_CLICKED(IDC_OPTIMIZE, OnOptimize)
	ON_BN_CLICKED(IDC_MPCHECK, OnMPCheck)
	ON_BN_CLICKED(IDC_MKDEFAULT, OnMkDefault)
	ON_BN_CLICKED(IDC_MPNEW, OnMPNew)
	ON_BN_CLICKED(IDC_SAVE, OnSaveClick)
	ON_BN_CLICKED(IDC_CLOSE, OnCloseClick)
END_MESSAGE_MAP()

HFONT GuiFont(void)
{
	static HFONT f = NULL;
	if (!f) f = (HFONT)::GetStockObject(DEFAULT_GUI_FONT);
	return f;
}

CSkinEd *g_pSkin = NULL;

BOOL CSkinEd::CreatePanel(CWnd *pOwner)
{
	CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1));
	const int W = 560, H = 700;
	CRect r(60, 70, 60 + W + 16, 70 + H);
	if (!CreateEx(WS_EX_TOOLWINDOW, cls, "Skin editor", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN, r, pOwner, 0))
		return FALSE;

	const DWORD vis = WS_CHILD | WS_VISIBLE;
	int y = 8;

	m_l1.Create("Skin file", vis | SS_LEFT, CRect(8, y + 3, 64, y + 19), this, IDC_LBL1);
	m_files.Create(vis | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(68, y, 340, y + 200), this, IDC_FILES);
	m_new.Create("New skin...", vis | BS_PUSHBUTTON, CRect(346, y, 440, y + 22), this, IDC_NEW);
	m_reload.Create("Reload", vis | BS_PUSHBUTTON, CRect(446, y, W, y + 22), this, IDC_RELOAD);
	y += 30;

	m_list.Create(vis | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS, CRect(8, y, W, y + 250), this, IDC_LIST);
	m_list.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
	m_list.InsertColumn(0, "Surface", LVCFMT_LEFT, 170);
	m_list.InsertColumn(1, "Texture or shader", LVCFMT_LEFT, 260);
	m_list.InsertColumn(2, "Check", LVCFMT_LEFT, 105);
	y += 256;

	m_l2.Create("Texture or shader for the selected line(s):", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_LBL2);
	y += 18;
	m_text.Create(vis | WS_BORDER | ES_AUTOHSCROLL, CRect(8, y, W, y + 22), this, IDC_TEXT);
	y += 28;
	m_apply.Create("Apply to line(s)", vis | BS_PUSHBUTTON, CRect(8, y, 120, y + 24), this, IDC_APPLY);
	m_off.Create("Hide (*off)", vis | BS_PUSHBUTTON, CRect(126, y, 210, y + 24), this, IDC_OFF);
	m_browse.Create("Textures...", vis | BS_PUSHBUTTON, CRect(216, y, 300, y + 24), this, IDC_BROWSE);
	m_shaders.Create("Shaders...", vis | BS_PUSHBUTTON, CRect(306, y, 390, y + 24), this, IDC_SHADERS);
	y += 30;
	m_addMissing.Create("Add missing surfaces", vis | BS_PUSHBUTTON, CRect(8, y, 160, y + 24), this, IDC_ADDMISSING);
	m_delRow.Create("Delete line(s)", vis | BS_PUSHBUTTON, CRect(166, y, 270, y + 24), this, IDC_DELROW);
	y += 34;

	m_l3.Create("Optimize this skin (nothing is saved until you press Save):", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_LBL3);
	y += 20;
	m_oQuirks.Create("Fix stray lines, spaces, slashes", vis | BS_AUTOCHECKBOX, CRect(8, y, 260, y + 20), this, IDC_OPT_QUIRKS);
	m_oDup.Create("Remove duplicate lines", vis | BS_AUTOCHECKBOX, CRect(270, y, W, y + 20), this, IDC_OPT_DUP);
	y += 22;
	m_oDead.Create("Remove lines for surfaces the model lacks", vis | BS_AUTOCHECKBOX, CRect(8, y, 260, y + 20), this, IDC_OPT_DEAD);
	m_oSort.Create("Sort in model order", vis | BS_AUTOCHECKBOX, CRect(270, y, W, y + 20), this, IDC_OPT_SORT);
	y += 22;
	m_oDrop.Create("Drop lines whose texture is missing", vis | BS_AUTOCHECKBOX, CRect(8, y, 330, y + 20), this, IDC_OPT_DROP);
	y += 24;
	m_optimize.Create("Optimize now", vis | BS_PUSHBUTTON, CRect(8, y, 120, y + 24), this, IDC_OPTIMIZE);
	y += 34;

	m_l4.Create("Multiplayer character menu:", vis | SS_LEFT, CRect(8, y, W, y + 16), this, IDC_LBL4);
	y += 20;
	m_mpCheck.Create("Check why it may not show...", vis | BS_PUSHBUTTON, CRect(8, y, 190, y + 24), this, IDC_MPCHECK);
	m_mkDefault.Create("Make this the default skin...", vis | BS_PUSHBUTTON, CRect(196, y, 380, y + 24), this, IDC_MKDEFAULT);
	m_mpNew.Create("New menu entry...", vis | BS_PUSHBUTTON, CRect(386, y, W, y + 24), this, IDC_MPNEW);
	y += 34;

	m_status.Create("", vis | SS_LEFT | SS_NOPREFIX, CRect(8, y, W, y + 58), this, IDC_STATUS);
	y += 64;
	m_save.Create("Save skin...", vis | BS_PUSHBUTTON, CRect(8, y, 120, y + 26), this, IDC_SAVE);
	m_close.Create("Close", vis | BS_PUSHBUTTON, CRect(W - 90, y, W, y + 26), this, IDC_CLOSE);

	for (CWnd *c = GetWindow(GW_CHILD); c; c = c->GetWindow(GW_HWNDNEXT))
		::SendMessage(c->m_hWnd, WM_SETFONT, (WPARAM)GuiFont(), TRUE);

	m_oQuirks.SetCheck(BST_CHECKED);
	m_oDup.SetCheck(BST_CHECKED);
	m_oDead.SetCheck(BST_CHECKED);
	m_oSort.SetCheck(BST_CHECKED);

	{
		CAutoLayout::Growers_t g;
		g.push_back(std::make_pair((UINT)IDC_LIST, 1.0f));
		m_lay.Finish(this, "Win_Skin", g);
		FitColumns();
	}
	SetTimer(1, 500, NULL);
	return TRUE;
}

// ============================================================================================ data

void CSkinEd::UpdateTitle(void)
{
	std::string t = "Skin editor - " + m_folder + "/" + m_file + (m_dirty ? "  (changed)" : "");
	SetWindowText(t.c_str());
}

void CSkinEd::ListSkinFiles(void)
{
	m_files.ResetContent();
	std::vector<std::string> names;
	int n = 0;
	char **pp = Sys_ListFiles(va("%s%s", gamedir, m_folder.c_str()), ".skin", NULL, &n, qfalse);
	if (pp)
	{
		for (int i = 0; i < n; i++) names.push_back(pp[i]);
		Sys_FreeFileList(pp);
	}
	std::sort(names.begin(), names.end());
	for (size_t i = 0; i < names.size(); i++) m_files.AddString(names[i].c_str());
	// a skin we are about to create might not be on the list yet
	if (m_files.FindStringExact(-1, m_file.c_str()) == CB_ERR && !m_file.empty()) m_files.AddString(m_file.c_str());
}

bool CSkinEd::LoadFile(const std::string &file)
{
	m_rows.clear();
	m_texCache.clear();
	m_file = file;
	std::string txt;
	int stray = 0;
	if (ReadGameFile(m_folder + "/" + file, txt))
		stray = RowsFromText(txt);
	m_dirty = false;
	UpdateTitle();
	RefreshList();
	Apply();
	char b[160];
	sprintf(b, "%d line(s) read from %.70s.%s", (int)m_rows.size(), file.c_str(), stray ? " Lines with no texture are shown in red." : "");
	SetStatus(b);
	return true;
}

// Fills m_rows from skin text; returns how many lines had no texture
int CSkinEd::RowsFromText(const std::string &text)
{
	std::string txt = StripComments(text);
	int stray = 0;
	size_t pos = 0;
	bool bFirst = true;
	m_tag.clear();
	m_bTagBare = false;
	while (pos <= txt.size())
	{
		size_t e = txt.find('\n', pos);
		std::string line = Trim(txt.substr(pos, e == std::string::npos ? std::string::npos : e - pos));
		pos = e == std::string::npos ? txt.size() + 1 : e + 1;
		if (line.empty()) continue;
		size_t c = line.find(',');
		if (bFirst && c == std::string::npos && line.find_first_of(" \t") == std::string::npos)
		{
			// a single word on the first line is a name tag (some skins carry the model's name there for model browsers).
			// The game itself reads it as a part name, which shifts every pair after it (the skin shows grey), so it is
			// written back as "tag,*off": the word stays, the game ignores a part that doesn't exist
			m_tag = line; m_bTagBare = true; bFirst = false; continue;
		}
		if (bFirst && c != std::string::npos && Low(Trim(line.substr(c + 1))) == "*off" && line.find('/') == std::string::npos)
		{
			// the same tag already written the safe way; it is a tag if the model has no part of that name
			std::string w = Trim(line.substr(0, c));
			bool bSurf = false;
			const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
			for (size_t i = 0; i < surfs.size() && !bSurf; i++) bSurf = Low(surfs[i].name) == Low(w);
			if (!bSurf && !surfs.empty()) { m_tag = w; bFirst = false; continue; }
		}
		bFirst = false;
		SkinRow r;
		if (c == std::string::npos) { r.surf = line; stray++; }
		else { r.surf = Trim(line.substr(0, c)); r.tex = Trim(line.substr(c + 1)); }
		m_rows.push_back(r);
	}
	return stray;
}

std::string CSkinEd::BuildText(void) const
{
	std::string o;
	if (!m_tag.empty()) o += m_tag + ",*off\r\n";	// the name tag stays the first line, as a pair the game ignores
	for (size_t i = 0; i < m_rows.size(); i++)
		if (!m_rows[i].surf.empty()) o += m_rows[i].surf + "," + m_rows[i].tex + "\r\n";
	return o;
}

bool CSkinEd::TexExists(const std::string &name)
{
	if (name.empty()) return false;
	if (name == "*off") return true;
	std::string key = Low(name);
	std::map<std::string, bool>::iterator it = m_texCache.find(key);
	if (it != m_texCache.end()) return it->second;
	bool ok = false;
	std::string n = NoExt(Slashes(name));
	const char *exts[] = { ".tga", ".jpg", ".png", ".jpeg" };
	for (int i = 0; i < 4 && !ok; i++) ok = FileExists(va("%s%s%s", gamedir, n.c_str(), exts[i]));
	if (!ok) { std::string blk; ok = Shader_GetBlockText(n.c_str(), blk); }
	m_texCache[key] = ok;
	return ok;
}

std::string CSkinEd::Status(size_t i)
{
	const SkinRow &r = m_rows[i];
	if (r.tex.empty()) return "no texture";
	bool dup = false, conflict = false;
	for (size_t j = 0; j < m_rows.size(); j++)
	{
		if (j == i || Low(m_rows[j].surf) != Low(r.surf)) continue;
		if (Low(m_rows[j].tex) != Low(r.tex)) conflict = true;
		else if (j < i) dup = true;
	}
	if (conflict) return "conflict";
	if (dup) return "duplicate";
	if (!ModelHasSurface(r.surf)) return "not in model";
	if (r.tex == "*off") return "hidden";
	if (!TexExists(r.tex)) return "texture missing";
	return "ok";
}

void CSkinEd::RefreshList(void)
{
	std::set<int> sel;
	for (POSITION p = m_list.GetFirstSelectedItemPosition(); p;) sel.insert(m_list.GetNextSelectedItem(p));
	m_bUpdating = true;
	m_list.SetRedraw(FALSE);
	m_list.DeleteAllItems();
	for (size_t i = 0; i < m_rows.size(); i++)
	{
		m_list.InsertItem((int)i, m_rows[i].surf.c_str());
		m_list.SetItemText((int)i, 1, m_rows[i].tex.c_str());
		m_list.SetItemText((int)i, 2, Status(i).c_str());
		if (sel.count((int)i)) m_list.SetItemState((int)i, LVIS_SELECTED, LVIS_SELECTED);
	}
	m_list.SetRedraw(TRUE);
	m_bUpdating = false;
}

void CSkinEd::Apply(void)
{
	ModelContainer_t *c = Container();
	if (!c) return;

	bool bPrev = g_bReportImageLoadErrors;
	g_bReportImageLoadErrors = false;

	m_editKey = KeyFor(m_file);
	StringPairVector_t pairs;
	for (size_t i = 0; i < m_rows.size(); i++)
	{
		if (m_rows[i].surf.empty() || m_rows[i].tex.empty() || m_rows[i].surf[0] == '*') continue;
		std::string s = Low(Slashes(m_rows[i].surf)), t = Low(Slashes(m_rows[i].tex));
		for (size_t k = 0; k < s.size();) if (s[k] == ' ') s.erase(k, 1); else k++;
		for (size_t k = 0; k < t.size();) if (t[k] == ' ') t.erase(k, 1); else k++;
		pairs.push_back(StringPairVector_t::value_type(s, t));
	}
	c->OldSkinSets[m_editKey] = pairs;
	OldSkins_Apply(c, m_editKey.c_str());

	g_bReportImageLoadErrors = bPrev;
	Recolor_InvalidateMapping();
	ModelList_ForceRedraw();
}

void CSkinEd::OpenForModel(void)
{
	m_hModel = Model_GetPrimaryHandle();
	ModelContainer_t *c = Container();
	if (!c) { SetStatus("Open a model first."); return; }
	m_folder = Edit_ModelFolder();
	m_modelKey = Edit_ModelKey();

	if (!m_bSaved)
	{
		m_prevSkin = c->strCurrentSkinFile;
		m_prevHead = c->strCurrentPartSkin_Head;
		m_prevTorso = c->strCurrentPartSkin_Torso;
		m_prevLower = c->strCurrentPartSkin_Lower;
		m_bSaved = true;
	}

	// what the model does before we touch anything (cached from the skin that was on screen)
	m_surfs.clear();
	m_origShader.clear();
	const std::vector<RecolorSurface_t> &rs = Recolor_Surfaces();
	for (size_t i = 0; i < rs.size(); i++) { m_surfs.push_back(Low(rs[i].name)); m_origShader[Low(rs[i].name)] = rs[i].shader; }

	std::string want = Low(m_prevSkin);
	std::string pick;
	m_file.clear();
	ListSkinFiles();
	for (int i = 0; i < m_files.GetCount(); i++)
	{
		CString s; m_files.GetLBText(i, s);
		std::string l = Low((LPCSTR)s);
		if (!want.empty() && (l == "model_" + want + ".skin" || l == want + ".skin")) { pick = (LPCSTR)s; break; }
	}
	if (pick.empty() && m_files.FindStringExact(-1, "model_default.skin") != CB_ERR) pick = "model_default.skin";
	if (pick.empty() && m_files.GetCount()) { CString s; m_files.GetLBText(0, s); pick = (LPCSTR)s; }
	if (pick.empty()) pick = "model_default.skin";
	if (m_files.FindStringExact(-1, pick.c_str()) == CB_ERR) m_files.AddString(pick.c_str());
	m_files.SelectString(-1, pick.c_str());
	LoadFile(pick);
}

void CSkinEd::RestoreOriginal(void)
{
	if (!m_bSaved) return;
	ModelContainer_t *c = Container();
	if (c && ModelContainer_FindFromModelHandle(m_hModel) && Edit_ModelKey() == m_modelKey)	// never put one model's skin on another
	{
		c->OldSkinSets.erase("~edit");
		c->OldSkinSets.erase("head_~edit");
		c->OldSkinSets.erase("torso_~edit");
		c->OldSkinSets.erase("lower_~edit");
		bool bPrev = g_bReportImageLoadErrors;
		g_bReportImageLoadErrors = false;
		if (!m_prevSkin.empty() && c->OldSkinSets.find(m_prevSkin) != c->OldSkinSets.end())
		{
			OldSkins_Apply(c, m_prevSkin.c_str());
			if (!m_prevHead.empty()) OldSkins_Apply(c, m_prevHead.c_str());
			if (!m_prevTorso.empty()) OldSkins_Apply(c, m_prevTorso.c_str());
			if (!m_prevLower.empty()) OldSkins_Apply(c, m_prevLower.c_str());
		}
		else
		{
			c->MaterialBinds.clear();
			c->MaterialShaders.clear();
			c->strCurrentSkinFile.clear();
			OldSkins_ApplyDefault(c);
		}
		g_bReportImageLoadErrors = bPrev;
		Model_SetSurfaceHighlight(m_hModel, -1);
	}
	m_bSaved = false;
	Recolor_InvalidateMapping();
	ModelList_ForceRedraw();
}

// ============================================================================================ list events

void CSkinEd::OnFileChange()
{
	int s = m_files.GetCurSel();
	if (s < 0) return;
	if (m_dirty && AfxMessageBox("Throw away the changes made to this skin?", MB_YESNO | MB_ICONQUESTION) != IDYES)
	{
		m_files.SelectString(-1, m_file.c_str());
		return;
	}
	CString f; m_files.GetLBText(s, f);
	LoadFile((LPCSTR)f);
}

void CSkinEd::OnReload()
{
	if (m_dirty && AfxMessageBox("Throw away the changes made to this skin and read it again?", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
	m_hModel = Model_GetPrimaryHandle();
	m_folder = Edit_ModelFolder();
	LoadFile(m_file);
}

void CSkinEd::OnNew()
{
	CString name = "mine";
	if (!PromptText(this, "New skin", "Name of the new skin (letters and digits):", name)) return;
	std::string n = Edit_CleanName(name);
	if (n.empty()) { AfxMessageBox("The name needs at least one letter or digit."); return; }
	std::string file = "model_" + n + ".skin";
	if (m_files.FindStringExact(-1, file.c_str()) != CB_ERR) { AfxMessageBox("A skin with that name exists already; pick it from the list instead."); return; }
	m_files.AddString(file.c_str());
	m_files.SelectString(-1, file.c_str());
	m_file = file;
	MarkDirty();
	Apply();
	RefreshList();
	SetStatus("New skin '" + n + "' (a copy of the previous lines). Change it, then Save.");
}

void CSkinEd::OnListSel(NMHDR *pNMHDR, LRESULT *pResult)
{
	*pResult = 0;
	if (m_bUpdating) return;
	NMLISTVIEW *p = (NMLISTVIEW *)pNMHDR;
	if (!(p->uChanged & LVIF_STATE)) return;
	if (!(p->uNewState & LVIS_SELECTED)) return;
	int i = p->iItem;
	if (i < 0 || i >= (int)m_rows.size()) return;
	if (m_list.GetSelectedCount() == 1) m_text.SetWindowText(m_rows[i].tex.c_str());
	if (ModelHasSurface(m_rows[i].surf)) { Model_SetSurfaceHighlight(m_hModel, m_rows[i].surf.c_str()); ModelList_ForceRedraw(); }
}

void CSkinEd::OnListDraw(NMHDR *pNMHDR, LRESULT *pResult)
{
	NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)pNMHDR;
	*pResult = CDRF_DODEFAULT;
	if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) { *pResult = CDRF_NOTIFYITEMDRAW; return; }
	if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
	{
		int i = (int)cd->nmcd.dwItemSpec;
		if (i >= 0 && i < (int)m_rows.size())
		{
			CString s = m_list.GetItemText(i, 2);
			if (s == "ok") cd->clrText = RGB(0, 110, 0);
			else if (s == "hidden") cd->clrText = RGB(110, 110, 110);
			else if (s == "duplicate" || s == "conflict" || s == "not in model") cd->clrText = RGB(190, 90, 0);
			else cd->clrText = RGB(200, 0, 0);
		}
	}
}

std::vector<int> SelectedRows(CListCtrl &l)
{
	std::vector<int> v;
	for (POSITION p = l.GetFirstSelectedItemPosition(); p;) v.push_back(l.GetNextSelectedItem(p));
	return v;
}

void CSkinEd::OnApply()
{
	std::vector<int> sel = SelectedRows(m_list);
	if (sel.empty()) { SetStatus("Select one or more lines first."); return; }
	CString t; m_text.GetWindowText(t);
	std::string tex = Trim((LPCSTR)t);
	if (tex.empty()) { SetStatus("Type a texture or shader path first (or use Hide)."); return; }
	for (size_t i = 0; i < sel.size(); i++) m_rows[sel[i]].tex = Slashes(tex);
	m_texCache.clear();
	MarkDirty();
	Apply();
	RefreshList();
	SetStatus("Applied to " + std::to_string((long long)sel.size()) + " line(s).");
}

void CSkinEd::OnOff()
{
	m_text.SetWindowText("*off");
	OnApply();
}

void CSkinEd::OnBrowse()
{
	std::vector<std::string> items;
	std::set<std::string> seen;
	std::vector< std::pair<std::string, std::string> > found;
	const char *exts[] = { ".tga", ".jpg", ".png" };
	for (int e = 0; e < 3; e++)
	{
		found.clear();
		Pk3_ListEntries(exts[e], found);
		for (size_t i = 0; i < found.size(); i++)
		{
			std::string n = Slashes(found[i].first);
			if (seen.insert(Low(n)).second) items.push_back(n);
		}
		int cnt = 0;
		char **pp = Sys_ListFiles(va("%s%s", gamedir, m_folder.c_str()), exts[e], NULL, &cnt, qfalse);
		if (pp)
		{
			for (int i = 0; i < cnt; i++)
			{
				std::string n = m_folder + "/" + pp[i];
				if (seen.insert(Low(n)).second) items.push_back(n);
			}
			Sys_FreeFileList(pp);
		}
	}
	std::sort(items.begin(), items.end());
	std::string pick;
	if (PickFromList(this, "Pick a texture", items, m_folder.c_str(), pick)) { m_text.SetWindowText(pick.c_str()); OnApply(); }
}

void CSkinEd::OnShaders()
{
	std::vector<std::string> items;
	Shader_ListNames(items);
	std::sort(items.begin(), items.end());
	std::string pick;
	if (PickFromList(this, "Pick a shader", items, m_folder.c_str(), pick)) { m_text.SetWindowText(pick.c_str()); OnApply(); }
}

void CSkinEd::OnAddMissing()
{
	int added = 0;
	for (size_t s = 0; s < m_surfs.size(); s++)
	{
		bool has = false;
		for (size_t i = 0; i < m_rows.size(); i++) if (Low(m_rows[i].surf) == m_surfs[s]) { has = true; break; }
		if (has) continue;
		SkinRow r; r.surf = m_surfs[s];
		std::map<std::string, std::string>::iterator it = m_origShader.find(m_surfs[s]);
		r.tex = (it != m_origShader.end() && !it->second.empty()) ? it->second : "*off";
		m_rows.push_back(r);
		added++;
	}
	if (added) { MarkDirty(); Apply(); RefreshList(); }
	SetStatus(added ? std::to_string((long long)added) + " surface(s) added with the model's own texture (or hidden if it has none)." : "Every surface of the model already has a line.");
}

void CSkinEd::OnDelRow()
{
	std::vector<int> sel = SelectedRows(m_list);
	if (sel.empty()) { SetStatus("Select one or more lines first."); return; }
	for (int k = (int)sel.size() - 1; k >= 0; k--) m_rows.erase(m_rows.begin() + sel[k]);
	MarkDirty(); Apply(); RefreshList();
	SetStatus(std::to_string((long long)sel.size()) + " line(s) deleted.");
}

// ============================================================================================ optimizer

std::string CSkinEd::OptimizeRows(bool quirks, bool dup, bool dead, bool sort, bool drop)
{
	int nQuirk = 0, nDup = 0, nDead = 0, nMissing = 0, nStray = 0;
	m_texCache.clear();

	if (quirks)
	{
		for (size_t i = 0; i < m_rows.size();)
		{
			SkinRow &r = m_rows[i];
			SkinRow before = r;
			r.surf = Trim(r.surf); r.tex = Trim(Slashes(r.tex));
			for (size_t k = 0; k < r.tex.size();) if (r.tex[k] == ' ' || r.tex[k] == '\t') r.tex.erase(k, 1); else k++;
			for (size_t k = 0; k < r.surf.size();) if (r.surf[k] == ' ' || r.surf[k] == '\t') r.surf.erase(k, 1); else k++;
			while (r.tex.find("//") != std::string::npos) r.tex.erase(r.tex.find("//"), 1);
			if (r.surf.empty() || r.tex.empty() || r.surf[0] == '*') { m_rows.erase(m_rows.begin() + i); nStray++; continue; }
			if (r.surf != before.surf || r.tex != before.tex) nQuirk++;
			i++;
		}
	}

	if (dead)
	{
		for (size_t i = 0; i < m_rows.size();)
			if (!ModelHasSurface(m_rows[i].surf)) { m_rows.erase(m_rows.begin() + i); nDead++; }
			else i++;
	}

	if (dup)
	{
		for (size_t i = 0; i < m_rows.size(); i++)
			for (size_t j = i + 1; j < m_rows.size();)
				if (Low(m_rows[j].surf) == Low(m_rows[i].surf) && Low(m_rows[j].tex) == Low(m_rows[i].tex)) { m_rows.erase(m_rows.begin() + j); nDup++; }
				else j++;
	}

	if (drop)
	{
		for (size_t i = 0; i < m_rows.size();)
			if (!TexExists(m_rows[i].tex)) { m_rows.erase(m_rows.begin() + i); nMissing++; }
			else i++;
	}

	if (sort)
	{
		std::vector<SkinRow> sorted;
		std::vector<bool> used(m_rows.size(), false);
		for (size_t s = 0; s < m_surfs.size(); s++)
			for (size_t i = 0; i < m_rows.size(); i++)
				if (!used[i] && Low(m_rows[i].surf) == m_surfs[s]) { sorted.push_back(m_rows[i]); used[i] = true; }
		for (size_t i = 0; i < m_rows.size(); i++) if (!used[i]) sorted.push_back(m_rows[i]);
		m_rows = sorted;
	}

	int nConflict = 0, nStillMissing = 0;
	for (size_t i = 0; i < m_rows.size(); i++)
	{
		std::string st = Status(i);
		if (st == "conflict") nConflict++;
		else if (st == "texture missing") nStillMissing++;
	}

	char b[600];
	sprintf(b, "Optimized: %d stray/tag line(s) removed, %d line(s) tidied, %d dead line(s) removed, %d duplicate(s) removed, %d missing-texture line(s) dropped.%s%s",
		nStray, nQuirk, nDead, nDup, nMissing,
		nConflict ? "  Still conflicting (same surface, different textures): check them by hand." : "",
		nStillMissing ? "  Textures still missing: shown in red." : "");
	return b;
}

void CSkinEd::OnOptimize()
{
	std::string rep = OptimizeRows(m_oQuirks.GetCheck() == BST_CHECKED, m_oDup.GetCheck() == BST_CHECKED, m_oDead.GetCheck() == BST_CHECKED,
								   m_oSort.GetCheck() == BST_CHECKED, m_oDrop.GetCheck() == BST_CHECKED);
	MarkDirty(); Apply(); RefreshList();
	SetStatus(rep);
}

// ============================================================================================ multiplayer character menu

static bool HasIcon(const std::string &folder, const std::string &iconBase)
{
	const char *exts[] = { ".jpg", ".tga", ".png", ".jpeg" };
	for (int i = 0; i < 4; i++) if (FileExists(va("%s%s/%s%s", gamedir, folder.c_str(), iconBase.c_str(), exts[i]))) return true;
	return false;
}

std::string CSkinEd::MPReport(std::vector<std::string> &fixIcons, bool &needDefault)
{
	fixIcons.clear();
	needDefault = false;
	std::string rep, name = Edit_ModelName();

	if (name.find_first_of(" ") != std::string::npos || name.empty())
		rep += "- The model folder name has a space or is empty; the game's menu may skip it. Rename the folder.\n";

	// a line without a comma, other than a name tag on the first line (kept: EternalJK's model browser finds the model
	// by it): the game reads "surface, texture" pairs with line breaks and commas both as separators, so a stray word
	// further down shifts every pair after it and those surfaces lose their textures
	{
		int stray = 0; std::string first;
		for (size_t i = 0; i < m_rows.size(); i++) if (!m_rows[i].surf.empty() && m_rows[i].tex.empty()) { if (!stray) first = m_rows[i].surf; stray++; }
		if (stray)
			rep += "- " + m_file + " has " + std::to_string((long long)stray) + " line(s) without a comma after its first line (the first: '" + first + "'). "
				   "The game can misread every line after it, so those parts show untextured. Optimize (fix known quirks) removes them.\n";
		if (!m_tag.empty() && m_bTagBare)
			rep += "- The first line of " + m_file + " is the single word '" + m_tag + "' (a name tag). The game reads it as a part name, so every line after it "
				   "shifts and the skin shows grey in game. Saving writes it as '" + m_tag + ",*off': the word stays, the game ignores it.\n";
	}

	std::vector<std::string> skins;
	int n = 0;
	char **pp = Sys_ListFiles(va("%s%s", gamedir, m_folder.c_str()), ".skin", NULL, &n, qfalse);
	if (pp) { for (int i = 0; i < n; i++) skins.push_back(pp[i]); Sys_FreeFileList(pp); }
	// the skin being created counts too
	if (std::find(skins.begin(), skins.end(), m_file) == skins.end() && !m_file.empty()) skins.push_back(m_file);

	bool hasDefault = false, anyModelSkin = false;
	for (size_t i = 0; i < skins.size(); i++)
	{
		std::string f = skins[i], l = Low(f);
		if (l == "model_menu.skin") continue;		// the game's own skin for the 3D menu preview, not a character choice
		if (l == "model_default.skin") hasDefault = true;
		if (l.compare(0, 6, "model_") == 0) anyModelSkin = true;
	}
	if (!hasDefault)
	{
		rep += "- There is no model_default.skin. The menu and the game use it as the model's base skin; without it the model is often missing from the list. "
			   "Use 'Make this the default skin...' to create one.\n";
		needDefault = true;
	}
	if (!anyModelSkin && !skins.empty())
		rep += "- None of the skin files is called model_<name>.skin; the menu only lists those (and head_/torso_/lower_ parts).\n";
	if (skins.empty())
		rep += "- This model has no skin file at all.\n";

	for (size_t i = 0; i < skins.size(); i++)
	{
		std::string l = Low(skins[i]);
		if (l == "model_menu.skin") continue;
		std::string b = NoExt(l), iconBase;
		if (l.compare(0, 6, "model_") == 0) iconBase = "icon_" + b.substr(6);
		else if (IsPartSkinName(l)) iconBase = "icon_" + b;
		else { rep += "- " + skins[i] + " is not named model_<name>.skin, so the menu ignores it.\n"; continue; }
		if (!HasIcon(m_folder, iconBase))
		{
			rep += "- " + skins[i] + " has no icon (" + iconBase + ".jpg/.tga). The menu shows only skins that have an icon.\n";
			if (l.compare(0, 6, "model_") == 0) fixIcons.push_back(iconBase.substr(5));
		}
	}

	if (!FileExists(va("%s%s/sounds.cfg", gamedir, m_folder.c_str())))
		rep += "- No sounds.cfg in the model folder (this does not hide it from the menu, but the model has no voice).\n";

	// textures of the skin being edited
	int missing = 0;
	for (size_t i = 0; i < m_rows.size(); i++) if (Status(i) == "texture missing") missing++;
	if (missing) rep += "- " + std::to_string((long long)missing) + " line(s) of the skin on screen point at textures that can't be found.\n";

	if (rep.empty()) rep = "Nothing wrong found: the model has a default skin, every model_ skin has an icon, and the folder name is fine.\n"
						   "If it still does not show in the game, check that the pk3 is in the 'base' folder (or the mod folder you play).";
	return rep;
}

void CSkinEd::OnMPCheck()
{
	std::vector<std::string> icons; bool needDef;
	std::string rep = MPReport(icons, needDef);
	std::string msg = rep;
	if (!icons.empty() || needDef)
	{
		msg += "\nFix what can be fixed now?\n";
		if (needDef) msg += "  - create model_default.skin from the skin on screen\n";
		for (size_t i = 0; i < icons.size(); i++) msg += "  - make icon_" + icons[i] + ".jpg from the model in that skin\n";
		msg += "\n(You'll choose where to save before anything is written.)";
		if (::MessageBox(m_hWnd, msg.c_str(), "Character menu check", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

		FileBundle_t files;
		if (needDef) files.push_back(std::make_pair(m_folder + "/model_default.skin", BuildText()));
		for (size_t i = 0; i < icons.size(); i++)
		{
			std::string tga;
			if (MenuIcons_RenderSkin(icons[i], tga)) files.push_back(std::make_pair(m_folder + "/icon_" + icons[i] + ".jpg", tga));
		}
		std::string report;
		bool ok = Bundle_Save(this, ("zzz_" + Edit_ModelName() + "_menufix.pk3").c_str(), files, report);
		SetStatus(report);
		if (ok) AfxMessageBox(report.c_str(), MB_ICONINFORMATION);
	}
	else ::MessageBox(m_hWnd, msg.c_str(), "Character menu check", MB_OK | MB_ICONINFORMATION);
}

bool CSkinEd::SaveFiles(const FileBundle_t &extra, const std::string &fileName, const std::string &defaultPk3)
{
	FileBundle_t files;
	files.push_back(std::make_pair(m_folder + "/" + fileName, BuildText()));
	for (size_t i = 0; i < extra.size(); i++) files.push_back(extra[i]);

	// shaders made in the shader editor that this skin uses travel with it
	std::string shName, shText;
	std::vector<std::string> shNames;
	if (ShaderEditor_GetFile(shName, shText, shNames))
	{
		bool uses = false;
		for (size_t i = 0; i < m_rows.size() && !uses; i++)
			for (size_t k = 0; k < shNames.size(); k++)
				if (Low(NoExt(m_rows[i].tex)) == Low(shNames[k])) { uses = true; break; }
		if (uses)
		{
			extern void ShaderEditor_AddPictures(const std::string &text, FileBundle_t &files);
			files.push_back(std::make_pair("shaders/" + shName, shText));
			ShaderEditor_AddPictures(shText, files);		// the pictures shaders made from words need
		}
	}

	std::string report;
	bool ok = Bundle_Save(this, defaultPk3.c_str(), files, report);
	SetStatus(report);
	if (ok)
	{
		m_dirty = false; UpdateTitle();
		AfxMessageBox((report + "\nThe new skin shows up in the game's list after a restart; in ModView, load the model again (or add the pk3 with File > Open from pk3).").c_str(), MB_ICONINFORMATION);
	}
	else if (report != "Not saved.") AfxMessageBox(report.c_str(), MB_ICONWARNING);
	return ok;
}

void CSkinEd::OnSaveClick()
{
	SaveNow();
}

void CSkinEd::OnMkDefault()
{
	if (m_rows.empty()) { SetStatus("There is nothing to save."); return; }
	if (::MessageBox(m_hWnd, "This saves the lines you see as model_default.skin for this model, so it becomes the model's base skin "
							 "(the one the character menu and the game start from).\n\n"
							 "It goes into a new pk3 or loose file; the original skin file is never edited. Continue?",
					 "Make default skin", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
	SaveFiles(FileBundle_t(), "model_default.skin", "zzz_" + Edit_ModelName() + "_default.pk3");
}

void CSkinEd::OnMPNew()
{
	if (m_rows.empty()) { SetStatus("There is nothing to save."); return; }
	CString name = "mine";
	if (!PromptText(this, "New character menu entry",
					"Name of the new menu entry (letters and digits):", name)) return;
	std::string n = Edit_CleanName(name);
	if (n.empty()) { AfxMessageBox("The name needs at least one letter or digit."); return; }
	if (n == "default") { AfxMessageBox("'default' would replace the model's base skin; pick another name (or use 'Make this the default skin')."); return; }

	std::string tga;
	if (::MessageBox(m_hWnd, "The menu picture is made from the model as it is shown in the main window right now (camera, pose, skin). "
							 "Turn the model the way you want it in the picture first.\n\nTake the picture now?",
					 "Menu picture", MB_YESNOCANCEL | MB_ICONQUESTION) != IDYES) return;
	if (!Icon_RenderJPG(128, tga)) { AfxMessageBox("Could not take the picture of the model."); return; }

	FileBundle_t extra;
	extra.push_back(std::make_pair(m_folder + "/icon_" + n + ".jpg", tga));
	if (SaveFiles(extra, "model_" + n + ".skin", "zzz_" + Edit_ModelName() + "_" + n + ".pk3"))
	{
		m_file = "model_" + n + ".skin";
		if (m_files.FindStringExact(-1, m_file.c_str()) == CB_ERR) m_files.AddString(m_file.c_str());
		m_files.SelectString(-1, m_file.c_str());
		UpdateTitle();
	}
}

void EnsureEditor(void)
{
	if (!g_pSkin)
	{
		g_pSkin = new CSkinEd();
		if (!g_pSkin->CreatePanel(AfxGetMainWnd())) { delete g_pSkin; g_pSkin = NULL; }
	}
}

}	// anonymous namespace

// ============================================================================================ public

void SkinEditor_Show(void)
{
	EnsureEditor();
	if (!g_pSkin) return;
	if (Model_GetPrimaryHandle() == 0 || !ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle()))
	{
		AfxMessageBox("Open a model first.");
		return;
	}
	bool bWasUp = g_pSkin->IsWindowVisible() != FALSE;
	g_pSkin->ShowWindow(SW_SHOW);
	if (!bWasUp || g_pSkin->m_modelKey != Edit_ModelKey())
	{
		if (bWasUp) { g_pSkin->m_bSaved = false; g_pSkin->m_dirty = false; }		// a different model: the old one's state is gone
		g_pSkin->OpenForModel();
	}
	Studio_Adopt(g_pSkin, "Skin editor");
}

void SkinEditor_Shutdown(void)
{
	if (g_pSkin) { g_pSkin->RestoreOriginal(); g_pSkin->DestroyWindow(); delete g_pSkin; g_pSkin = NULL; }
}

bool SkinEditor_IsDirty(void)
{
	return g_pSkin && g_pSkin->m_hWnd && g_pSkin->m_dirty && !g_pSkin->m_modelKey.empty() && Edit_ModelKey() == g_pSkin->m_modelKey;
}

bool SkinEditor_GetWork(std::string &file, std::string &text)
{
	if (!SkinEditor_IsDirty()) return false;
	file = g_pSkin->m_file;
	text = g_pSkin->BuildText();
	return true;
}

bool SkinEditor_SaveNow(void)
{
	if (!SkinEditor_IsDirty()) return true;
	g_pSkin->ShowWindow(SW_SHOW);
	return g_pSkin->SaveNow();
}

bool SkinEditor_RestoreWork(const std::string &file, const std::string &text)
{
	SkinEditor_Show();
	if (!g_pSkin || !g_pSkin->IsWindowVisible() || g_pSkin->m_modelKey.empty()) return false;
	CSkinEd &e = *g_pSkin;
	if (!file.empty())
	{
		if (e.m_files.FindStringExact(-1, file.c_str()) == CB_ERR) e.m_files.AddString(file.c_str());
		e.m_files.SelectString(-1, file.c_str());
		e.m_file = file;
	}
	e.m_rows.clear();
	e.m_texCache.clear();
	e.RowsFromText(text);
	e.MarkDirty();
	e.RefreshList();
	e.Apply();
	e.SetStatus("Brought back from the auto-save. These changes are still not saved: press Save to keep them.");
	return true;
}

std::vector<std::string> SkinEditor_ModelSurfaces(void)
{
	std::vector<std::string> v;
	const std::vector<RecolorSurface_t> &rs = Recolor_Surfaces();
	for (size_t i = 0; i < rs.size(); i++) v.push_back(Low(rs[i].name));
	return v;
}

void SkinEditor_AssignShader(const std::vector<std::string> &surfaces, const std::string &shaderName)
{
	SkinEditor_Show();
	if (!g_pSkin || !g_pSkin->IsWindowVisible()) return;
	for (size_t s = 0; s < surfaces.size(); s++)
	{
		bool found = false;
		for (size_t i = 0; i < g_pSkin->m_rows.size(); i++)
			if (Low(g_pSkin->m_rows[i].surf) == Low(surfaces[s])) { g_pSkin->m_rows[i].tex = shaderName; found = true; }
		if (!found) { SkinRow r; r.surf = surfaces[s]; r.tex = shaderName; g_pSkin->m_rows.push_back(r); }
	}
	g_pSkin->m_texCache.clear();
	g_pSkin->MarkDirty();
	g_pSkin->Apply();
	g_pSkin->RefreshList();
}
