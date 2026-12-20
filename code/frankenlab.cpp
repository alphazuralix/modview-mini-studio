// Filename:-	frankenlab.cpp
//
// Frankenlab: build a new skin for the model on screen out of the skins you already have.
//
//  - sources: every skin of this model (any pk3 or loose file), and the skins of other models built on the same mesh
//    (found by the surface names they share with this model)
//  - whole parts first: head, torso and legs, each taken from any source. The split follows the model's own surface
//    tree, the way the game splits a body for dismemberment (head = the "head" surface and what hangs off it, torso =
//    "torso" and what hangs off it except the head, legs = the rest)
//  - then single surfaces: take one from any source, hide it, or show it again
//  - everything shows on the model at once; "Save as a new skin" writes model_<name>.skin with a menu picture, and
//    copies in what the skin takes from other mods (their images and shaders), so it doesn't depend on them
//

#include "stdafx.h"
#include "includes.h"
#include "model.h"
#include "glm_code.h"
#include "oldskins.h"
#include "pk3.h"
#include "shader.h"
#include "recolor.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "studio.h"
#include "dlg_template.h"
#include "shader_tools.h"
#include <string>
#include <vector>
#include <set>
#include <map>
#include <algorithm>

extern bool g_bReportImageLoadErrors;

namespace {

std::string Lower(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? f : f.substr(i + 1); }
std::string DirOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? "" : f.substr(0, i); }
std::string StemOf(const std::string &p) { std::string n = NameOf(p); size_t i = n.find_last_of('.'); return i == std::string::npos ? n : n.substr(0, i); }
std::string NoExt(const std::string &p) { size_t s = p.find_last_of('/'), d = p.find_last_of('.'); return (d != std::string::npos && (s == std::string::npos || d > s)) ? p.substr(0, d) : p; }
std::string Trim(const std::string &s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }

enum { PART_HEAD, PART_TORSO, PART_LEGS, PART_COUNT };
const char *g_partName[PART_COUNT] = { "head", "torso", "legs" };

struct Source_t
{
	std::string	label;			// what the lists show: "kyle / default", "reborn / red  (other model, 92%)"
	std::string	path;			// models/players/<model>/<file>.skin
	std::string	pk3;			// the pk3 it is read from ("" = loose file)
	bool		bOwn;			// a skin of this very model
	std::map<std::string, std::string> looks;	// surface (lower) -> texture / shader / *off
};

struct Surf_t
{
	std::string	name;			// lower case
	int			part;
	std::string	orig;			// the look it had when the Frankenlab opened
	std::string	look;			// the look it has now
	int			from;			// source index, -1 = as it was
};

// skin text -> surface/look pairs, the way the game reads it (comments out; a line without a comma is skipped here,
// though the game would choke on it)
std::map<std::string, std::string> ParseSkin(const std::string &text)
{
	std::map<std::string, std::string> m;
	std::string t;
	for (size_t i = 0; i < text.size(); i++)
	{
		if (text[i] == '/' && i + 1 < text.size() && text[i+1] == '/') { while (i < text.size() && text[i] != '\n') i++; t += '\n'; continue; }
		t += text[i];
	}
	size_t p = 0;
	while (p < t.size())
	{
		size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
		std::string line = t.substr(p, e - p); p = e + 1;
		size_t c = line.find(',');
		if (c == std::string::npos) continue;
		std::string s = Lower(Trim(line.substr(0, c))), l = Lower(Fwd(Trim(line.substr(c + 1))));
		if (!s.empty() && !l.empty()) m[s] = l;
	}
	return m;
}

bool ReadGame(const std::string &rel, std::string &out)
{
	void *buf = NULL;
	int len = ri.FS_ReadFile(rel.c_str(), &buf);
	if (!buf || len < 0) return false;
	out.assign((const char *)buf, len);
	ri.FS_FreeFile(buf);
	return true;
}

// every .skin under models/players/<folder>/ the game can see (pk3s and loose files): local path -> pk3 name ("" loose)
std::map<std::string, std::string> AllSkinFiles(void)
{
	std::map<std::string, std::string> out;
	std::vector< std::pair<std::string, std::string> > list;
	Pk3_ListEntries(".skin", list);
	for (size_t i = 0; i < list.size(); i++)
	{
		std::string l = Lower(Fwd(list[i].first));
		if (l.compare(0, 15, "models/players/") == 0 && std::count(l.begin(), l.end(), '/') == 3) out[l] = list[i].second;
	}
	std::string base = Edit_BaseFolder() + "models/players/";
	WIN32_FIND_DATAA fd;
	HANDLE h = ::FindFirstFileA((base + "*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
			std::string dir = fd.cFileName;
			WIN32_FIND_DATAA f2;
			HANDLE h2 = ::FindFirstFileA((base + dir + "/*.skin").c_str(), &f2);
			if (h2 == INVALID_HANDLE_VALUE) continue;
			do { out[Lower("models/players/" + dir + "/" + f2.cFileName)] = ""; } while (::FindNextFileA(h2, &f2));
			::FindClose(h2);
		} while (::FindNextFileA(h, &fd));
		::FindClose(h);
	}
	return out;
}

// ---------------------------------------------------------------------------------------------- the window

#define IDF_HEAD		1600		// .. +2 part combos
#define IDF_PARTAPPLY	1603
#define IDF_LIST		1610
#define IDF_SRC			1611
#define IDF_TAKE		1612
#define IDF_HIDE		1613
#define IDF_SHOW		1614
#define IDF_RESET		1615
#define IDF_NAME		1616
#define IDF_SAVE		1617
#define IDF_HINT		1618
#define IDF_INFO		1619
#define IDF_ALL			1620

class CFrankenDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::vector<Source_t> m_src;
	std::vector<Surf_t> m_surf;
	ModelHandle_t m_hModel = 0;
	std::string m_modelKey, m_folder, m_model, m_modSource;
	std::string m_prevSkin, m_prevHead, m_prevTorso, m_prevLower;
	bool m_bApplied = false;

	ModelContainer_t *Container() { return ModelContainer_FindFromModelHandle(m_hModel); }
	CListCtrl *List() { return (CListCtrl *)GetDlgItem(IDF_LIST); }
	void Hint(const std::string &s) { SetDlgItemText(IDF_HINT, s.c_str()); }

	// ---- what the model has and where its parts are
	bool Load()
	{
		m_hModel = Model_GetPrimaryHandle();
		ModelContainer_t *c = Container();
		if (!c) return false;
		m_modelKey = Edit_ModelKey();
		m_folder = Lower(Edit_ModelFolder());
		m_model = Lower(Edit_ModelName());
		m_modSource = Lower(Fwd(Pk3Out_ModelSource()));
		m_prevSkin = c->strCurrentSkinFile; m_prevHead = c->strCurrentPartSkin_Head; m_prevTorso = c->strCurrentPartSkin_Torso; m_prevLower = c->strCurrentPartSkin_Lower;

		// the body split, from the surface tree
		int n = GLMModel_SurfaceCount(m_hModel);
		std::vector<int> parent(n);
		std::vector<std::string> names(n);
		int iHead = -1, iTorso = -1;
		for (int i = 0; i < n; i++)
		{
			parent[i] = GLMModel_SurfaceParent(m_hModel, i);
			names[i] = Lower(GLMModel_GetSurfaceName(m_hModel, i));
			if (names[i] == "head") iHead = i;
			if (names[i] == "torso") iTorso = i;
		}
		auto under = [&](int i, int top) { for (int k = i, guard = 0; k >= 0 && guard < 256; k = parent[k], guard++) if (k == top) return true; return false; };
		// the standard tree (base models): head under torso under hips
		bool bTree = iHead >= 0 && iTorso >= 0 && under(iHead, iTorso);
		std::map<std::string, int> byPartSkin;		// filled below from the model's own head_/torso_/lower_ skins
		auto partOf = [&](int i) -> int
		{
			std::map<std::string, int>::const_iterator ps = byPartSkin.find(names[i]);
			if (ps != byPartSkin.end()) return ps->second;
			if (bTree)
			{
				if (under(i, iHead)) return PART_HEAD;
				if (under(i, iTorso)) return PART_TORSO;
				return PART_LEGS;
			}
			// go by the name
			const std::string &s = names[i];
			const char *head[] = { "head", "face", "hair", "eye", "mouth", "hood", "mask", "helmet", "hat", NULL };
			const char *legs[] = { "hips", "leg", "foot", "feet", "boot", "knee", "belt", "skirt", NULL };
			for (int k = 0; head[k]; k++) if (s.find(head[k]) != std::string::npos) return PART_HEAD;
			for (int k = 0; legs[k]; k++) if (s.find(legs[k]) != std::string::npos) return PART_LEGS;
			return PART_TORSO;
		};

		m_surf.clear();
		const std::vector<RecolorSurface_t> &rs = Recolor_Surfaces();
		std::vector<int> index;
		for (size_t i = 0; i < rs.size(); i++)
		{
			Surf_t s; s.name = Lower(rs[i].name); s.part = PART_LEGS;
			s.orig = s.look = rs[i].shader; s.from = -1;
			m_surf.push_back(s);
			index.push_back(rs[i].index);
		}

		// sources
		CWaitCursor wait;
		m_src.clear();
		std::set<std::string> mine;
		for (size_t i = 0; i < m_surf.size(); i++) mine.insert(m_surf[i].name);
		std::map<std::string, std::string> files = AllSkinFiles();
		std::map<std::string, std::vector<std::string> > byFolder;
		for (std::map<std::string, std::string>::const_iterator it = files.begin(); it != files.end(); ++it) byFolder[DirOf(it->first)].push_back(it->first);
		for (std::map<std::string, std::vector<std::string> >::const_iterator f = byFolder.begin(); f != byFolder.end(); ++f)
		{
			bool bOwn = f->first == m_folder;
			int matchPct = 100;
			if (!bOwn)
			{
				// another model: worth listing only if it is built on the same mesh (judged by its default skin)
				std::string probe = f->first + "/model_default.skin", text;
				if (!files.count(probe) || !ReadGame(probe, text)) continue;
				std::map<std::string, std::string> m = ParseSkin(text);
				int shared = 0;
				for (std::map<std::string, std::string>::const_iterator k = m.begin(); k != m.end(); ++k) if (mine.count(k->first)) shared++;
				if (mine.empty() || shared * 100 < (int)mine.size() * 60) continue;
				matchPct = shared * 100 / (int)mine.size();
			}
			for (size_t k = 0; k < f->second.size(); k++)
			{
				std::string text;
				if (!ReadGame(f->second[k], text)) continue;
				Source_t s;
				s.path = f->second[k]; s.pk3 = files[f->second[k]]; s.bOwn = bOwn;
				s.looks = ParseSkin(text);
				int shared = 0;
				for (std::map<std::string, std::string>::const_iterator l = s.looks.begin(); l != s.looks.end(); ++l) if (mine.count(l->first)) shared++;
				if (shared == 0) continue;
				std::string skin = StemOf(s.path);
				if (skin.compare(0, 6, "model_") == 0) skin = skin.substr(6);
				s.label = NameOf(f->first) + " / " + skin;
				if (!bOwn) s.label += "  (other model, " + std::to_string((long long)matchPct) + "% same surfaces)";
				m_src.push_back(s);
			}
		}
		std::stable_sort(m_src.begin(), m_src.end(), [](const Source_t &a, const Source_t &b) { if (a.bOwn != b.bOwn) return a.bOwn; return _stricmp(a.label.c_str(), b.label.c_str()) < 0; });

		// the body split: the model's own part skins say best which surface is head / torso / legs (the game's
		// customization menu goes by them); then the standard surface tree; then the names
		for (size_t i = 0; i < m_src.size(); i++)
		{
			if (!m_src[i].bOwn) continue;
			std::string f = Lower(NameOf(m_src[i].path));
			int part = f.compare(0, 5, "head_") == 0 ? PART_HEAD : f.compare(0, 6, "torso_") == 0 ? PART_TORSO : f.compare(0, 6, "lower_") == 0 ? PART_LEGS : -1;
			if (part < 0) continue;
			for (std::map<std::string, std::string>::const_iterator l = m_src[i].looks.begin(); l != m_src[i].looks.end(); ++l)
				if (!byPartSkin.count(l->first)) byPartSkin[l->first] = part;
		}
		for (size_t i = 0; i < m_surf.size(); i++) m_surf[i].part = index[i] >= 0 && index[i] < n ? partOf(index[i]) : PART_LEGS;
		return true;
	}

	// ---- preview on the model
	void Apply()
	{
		ModelContainer_t *c = Container();
		if (!c || Edit_ModelKey() != m_modelKey) return;
		bool bPrev = g_bReportImageLoadErrors;
		g_bReportImageLoadErrors = false;
		StringPairVector_t pairs;
		for (size_t i = 0; i < m_surf.size(); i++) pairs.push_back(StringPairVector_t::value_type(m_surf[i].name, m_surf[i].look));
		c->OldSkinSets["~franken"] = pairs;
		OldSkins_Apply(c, "~franken");
		g_bReportImageLoadErrors = bPrev;
		m_bApplied = true;
		Recolor_InvalidateMapping();
		ModelList_ForceRedraw();
	}
	void Restore()
	{
		ModelContainer_t *c = Container();
		if (!m_bApplied || !c || Edit_ModelKey() != m_modelKey) { m_bApplied = false; return; }
		c->OldSkinSets.erase("~franken");
		bool bPrev = g_bReportImageLoadErrors;
		g_bReportImageLoadErrors = false;
		if (!m_prevSkin.empty() && c->OldSkinSets.find(m_prevSkin) != c->OldSkinSets.end())
		{
			OldSkins_Apply(c, m_prevSkin.c_str());
			if (!m_prevHead.empty()) OldSkins_Apply(c, m_prevHead.c_str());
			if (!m_prevTorso.empty()) OldSkins_Apply(c, m_prevTorso.c_str());
			if (!m_prevLower.empty()) OldSkins_Apply(c, m_prevLower.c_str());
		}
		else { c->MaterialBinds.clear(); c->MaterialShaders.clear(); c->strCurrentSkinFile.clear(); OldSkins_ApplyDefault(c); }
		g_bReportImageLoadErrors = bPrev;
		m_bApplied = false;
		Recolor_InvalidateMapping();
		ModelList_ForceRedraw();
	}

	// ---- lists
	void FillList()
	{
		CListCtrl *l = List();
		std::vector<int> sel = Selected();
		l->SetRedraw(FALSE);
		l->DeleteAllItems();
		for (size_t i = 0; i < m_surf.size(); i++)
		{
			const Surf_t &s = m_surf[i];
			int r = l->InsertItem((int)i, s.name.c_str());
			l->SetItemText(r, 1, g_partName[s.part]);
			l->SetItemText(r, 2, s.look == "*off" ? "(hidden)" : s.look.c_str());
			l->SetItemText(r, 3, s.from < 0 ? (s.look == s.orig ? "as it was" : "changed here") : m_src[s.from].label.c_str());
		}
		for (size_t k = 0; k < sel.size(); k++) l->SetItemState(sel[k], LVIS_SELECTED, LVIS_SELECTED);
		l->SetRedraw(TRUE);
		int changed = 0, other = 0; std::set<int> used;
		for (size_t i = 0; i < m_surf.size(); i++) { if (m_surf[i].look != m_surf[i].orig) changed++; if (m_surf[i].from >= 0) used.insert(m_surf[i].from); }
		for (std::set<int>::const_iterator u = used.begin(); u != used.end(); ++u) if (!m_src[*u].bOwn) other++;
		CString t; t.Format("%d surfaces, %d changed, taken from %d skin(s)%s", (int)m_surf.size(), changed, (int)used.size(), other ? " (some from other models)" : "");
		SetDlgItemText(IDF_INFO, t);
	}
	std::vector<int> Selected()
	{
		std::vector<int> v;
		CListCtrl *l = List();
		for (int i = l->GetNextItem(-1, LVNI_SELECTED); i >= 0; i = l->GetNextItem(i, LVNI_SELECTED)) v.push_back(i);
		return v;
	}
	void FillSources()
	{
		for (int p = 0; p < PART_COUNT; p++)
		{
			CComboBox *cb = (CComboBox *)GetDlgItem(IDF_HEAD + p);
			cb->ResetContent();
			cb->AddString("(as it is)"); cb->SetItemData(0, (DWORD_PTR)-1);
			for (size_t i = 0; i < m_src.size(); i++)
			{
				// only sources that have something for this part
				bool any = false;
				for (size_t s = 0; s < m_surf.size() && !any; s++) if (m_surf[s].part == p && m_src[i].looks.count(m_surf[s].name)) any = true;
				if (!any) continue;
				int at = cb->AddString(m_src[i].label.c_str()); cb->SetItemData(at, (DWORD_PTR)i);
			}
			cb->SetCurSel(0);
		}
		CComboBox *cb = (CComboBox *)GetDlgItem(IDF_SRC);
		cb->ResetContent();
		for (size_t i = 0; i < m_src.size(); i++) { int at = cb->AddString(m_src[i].label.c_str()); cb->SetItemData(at, (DWORD_PTR)i); }
		cb->SetCurSel(m_src.empty() ? -1 : 0);
	}
	void Take(int src, const std::vector<int> &which, int &nTaken, int &nMissing)
	{
		nTaken = nMissing = 0;
		for (size_t k = 0; k < which.size(); k++)
		{
			Surf_t &s = m_surf[which[k]];
			if (src < 0) { s.look = s.orig; s.from = -1; nTaken++; continue; }
			std::map<std::string, std::string>::const_iterator it = m_src[src].looks.find(s.name);
			if (it == m_src[src].looks.end()) { nMissing++; continue; }
			s.look = it->second; s.from = src; nTaken++;
		}
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		CListCtrl *l = List();
		l->SetExtendedStyle(l->GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
		l->InsertColumn(0, "Surface", LVCFMT_LEFT, 150);
		l->InsertColumn(1, "Part", LVCFMT_LEFT, 50);
		l->InsertColumn(2, "Look (texture / shader)", LVCFMT_LEFT, 260);
		l->InsertColumn(3, "From", LVCFMT_LEFT, 200);
		SetDlgItemText(IDF_NAME, "franken");
		Reload();
		CAutoLayout::Growers_t g; g.push_back(std::make_pair((UINT)IDF_LIST, 1.0f));
		if (!m_lay.Finish(this, "Dlg_Frankenlab", g)) CenterWindow(GetParent());
		return TRUE;
	}
	void Reload()
	{
		if (!Load()) { Hint("Open a model first."); m_surf.clear(); m_src.clear(); FillSources(); FillList(); return; }
		FillSources();
		FillList();
		int own = 0, other = 0; for (size_t i = 0; i < m_src.size(); i++) (m_src[i].bOwn ? own : other)++;
		CString t; t.Format("Model: %s. %d skin(s) of it and %d of other models on the same mesh to take parts from. "
							"1. Pick whole parts at the top.  2. Fine-tune single surfaces below.  3. Save as a new skin.", m_model.c_str(), own, other);
		SetWindowText(("Frankenlab - " + m_model).c_str());
		Hint((LPCSTR)t);
	}

	afx_msg void OnPartApply()
	{
		int changed = 0;
		for (int p = 0; p < PART_COUNT; p++)
		{
			CComboBox *cb = (CComboBox *)GetDlgItem(IDF_HEAD + p);
			int sel = cb->GetCurSel(); if (sel < 0) continue;
			int src = (int)cb->GetItemData(sel);
			std::vector<int> which;
			for (size_t i = 0; i < m_surf.size(); i++) if (m_surf[i].part == p) which.push_back((int)i);
			int nT = 0, nM = 0;
			Take(src, which, nT, nM);
			changed += nT;
		}
		FillList(); Apply();
		Hint("Parts applied. Surfaces a source has no line for stay as they were. Now fine-tune single surfaces, or save.");
	}
	afx_msg void OnTake()
	{
		std::vector<int> sel = Selected();
		if (sel.empty()) { Hint("Select one or more surfaces in the list first (Ctrl/Shift for several)."); return; }
		CComboBox *cb = (CComboBox *)GetDlgItem(IDF_SRC);
		if (cb->GetCurSel() < 0) return;
		int nT = 0, nM = 0;
		Take((int)cb->GetItemData(cb->GetCurSel()), sel, nT, nM);
		FillList(); Apply();
		CString t; t.Format("%d surface(s) taken from that skin.%s", nT, nM ? " Some aren't in it and stay as they were." : "");
		Hint((LPCSTR)t);
	}
	afx_msg void OnHide() { std::vector<int> sel = Selected(); for (size_t k = 0; k < sel.size(); k++) { m_surf[sel[k]].look = "*off"; m_surf[sel[k]].from = -1; } FillList(); Apply(); }
	afx_msg void OnShow()
	{
		std::vector<int> sel = Selected();
		for (size_t k = 0; k < sel.size(); k++)
		{
			Surf_t &s = m_surf[sel[k]];
			if (s.look != "*off") continue;
			if (s.orig != "*off") { s.look = s.orig; s.from = -1; continue; }
			// hidden from the start: take the first source that shows it
			for (size_t i = 0; i < m_src.size(); i++)
			{
				std::map<std::string, std::string>::const_iterator it = m_src[i].looks.find(s.name);
				if (it != m_src[i].looks.end() && it->second != "*off") { s.look = it->second; s.from = (int)i; break; }
			}
		}
		FillList(); Apply();
	}
	afx_msg void OnReset() { for (size_t i = 0; i < m_surf.size(); i++) { m_surf[i].look = m_surf[i].orig; m_surf[i].from = -1; } FillList(); Apply(); Hint("Back to how the model looked when the Frankenlab opened."); }
	afx_msg void OnSelectAll() { CListCtrl *l = List(); for (int i = 0; i < l->GetItemCount(); i++) l->SetItemState(i, LVIS_SELECTED, LVIS_SELECTED); l->SetFocus(); }

	// ---- saving
	afx_msg void OnSave()
	{
		if (Edit_ModelKey() != m_modelKey) { AfxMessageBox("Another model was opened since; reopen the Frankenlab for it."); return; }
		CString n; GetDlgItemText(IDF_NAME, n);
		std::string skin = Edit_CleanName(n);
		if (skin.empty()) { AfxMessageBox("Type a name for the new skin (letters, digits, _)."); return; }
		if (skin == "default" || skin == "red" || skin == "blue") { AfxMessageBox(("'" + skin + "' is a skin the game picks by itself. Use another name, so the original stays as it is.").c_str()); return; }
		std::string skinPath = m_folder + "/model_" + skin + ".skin";
		if (Pk3_Exists(skinPath.c_str()) || ::GetFileAttributesA((Edit_BaseFolder() + skinPath).c_str()) != INVALID_FILE_ATTRIBUTES)
			if (AfxMessageBox(("This model already has a skin called '" + skin + "'. Saving would replace it in the game. Go on?").c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;

		// the skin, and what it needs from outside this model's own mod and the game
		FileBundle_t files;
		std::string text;
		for (size_t i = 0; i < m_surf.size(); i++) text += m_surf[i].name + "," + m_surf[i].look + "\r\n";
		files.push_back(std::make_pair(skinPath, text));

		std::string shaderText, copied;
		std::set<std::string> have, doneShaders;
		auto foreign = [&](const std::string &rel) -> bool
		{
			std::string src = Lower(Fwd(Pk3_SourcePathOf((Edit_BaseFolder() + rel).c_str())));
			if (src.empty()) return ::GetFileAttributesA((Edit_BaseFolder() + rel).c_str()) != INVALID_FILE_ATTRIBUTES;	// a loose file: the user's own work
			return src != m_modSource && NameOf(src).compare(0, 6, "assets") != 0;
		};
		auto addImage = [&](const std::string &noExt)
		{
			const char *ext[] = { ".tga", ".jpg", ".png" };
			for (int e = 0; e < 3; e++)
			{
				std::string rel = Lower(noExt) + ext[e];
				if (have.count(rel)) return;
				if (!Pk3_Exists((Edit_BaseFolder() + rel).c_str()) && ::GetFileAttributesA((Edit_BaseFolder() + rel).c_str()) == INVALID_FILE_ATTRIBUTES) continue;
				if (!foreign(rel)) return;
				std::string data;
				if (!ReadGame(rel, data)) return;
				files.push_back(std::make_pair(rel, data)); have.insert(rel); copied += "  " + rel + "\n";
				return;
			}
		};
		for (size_t i = 0; i < m_surf.size(); i++)
		{
			const Surf_t &s = m_surf[i];
			if (s.look == "*off" || s.from < 0 || (m_src[s.from].bOwn && Lower(Fwd(m_src[s.from].pk3)) == Lower(NameOf(m_modSource)))) continue;
			std::string look = NoExt(s.look), block;
			if (Shader_GetBlockText(look.c_str(), block))
			{
				if (!doneShaders.count(look)) { doneShaders.insert(look); shaderText += look + "\n" + block + "\n\n"; }
				std::vector<std::string> imgs = Shader_ImagesIn(block);		// the images it uses
				for (size_t m = 0; m < imgs.size(); m++) addImage(NoExt(imgs[m]));
			}
			else addImage(look);
		}
		if (!shaderText.empty()) files.push_back(std::make_pair("shaders/" + m_model + "_" + skin + ".shader", "// made with the ModView Mini-Studio Frankenlab\n\n" + shaderText));

		// menu picture of the model as it looks now
		ShowWindow(SW_HIDE);
		AfxGetMainWnd()->UpdateWindow();
		std::string icon;
		{
			bool bPrev = g_bReportImageLoadErrors;		// a missing image of another mod is no news here
			g_bReportImageLoadErrors = false;
			if (Icon_RenderJPG(128, icon)) files.push_back(std::make_pair(m_folder + "/icon_" + skin + ".jpg", icon));
			g_bReportImageLoadErrors = bPrev;
		}
		ShowWindow(SW_SHOW);

		int mode = PK3OUT_ADDON;
		std::string dir = m_modSource.empty() ? Edit_BaseFolder() : DirOf(Pk3Out_ModelSource()) + "/";
		std::string addon = dir + (m_modSource.empty() ? m_model : StemOf(Pk3Out_ModelSource())) + "_" + skin + ".pk3", report;
		std::string what = "the new skin '" + skin + "' (" + std::to_string((long long)files.size()) + " files)";
		if (!Pk3Out_Choose(this, "Save the Frankenlab skin", what.c_str(), Pk3Out_ModelSource(), addon, mode, addon)) return;
		bool ok = Pk3Out_Save(Pk3Out_ModelSource(), files, mode, addon, report);
		if (ok)
		{
			report += "\n\nIn game: pick '" + skin + "' for " + m_model + " in the character menu, or type /model " + m_model + "/" + skin + " in the console.";
			if (!copied.empty()) report += "\n\nCopied in from other mods, so the skin doesn't need them:\n" + copied;
		}
		AfxMessageBox(report.c_str(), ok ? MB_ICONINFORMATION : MB_ICONWARNING);
	}

	virtual void OnCancel() { Restore(); m_lay.SaveRect(this); DestroyWindow(); }
	virtual void OnOK() {}
	virtual void PostNcDestroy();
	DECLARE_MESSAGE_MAP()
};

CFrankenDlg *g_pFranken = NULL;
void CFrankenDlg::PostNcDestroy() { if (g_pFranken == this) g_pFranken = NULL; delete this; }

BEGIN_MESSAGE_MAP(CFrankenDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_BN_CLICKED(IDF_PARTAPPLY, OnPartApply)
	ON_BN_CLICKED(IDF_TAKE, OnTake)
	ON_BN_CLICKED(IDF_HIDE, OnHide)
	ON_BN_CLICKED(IDF_SHOW, OnShow)
	ON_BN_CLICKED(IDF_RESET, OnReset)
	ON_BN_CLICKED(IDF_ALL, OnSelectAll)
	ON_BN_CLICKED(IDF_SAVE, OnSave)
END_MESSAGE_MAP()

}	// anonymous namespace


void Frankenlab_Show(CWnd *pParent)
{
	if (!Model_GetPrimaryHandle()) { AfxMessageBox("Open a model first."); return; }
	if (g_pFranken) { g_pFranken->ShowWindow(SW_SHOW); Studio_Adopt(g_pFranken, "Frankenlab"); return; }

	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Frankenlab", 420, 300, DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX);
	t.Add(C | SS_LEFT | SS_SUNKEN, 8, 6, 404, 28, IDF_HINT, CDlgTemplate::STATIC, L"");
	t.Add(C | BS_GROUPBOX, 8, 38, 404, 66, 0xFFFF, CDlgTemplate::BUTTON, L"1. Whole parts");
	t.Add(C | SS_LEFT, 16, 52, 36, 10, 0xFFFF, CDlgTemplate::STATIC, L"Head:");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 54, 50, 300, 200, IDF_HEAD + PART_HEAD, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | SS_LEFT, 16, 68, 36, 10, 0xFFFF, CDlgTemplate::STATIC, L"Torso:");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 54, 66, 300, 200, IDF_HEAD + PART_TORSO, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | SS_LEFT, 16, 84, 36, 10, 0xFFFF, CDlgTemplate::STATIC, L"Legs:");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 54, 82, 300, 200, IDF_HEAD + PART_LEGS, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | T | BS_PUSHBUTTON, 360, 81, 46, 14, IDF_PARTAPPLY, CDlgTemplate::BUTTON, L"Apply");
	t.Add(C | SS_LEFT, 8, 110, 300, 10, 0xFFFF, CDlgTemplate::STATIC, L"2. Single surfaces (select one or more):");
	t.AddCls(C | T | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS, 8, 122, 404, 100, IDF_LIST, L"SysListView32");
	t.Add(C | SS_LEFT | SS_ENDELLIPSIS, 8, 226, 404, 10, IDF_INFO, CDlgTemplate::STATIC, L"");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 8, 240, 230, 200, IDF_SRC, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | T | BS_PUSHBUTTON, 242, 239, 56, 14, IDF_TAKE, CDlgTemplate::BUTTON, L"Take from it");
	t.Add(C | T | BS_PUSHBUTTON, 302, 239, 34, 14, IDF_HIDE, CDlgTemplate::BUTTON, L"Hide");
	t.Add(C | T | BS_PUSHBUTTON, 340, 239, 34, 14, IDF_SHOW, CDlgTemplate::BUTTON, L"Show");
	t.Add(C | T | BS_PUSHBUTTON, 378, 239, 34, 14, IDF_ALL, CDlgTemplate::BUTTON, L"All");
	t.Add(C | SS_LEFT, 8, 264, 70, 10, 0xFFFF, CDlgTemplate::STATIC, L"3. New skin name:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 80, 262, 100, 13, IDF_NAME, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_PUSHBUTTON, 186, 261, 84, 14, IDF_SAVE, CDlgTemplate::BUTTON, L"Save as a new skin...");
	t.Add(C | T | BS_PUSHBUTTON, 300, 280, 56, 14, IDF_RESET, CDlgTemplate::BUTTON, L"Start over");
	t.Add(C | T | BS_PUSHBUTTON, 360, 280, 52, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Close");

	CFrankenDlg *p = new CFrankenDlg;
	if (!p->CreateIndirect(t.Get(), pParent)) { delete p; return; }
	g_pFranken = p;
	p->ShowWindow(SW_SHOW);
	Studio_Adopt(p, "Frankenlab");
}
