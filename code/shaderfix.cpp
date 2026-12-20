// Filename:-	shaderfix.cpp
//
// Shader fixes: recipes learned from a good .shader file, applied to every model built on the same mesh.
//
// Example: the shader of a good swtorrevan-based mod gives swtorrevan's textures "cull disable" (both sides drawn, so sleeves and capes don't vanish
// when seen from inside), depthWrite, a chrome reflection and a shine. Learned as the "swtorrevan shader fix", it can give
// the same treatment to any skin of a swtorrevan-mesh model whose textures have no shader (or a different one) -
// recolors, ports, other skin packs.
//
// A fix = one rule per texture name ("timeline_arms", "cape_reborn" ...), whose { } block has the texture path replaced
// by $TEX, plus the surface names of the mesh it was made for. A texture matches a rule if its file name is the rule's
// name, or the rule's name + "_something" (timeline_arms_deepblue). Models match a fix if their skins name most of its
// surfaces.
//
// Fixes are text files in "shaderfixes" next to ModViewMiniStudio.exe (or in Documents\ModView Mini-Studio\shaderfixes).
// Fixed shaders all go into one add-on pk3 in the game folder, zzz_ministudio_shaderfixes.pk3, as
// shaders/zzz_ministudio_fixes.shader: the game reads shader files in reverse name order, so this one is found first.
//

#include "stdafx.h"
#include "includes.h"
#include "model.h"
#include "pk3.h"
#include "shader.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "dlg_template.h"
#include "shader_tools.h"
#include "studio.h"
#include "shaderfix.h"
#include <shlobj.h>
#include <string>
#include <vector>
#include <set>
#include <map>
#include <algorithm>

namespace {

std::string Lower(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string Back(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '/') s[i] = '\\'; return s; }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? f : f.substr(i + 1); }
std::string DirOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? "" : f.substr(0, i); }
std::string NoExt(const std::string &p) { size_t s = p.find_last_of('/'), d = p.find_last_of('.'); return (d != std::string::npos && (s == std::string::npos || d > s)) ? p.substr(0, d) : p; }
std::string Trim(const std::string &s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
std::string ToLF(const std::string &s) { std::string o; for (size_t i = 0; i < s.size(); i++) if (s[i] != '\r') o += s[i]; return o; }

struct Rule_t { std::string base, tmpl; };		// tmpl: the { } block with $TEX for the texture path
struct Fix_t
{
	std::string name, source, file;
	std::set<std::string> surfaces;
	std::vector<Rule_t> rules;
};

std::vector<Fix_t> g_fixes;
bool g_bLoaded = false;

std::string FixDir(void)
{
	char exe[MAX_PATH] = { 0 };
	::GetModuleFileNameA(NULL, exe, MAX_PATH);
	std::string d = DirOf(exe) + "/shaderfixes";
	::CreateDirectoryA(Back(d).c_str(), NULL);
	std::string probe = d + "/.write_test";
	FILE *f = fopen(probe.c_str(), "wb");
	if (f) { fclose(f); remove(probe.c_str()); return d; }
	char docs[MAX_PATH] = { 0 };
	if (SUCCEEDED(::SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, 0, docs)))
	{
		std::string dd = Fwd(docs) + "/ModView Mini-Studio";
		::CreateDirectoryA(Back(dd).c_str(), NULL);
		dd += "/shaderfixes";
		::CreateDirectoryA(Back(dd).c_str(), NULL);
		return dd;
	}
	return d;
}

std::string ReadFileText(const std::string &path)
{
	std::string out; FILE *f = fopen(path.c_str(), "rb"); if (!f) return out;
	char buf[65536]; size_t n; while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n); fclose(f); return out;
}

bool SaveFix(Fix_t &fx)
{
	if (fx.file.empty()) fx.file = FixDir() + "/" + Edit_CleanName(fx.name.c_str()) + ".shaderfix";
	std::string o = "MINISTUDIO SHADERFIX 1\nname=" + fx.name + "\nsource=" + fx.source + "\nsurfaces=";
	bool first = true;
	for (std::set<std::string>::const_iterator it = fx.surfaces.begin(); it != fx.surfaces.end(); ++it) { if (!first) o += ","; o += *it; first = false; }
	o += "\n";
	for (size_t i = 0; i < fx.rules.size(); i++) o += "rule=" + fx.rules[i].base + "\n" + fx.rules[i].tmpl + "\nendrule\n";
	FILE *f = fopen(fx.file.c_str(), "wb"); if (!f) return false;
	bool ok = fwrite(o.data(), 1, o.size(), f) == o.size(); fclose(f); return ok;
}

void LoadFixes(void)
{
	g_fixes.clear(); g_bLoaded = true;
	std::string dir = FixDir();
	WIN32_FIND_DATAA fd;
	HANDLE h = ::FindFirstFileA((dir + "/*.shaderfix").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do
	{
		Fix_t fx; fx.file = dir + "/" + fd.cFileName;
		std::string t = ToLF(ReadFileText(fx.file));
		if (t.compare(0, 22, "MINISTUDIO SHADERFIX 1") != 0) continue;
		size_t p = 0; Rule_t cur; bool in = false;
		while (p < t.size())
		{
			size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
			std::string line = t.substr(p, e - p); p = e + 1;
			if (in)
			{
				if (line == "endrule") { cur.tmpl = Trim(cur.tmpl); fx.rules.push_back(cur); in = false; }
				else cur.tmpl += line + "\n";
				continue;
			}
			if (line.compare(0, 5, "name=") == 0) fx.name = line.substr(5);
			else if (line.compare(0, 7, "source=") == 0) fx.source = line.substr(7);
			else if (line.compare(0, 9, "surfaces=") == 0)
			{
				std::string s = line.substr(9); size_t a = 0;
				while (a < s.size()) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); if (b > a) fx.surfaces.insert(s.substr(a, b - a)); a = b + 1; }
			}
			else if (line.compare(0, 5, "rule=") == 0) { cur = Rule_t(); cur.base = Lower(line.substr(5)); in = true; }
		}
		if (!fx.name.empty() && !fx.rules.empty()) g_fixes.push_back(fx);
	} while (::FindNextFileA(h, &fd));
	::FindClose(h);
	std::sort(g_fixes.begin(), g_fixes.end(), [](const Fix_t &a, const Fix_t &b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
}

// shaders of a tidy shader text: name -> { } block
std::vector< std::pair<std::string, std::string> > SplitShaders(const std::string &tidy)
{
	std::vector< std::pair<std::string, std::string> > out;
	size_t p = 0;
	while (p < tidy.size())
	{
		size_t e = tidy.find('\n', p); if (e == std::string::npos) e = tidy.size();
		std::string line = tidy.substr(p, e - p);
		if (!line.empty() && line[0] != '\t' && line[0] != '{' && line[0] != '}' && line.compare(0, 2, "//") != 0)
		{
			size_t open = tidy.find("\n{\n", e), close = tidy.find("\n}\n", open == std::string::npos ? e : open);
			if (open == std::string::npos || close == std::string::npos) break;
			out.push_back(std::make_pair(line, tidy.substr(open + 1, close - open + 1)));
			p = close + 3; continue;
		}
		p = e + 1;
	}
	return out;
}

// whole-word, case-insensitive replace of a path (with or without an extension right after it)
std::string ReplacePath(const std::string &text, const std::string &path, const std::string &with)
{
	std::string low = Lower(Fwd(text)), key = Lower(Fwd(path)), out;
	size_t i = 0;
	while (i < text.size())
	{
		if (low.compare(i, key.size(), key) == 0 && (i == 0 || isspace((unsigned char)low[i-1])))
		{
			size_t j = i + key.size();
			if (j < low.size() && low[j] == '.') { size_t k = j + 1; while (k < low.size() && isalnum((unsigned char)low[k])) k++; j = k; }
			if (j >= low.size() || isspace((unsigned char)low[j])) { out += with; i = j; continue; }
		}
		out += text[i++];
	}
	return out;
}

// the rule for a texture: its file name is the rule's name, or the rule's name + "_..." (longest rule wins)
const Rule_t *FindRule(const Fix_t &fx, const std::string &texPath)
{
	std::string base = Lower(NameOf(NoExt(Fwd(texPath))));
	const Rule_t *best = NULL;
	for (size_t i = 0; i < fx.rules.size(); i++)
	{
		const std::string &r = fx.rules[i].base;
		if (base == r || (base.size() > r.size() + 1 && base.compare(0, r.size(), r) == 0 && base[r.size()] == '_'))
			if (!best || r.size() > best->base.size()) best = &fx.rules[i];
	}
	return best;
}

bool MeshMatches(const Fix_t &fx, const std::set<std::string> &surfaces)
{
	if (fx.surfaces.empty()) return true;
	int shared = 0;
	for (std::set<std::string>::const_iterator it = fx.surfaces.begin(); it != fx.surfaces.end(); ++it) if (surfaces.count(*it)) shared++;
	return shared * 100 >= (int)fx.surfaces.size() * 70;
}

std::string Instantiate(const Rule_t &r, const std::string &shaderName)
{
	std::string o, t = r.tmpl; size_t i = 0;
	while (i < t.size()) { if (t.compare(i, 4, "$TEX") == 0) { o += shaderName; i += 4; } else o += t[i++]; }
	return o;
}

// skin text -> (surface, look) lines; a lone first line (a name tag) and other comma-less lines are skipped
std::vector< std::pair<std::string, std::string> > SkinLines(const std::string &text)
{
	std::vector< std::pair<std::string, std::string> > out;
	std::string t = ToLF(text); size_t p = 0;
	while (p < t.size())
	{
		size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
		std::string line = t.substr(p, e - p); p = e + 1;
		size_t cpos = line.find("//"); if (cpos != std::string::npos) line = line.substr(0, cpos);
		size_t c = line.find(','); if (c == std::string::npos) continue;
		std::string s = Lower(Trim(line.substr(0, c))), l = Trim(line.substr(c + 1));
		if (!s.empty() && !l.empty()) out.push_back(std::make_pair(s, l));
	}
	return out;
}

bool ReadGame(const std::string &rel, std::string &out)
{
	void *buf = NULL; int len = ri.FS_ReadFile(rel.c_str(), &buf);
	if (!buf || len < 0) return false;
	out.assign((const char *)buf, len); ri.FS_FreeFile(buf); return true;
}

// every skin the game can see, by model folder (lower case) -> skin paths
std::map<std::string, std::vector<std::string> > SkinsByModel(void)
{
	std::map<std::string, std::vector<std::string> > out;
	std::set<std::string> seen;
	std::vector< std::pair<std::string, std::string> > list;
	Pk3_ListEntries(".skin", list);
	for (size_t i = 0; i < list.size(); i++)
	{
		std::string l = Lower(Fwd(list[i].first));
		if (l.compare(0, 15, "models/players/") != 0 || std::count(l.begin(), l.end(), '/') != 3 || seen.count(l)) continue;
		seen.insert(l); out[DirOf(l)].push_back(l);
	}
	std::string base = Edit_BaseFolder() + "models/players/";
	WIN32_FIND_DATAA fd;
	HANDLE h = ::FindFirstFileA((base + "*").c_str(), &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
			WIN32_FIND_DATAA f2;
			HANDLE h2 = ::FindFirstFileA((base + fd.cFileName + "/*.skin").c_str(), &f2);
			if (h2 == INVALID_HANDLE_VALUE) continue;
			do { std::string l = Lower(std::string("models/players/") + fd.cFileName + "/" + f2.cFileName); if (!seen.count(l)) { seen.insert(l); out[DirOf(l)].push_back(l); } } while (::FindNextFileA(h2, &f2));
			::FindClose(h2);
		} while (::FindNextFileA(h, &fd));
		::FindClose(h);
	}
	return out;
}

// ---------------------------------------------------------------------------------------------- the tab

#define IDX_FIXES	1800
#define IDX_ADD		1801
#define IDX_DEL		1802
#define IDX_INFO	1803
#define IDX_FIND	1804
#define IDX_MODELS	1805
#define IDX_DIFF	1806
#define IDX_APPLY	1807
#define IDX_HINT	1808

struct Need_t { std::string model, shader, reason; const Rule_t *rule; };

class CFixDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::map<std::string, std::vector<Need_t> > m_need;		// model folder -> textures that want the fix
	std::vector<std::string> m_models;

	int Cur() { return ((CListBox *)GetDlgItem(IDX_FIXES))->GetCurSel(); }
	CListCtrl *Models() { return (CListCtrl *)GetDlgItem(IDX_MODELS); }
	void Hint(const std::string &s) { SetDlgItemText(IDX_HINT, s.c_str()); }

	void FillFixes()
	{
		CListBox *lb = (CListBox *)GetDlgItem(IDX_FIXES);
		lb->ResetContent();
		for (size_t i = 0; i < g_fixes.size(); i++) lb->AddString(g_fixes[i].name.c_str());
		if (!g_fixes.empty()) lb->SetCurSel(0);
		OnFixSel();
	}
	afx_msg void OnFixSel()
	{
		int i = Cur();
		Models()->DeleteAllItems(); m_need.clear(); m_models.clear();
		GetDlgItem(IDX_APPLY)->EnableWindow(FALSE);
		if (i < 0 || i >= (int)g_fixes.size()) { SetDlgItemText(IDX_INFO, "No fixes yet: Add one from a shader file you trust (for example the .shader of a mod whose sleeves and capes show right)."); return; }
		const Fix_t &fx = g_fixes[i];
		CString t; t.Format("%s: %d texture rules, learned from %s, for a mesh of %d surfaces.", fx.name.c_str(), (int)fx.rules.size(), fx.source.c_str(), (int)fx.surfaces.size());
		SetDlgItemText(IDX_INFO, t);
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		CListCtrl *l = Models();
		l->SetExtendedStyle(l->GetExtendedStyle() | LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
		l->InsertColumn(0, "Model", LVCFMT_LEFT, 150);
		l->InsertColumn(1, "Textures to fix", LVCFMT_LEFT, 90);
		l->InsertColumn(2, "Why", LVCFMT_LEFT, 260);
		if (!g_bLoaded) LoadFixes();
		FillFixes();
		Hint("A fix is learned from a good shader file and applied to every model on the same mesh. Pick a fix, find the models "
			 "that need it, tick them, and Fix: the shaders go into zzz_ministudio_shaderfixes.pk3 in the game folder.");
		CAutoLayout::Growers_t g; g.push_back(std::make_pair((UINT)IDX_MODELS, 1.0f));
		if (!m_lay.Finish(this, "Dlg_ShaderFix", g)) CenterWindow(GetParent());
		return TRUE;
	}

	afx_msg void OnAdd()
	{
		CFileDialog fd(TRUE, "pk3", NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST, "pk3 or shader files (*.pk3;*.shader)|*.pk3;*.shader||", this);
		std::string start = Back(Edit_BaseFolder());
		fd.m_ofn.lpstrInitialDir = start.c_str();
		fd.m_ofn.lpstrTitle = "Learn a shader fix from which pk3 (or .shader file)?";
		if (fd.DoModal() != IDOK) return;
		std::string src = Fwd((LPCSTR)fd.GetPathName());
		FileBundle_t files;
		if (Lower(src).size() > 7 && Lower(src).substr(Lower(src).size() - 7) == ".shader") files.push_back(std::make_pair("shaders/" + NameOf(src), ReadFileText(src)));
		else if (Pk3_ExtractAll(src.c_str(), files) < 0) { AfxMessageBox("Could not read that pk3."); return; }

		// which shader file
		std::vector<std::string> shaderFiles;
		for (size_t i = 0; i < files.size(); i++) if (Lower(files[i].first).size() > 7 && Lower(files[i].first).substr(Lower(files[i].first).size() - 7) == ".shader") shaderFiles.push_back(files[i].first);
		if (shaderFiles.empty()) { AfxMessageBox("No .shader file in it."); return; }
		std::string pick = shaderFiles[0];
		if (shaderFiles.size() > 1 && !PickFromList(this, "Which shader file is the good one?", shaderFiles, "", pick)) return;
		std::string text;
		for (size_t i = 0; i < files.size(); i++) if (files[i].first == pick) text = files[i].second;

		Fix_t fx;
		ShaderCheck_t c = Shader_Check(ToLF(text), [](const std::string &) { return true; });
		std::vector< std::pair<std::string, std::string> > sh = SplitShaders(c.text);
		std::string folder;
		for (size_t i = 0; i < sh.size(); i++)
		{
			std::string name = Fwd(sh[i].first), base = Lower(NameOf(NoExt(name)));
			if (base.empty()) continue;
			if (folder.empty() && Lower(name).compare(0, 15, "models/players/") == 0) folder = Lower(DirOf(name));
			Rule_t r; r.base = base; r.tmpl = ReplacePath(sh[i].second, NoExt(name), "$TEX");
			bool dup = false; for (size_t k = 0; k < fx.rules.size(); k++) if (fx.rules[k].base == base) dup = true;
			if (!dup) fx.rules.push_back(r);
		}
		if (fx.rules.empty()) { AfxMessageBox("No shaders found in that file."); return; }
		// the mesh: the surfaces its model's skins name (from the same pk3)
		for (size_t i = 0; i < files.size(); i++)
		{
			std::string l = Lower(Fwd(files[i].first));
			if (!folder.empty() && DirOf(l) == folder && l.size() > 5 && l.substr(l.size() - 5) == ".skin")
			{
				std::vector< std::pair<std::string, std::string> > lines = SkinLines(files[i].second);
				for (size_t k = 0; k < lines.size(); k++) fx.surfaces.insert(lines[k].first);
			}
		}
		CString name = (NameOf(folder) + " shader fix").c_str();
		if (!PromptText(this, "New shader fix", "Name for this fix:", name)) return;
		fx.name = Trim((LPCSTR)name); if (fx.name.empty()) return;
		fx.source = NameOf(src) + " " + pick;
		if (!SaveFix(fx)) { AfxMessageBox("Could not save the fix file."); return; }
		LoadFixes(); FillFixes();
		for (size_t i = 0; i < g_fixes.size(); i++) if (g_fixes[i].name == fx.name) { ((CListBox *)GetDlgItem(IDX_FIXES))->SetCurSel((int)i); OnFixSel(); }
		Hint("Learned " + std::to_string((long long)fx.rules.size()) + " texture rules" + (fx.surfaces.empty() ? " (no skins found next to it, so it matches models by texture names only)." : "."));
	}
	afx_msg void OnDel()
	{
		int i = Cur(); if (i < 0) return;
		if (AfxMessageBox(("Delete the fix '" + g_fixes[i].name + "'? (Shaders it already wrote stay.)").c_str(), MB_YESNO | MB_ICONQUESTION) != IDYES) return;
		remove(g_fixes[i].file.c_str()); LoadFixes(); FillFixes();
	}

	afx_msg void OnFind()
	{
		int fi = Cur(); if (fi < 0) return;
		const Fix_t &fx = g_fixes[fi];
		bool bDiff = IsDlgButtonChecked(IDX_DIFF) != 0;
		CWaitCursor wait;
		m_need.clear(); m_models.clear();
		std::map<std::string, std::vector<std::string> > models = SkinsByModel();
		for (std::map<std::string, std::vector<std::string> >::const_iterator m = models.begin(); m != models.end(); ++m)
		{
			std::set<std::string> surfs; std::vector< std::pair<std::string, std::string> > looks;
			for (size_t k = 0; k < m->second.size(); k++)
			{
				std::string text; if (!ReadGame(m->second[k], text)) continue;
				std::vector< std::pair<std::string, std::string> > lines = SkinLines(text);
				for (size_t q = 0; q < lines.size(); q++) { surfs.insert(lines[q].first); looks.push_back(lines[q]); }
			}
			if (!MeshMatches(fx, surfs)) continue;
			std::set<std::string> done;
			for (size_t q = 0; q < looks.size(); q++)
			{
				std::string look = Lower(Fwd(looks[q].second));
				if (look == "*off" || look.empty()) continue;
				std::string sname = NoExt(look);
				if (done.count(sname)) continue;
				done.insert(sname);
				const Rule_t *r = FindRule(fx, sname);
				if (!r) continue;
				std::string block, want = Instantiate(*r, sname);
				std::string reason;
				if (!Shader_GetBlockText(sname.c_str(), block)) reason = "no shader";
				else
				{
					std::string mine = Shader_Check(sname + "\n" + ToLF(block), [](const std::string &) { return true; }).text;
					std::string theirs = Shader_Check(sname + "\n" + want, [](const std::string &) { return true; }).text;
					if (Lower(mine) == Lower(theirs)) continue;
					if (!bDiff) continue;
					reason = "different shader";
				}
				Need_t n; n.model = m->first; n.shader = sname; n.reason = reason; n.rule = r;
				m_need[m->first].push_back(n);
			}
			if (m_need.count(m->first)) m_models.push_back(m->first);
		}
		CListCtrl *l = Models(); l->DeleteAllItems();
		for (size_t i = 0; i < m_models.size(); i++)
		{
			const std::vector<Need_t> &v = m_need[m_models[i]];
			int none = 0, diff = 0; for (size_t k = 0; k < v.size(); k++) (v[k].reason == "no shader" ? none : diff)++;
			int row = l->InsertItem((int)i, NameOf(m_models[i]).c_str());
			l->SetItemText(row, 1, std::to_string((long long)v.size()).c_str());
			std::string why = none ? std::to_string((long long)none) + " without a shader (sleeves, capes ... can vanish)" : "";
			if (diff) why += std::string(why.empty() ? "" : ", ") + std::to_string((long long)diff) + " with a different shader";
			l->SetItemText(row, 2, why.c_str());
			l->SetCheck(row, TRUE);
		}
		GetDlgItem(IDX_APPLY)->EnableWindow(!m_models.empty());
		Hint(m_models.empty() ? "No model on this mesh needs it: every texture it covers already has the fix's shader."
							  : std::to_string((long long)m_models.size()) + " model(s) need it. Untick any you want to leave alone, then Fix.");
	}

	afx_msg void OnApply()
	{
		std::vector<Need_t> todo;
		CListCtrl *l = Models();
		for (int i = 0; i < l->GetItemCount() && i < (int)m_models.size(); i++)
			if (l->GetCheck(i)) { const std::vector<Need_t> &v = m_need[m_models[i]]; todo.insert(todo.end(), v.begin(), v.end()); }
		if (todo.empty()) { Hint("Tick at least one model."); return; }
		int added = 0, replaced = 0;
		std::string err;
		if (!ShaderFix_WriteAddon(todo.size(), [&](size_t k, std::string &name, std::string &block) { name = todo[k].shader; block = Instantiate(*todo[k].rule, todo[k].shader); }, added, replaced, err))
		{ AfxMessageBox(err.c_str(), MB_ICONWARNING); return; }
		CString t; t.Format("Wrote %d shader(s) (%d new, %d updated) into zzz_ministudio_shaderfixes.pk3 in the game folder.\n\n"
							"It only adds shaders; your pk3s are unchanged. Delete that pk3 to undo.", added + replaced, added, replaced);
		AfxMessageBox(t, MB_ICONINFORMATION);
		OnFind();
	}

	virtual void OnCancel() { m_lay.SaveRect(this); DestroyWindow(); }
	virtual void OnOK() {}
	virtual void PostNcDestroy();
	DECLARE_MESSAGE_MAP()
};

CFixDlg *g_pFix = NULL;
void CFixDlg::PostNcDestroy() { if (g_pFix == this) g_pFix = NULL; delete this; }

BEGIN_MESSAGE_MAP(CFixDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_LBN_SELCHANGE(IDX_FIXES, OnFixSel)
	ON_BN_CLICKED(IDX_ADD, OnAdd)
	ON_BN_CLICKED(IDX_DEL, OnDel)
	ON_BN_CLICKED(IDX_FIND, OnFind)
	ON_BN_CLICKED(IDX_APPLY, OnApply)
END_MESSAGE_MAP()

}	// anonymous namespace


// ---------------------------------------------------------------------------------------------- public

bool ShaderFix_WriteAddon(size_t count, const std::function<void(size_t, std::string &, std::string &)> &get, int &added, int &replaced, std::string &err)
{
	added = replaced = 0;
	std::string path = Edit_BaseFolder() + "zzz_ministudio_shaderfixes.pk3";
	const std::string inner = "shaders/zzz_ministudio_fixes.shader";
	FileBundle_t files;
	std::vector< std::pair<std::string, std::string> > shaders;		// what the add-on has already
	if (::GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES)
	{
		if (Pk3_ExtractAll(path.c_str(), files) < 0) { err = "Could not read " + Back(path) + "."; return false; }
		for (size_t i = 0; i < files.size(); i++)
			if (Lower(files[i].first) == inner) shaders = SplitShaders(Shader_Check(ToLF(files[i].second), [](const std::string &) { return true; }).text);
	}
	for (size_t k = 0; k < count; k++)
	{
		std::string name, block; get(k, name, block);
		bool found = false;
		for (size_t i = 0; i < shaders.size() && !found; i++) if (Lower(shaders[i].first) == Lower(name)) { shaders[i].second = block; found = true; replaced++; }
		if (!found) { shaders.push_back(std::make_pair(name, block)); added++; }
	}
	std::string text = "// Shaders written by ModView Mini-Studio's shader fixes. Delete zzz_ministudio_shaderfixes.pk3 to undo them.\n\n";
	for (size_t i = 0; i < shaders.size(); i++) text += shaders[i].first + "\n" + shaders[i].second + "\n\n";
	bool had = false;
	for (size_t i = 0; i < files.size(); i++) if (Lower(files[i].first) == inner) { files[i].second = text; had = true; }
	if (!had) files.push_back(std::make_pair(inner, text));
	bool bMounted = Pk3_IsMountedFile(path.c_str());
	if (!Zip_WriteFiles(path.c_str(), files, err)) return false;
	if (bMounted) Pk3_RenameMounted(path.c_str(), path.c_str()); else Pk3Target_Written(path.c_str());
	extern void KillAllShaderFiles(void);		// shader.cpp: read the shader files again, the new ones included
	KillAllShaderFiles();
	ModelList_ForceRedraw();
	return true;
}

// for exports: the fix's shader for a texture of the model on screen, if a fix for this mesh covers it
bool ShaderFix_BlockFor(const std::string &texNoExt, const std::string &shaderName, std::string &block)
{
	if (!g_bLoaded) LoadFixes();
	std::set<std::string> surfs;
	const std::vector<RecolorSurface_t> &rs = Recolor_Surfaces();
	for (size_t i = 0; i < rs.size(); i++) surfs.insert(Lower(rs[i].name));
	for (size_t f = 0; f < g_fixes.size(); f++)
	{
		if (!MeshMatches(g_fixes[f], surfs)) continue;
		const Rule_t *r = FindRule(g_fixes[f], texNoExt);
		if (r) { block = Instantiate(*r, shaderName); return true; }
	}
	return false;
}

void ShaderFix_Show(CWnd *pParent)
{
	if (g_pFix) { g_pFix->ShowWindow(SW_SHOW); Studio_Adopt(g_pFix, "Shader fixes"); return; }
	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Shader fixes", 360, 280, DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME);
	t.Add(C | SS_LEFT | SS_SUNKEN, 8, 6, 344, 30, IDX_HINT, CDlgTemplate::STATIC, L"");
	t.Add(C | SS_LEFT, 8, 42, 200, 10, 0xFFFF, CDlgTemplate::STATIC, L"Fixes:");
	t.Add(C | T | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 8, 54, 260, 50, IDX_FIXES, CDlgTemplate::LISTBOX, L"");
	t.Add(C | T | BS_PUSHBUTTON, 274, 54, 78, 14, IDX_ADD, CDlgTemplate::BUTTON, L"Add from shader...");
	t.Add(C | T | BS_PUSHBUTTON, 274, 72, 78, 14, IDX_DEL, CDlgTemplate::BUTTON, L"Delete");
	t.Add(C | SS_LEFT, 8, 108, 344, 20, IDX_INFO, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_PUSHBUTTON, 8, 130, 120, 14, IDX_FIND, CDlgTemplate::BUTTON, L"Find models that need it");
	t.Add(C | T | BS_AUTOCHECKBOX, 136, 131, 216, 12, IDX_DIFF, CDlgTemplate::BUTTON, L"also ones whose shader differs (not just missing)");
	t.AddCls(C | T | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS, 8, 150, 344, 104, IDX_MODELS, L"SysListView32");
	t.Add(C | T | BS_PUSHBUTTON, 232, 260, 120, 14, IDX_APPLY, CDlgTemplate::BUTTON, L"Fix the ticked models");
	t.Add(C | T | BS_PUSHBUTTON, 8, 260, 50, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Close");
	CFixDlg *p = new CFixDlg;
	if (!p->CreateIndirect(t.Get(), pParent)) { delete p; return; }
	g_pFix = p;
	p->ShowWindow(SW_SHOW);
	Studio_Adopt(p, "Shader fixes");
}
