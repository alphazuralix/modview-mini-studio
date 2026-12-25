// Filename:-	pk3merge.cpp
//
// Studio > Merge pk3s: puts several pk3s (recolors of one character, skin packs ...) into one, without anything
// overwriting anything else.
//
//   - The first pk3 in the list keeps its names. A later file with the same name and the same contents is kept once.
//   - A later file with the same name but different contents is renamed by a pattern ({name}_{n} by default), and
//     that pk3's own skins and shaders are rewritten to point at the new name, so it still looks as it did.
//     A skin and its menu picture are renamed together (model_x.skin + icon_x.jpg), and so is its layers file.
//   - A shader name defined differently in two pk3s (the game would use only one of them) is renamed in the later one.
//   - Files the game finds by a fixed name (model.glm, animation.cfg, sounds ...) can't be renamed: the first one is
//     kept and the report says which were left out.
//   - The result is written like every pk3 Mini-Studio writes (folder entries, menu pictures), and the merged pk3s
//     can be moved to GameData\ministudio_backups so the game doesn't load everything twice.
//

#include "stdafx.h"
#include "includes.h"
#include "ui_layout.h"
#include "dlg_template.h"
#include "pk3.h"
#include "edit_common.h"
#include <string>
#include <vector>
#include <map>
#include <set>
#include <algorithm>

namespace {

#define IDM_LIST	3301
#define IDM_ADD		3302
#define IDM_REMOVE	3303
#define IDM_UP		3304
#define IDM_DOWN	3305
#define IDM_PAT		3306
#define IDM_OUT		3307
#define IDM_BROWSE	3308
#define IDM_MOVE	3309
#define IDM_HINT	3310
#define IDM_LISTL	3311
#define IDM_PATL	3312
#define IDM_PATH	3313
#define IDM_OUTL	3314

std::string Low(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string Back(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '/') s[i] = '\\'; return s; }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t n = f.find_last_of('/'); return n == std::string::npos ? f : f.substr(n + 1); }
std::string DirOf(const std::string &p) { std::string f = Fwd(p); size_t n = f.find_last_of('/'); return n == std::string::npos ? "" : f.substr(0, n); }
std::string StemOf(const std::string &p) { std::string n = NameOf(p); size_t d = n.find_last_of('.'); return d == std::string::npos ? n : n.substr(0, d); }
std::string ExtOf(const std::string &p) { std::string n = NameOf(p); size_t d = n.find_last_of('.'); return d == std::string::npos ? "" : Low(n.substr(d)); }
bool Exists(const std::string &p) { return ::GetFileAttributesA(Back(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool IsWordChar(char c) { return isalnum((unsigned char)c) || c == '_'; }

bool IsImage(const std::string &ext) { return ext == ".tga" || ext == ".jpg" || ext == ".jpeg" || ext == ".png"; }
// text files whose texture / shader references get rewritten when something they point at is renamed
bool IsRefText(const std::string &ext) { return ext == ".skin" || ext == ".shader" || ext == ".npc" || ext == ".sab" || ext == ".veh" || ext == ".mvrecolor"; }
// what can get a new name without breaking anything: pictures (referenced by path), skins, shader files, layer files
bool IsRenameable(const std::string &lowPath)
{
	std::string ext = ExtOf(lowPath);
	return IsImage(ext) || ext == ".skin" || ext == ".shader" || ext == ".mvrecolor";
}

// the pattern with {name}, {pk3} and {n} filled in
std::string ApplyPattern(const std::string &pat, const std::string &name, const std::string &pk3, int n)
{
	std::string out, p = pat.empty() ? "{name}_{n}" : pat;
	for (size_t i = 0; i < p.size(); )
	{
		if (p.compare(i, 6, "{name}") == 0) { out += name; i += 6; }
		else if (p.compare(i, 5, "{pk3}") == 0) { out += pk3; i += 5; }
		else if (p.compare(i, 3, "{n}") == 0) { out += std::to_string((long long)n); i += 3; }
		else out += p[i++];
	}
	if (p.find("{n}") == std::string::npos && n > 2) out += "_" + std::to_string((long long)n);	// still taken: number it
	return out;
}

// pk3 file name as a name part: letters, digits and _ only
std::string CleanStem(const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size(); i++) { char c = (char)tolower((unsigned char)s[i]); o += (isalnum((unsigned char)c) || c == '_') ? c : '_'; }
	return o;
}

// top-level shader names in a .shader file with their { } text (comments left out)
std::vector< std::pair<std::string, std::string> > ShaderBlocks(const std::string &t)
{
	std::vector< std::pair<std::string, std::string> > out;
	std::string name;
	size_t i = 0, n = t.size();
	while (i < n)
	{
		if (t.compare(i, 2, "//") == 0) { while (i < n && t[i] != '\n') i++; continue; }
		if (t.compare(i, 2, "/*") == 0) { size_t e = t.find("*/", i + 2); i = e == std::string::npos ? n : e + 2; continue; }
		char c = t[i];
		if (isspace((unsigned char)c)) { i++; continue; }
		if (c == '{')
		{
			size_t s = i; int d = 0;
			for (; i < n; i++) { if (t[i] == '{') d++; else if (t[i] == '}' && --d == 0) { i++; break; } }
			if (!name.empty()) out.push_back(std::make_pair(Low(name), t.substr(s, i - s)));
			name.clear();
			continue;
		}
		size_t s = i;
		while (i < n && !isspace((unsigned char)t[i]) && t[i] != '{') i++;
		name = t.substr(s, i - s);
	}
	return out;
}

// every whole-word, case-insensitive occurrence of a key of ren (lower case, forward slashes) replaced by its value
std::string RewriteRefs(const std::string &text, const std::map<std::string, std::string> &ren, int &nChanged)
{
	if (ren.empty()) return text;
	std::string low = Low(Fwd(text)), out;
	out.reserve(text.size());
	for (size_t i = 0; i < text.size(); )
	{
		bool bStart = i == 0 || !(IsWordChar(low[i - 1]) || low[i - 1] == '/' || low[i - 1] == '.');
		bool bDone = false;
		if (bStart)
			for (std::map<std::string, std::string>::const_reverse_iterator it = ren.rbegin(); it != ren.rend(); ++it)	// longest of equal prefixes first
			{
				const std::string &k = it->first;
				if (low.compare(i, k.size(), k) != 0) continue;
				size_t e = i + k.size();
				if (e < low.size() && IsWordChar(low[e])) continue;	// part of a longer name
				out += it->second; i = e; nChanged++; bDone = true;
				break;
			}
		if (!bDone) out += text[i++];
	}
	return out;
}

struct MergeResult_t
{
	FileBundle_t files;
	std::string report;
	int nRenamed = 0, nDup = 0, nLeft = 0;
};

bool MergePk3s(const std::vector<std::string> &srcs, const std::string &pattern, MergeResult_t &res, std::string &err)
{
	std::map<std::string, size_t> taken;				// lower case path -> index in res.files
	std::map<std::string, std::string> shaderTaken;		// lower case shader name -> its { } text
	std::string renLog, leftLog;

	for (size_t s = 0; s < srcs.size(); s++)
	{
		FileBundle_t in;
		if (Pk3_ExtractAll(srcs[s].c_str(), in) < 0) { err = "Could not read " + Back(srcs[s]) + "."; return false; }
		const std::string pk3 = CleanStem(StemOf(srcs[s]));
		std::set<std::string> own;	// this pk3's own paths, lower case
		for (size_t i = 0; i < in.size(); i++) own.insert(Low(Fwd(in[i].first)));

		std::map<std::string, std::string> pathRen;	// lower case old path -> new path (original case)
		std::map<std::string, std::string> refRen;	// lower case old reference (no extension) -> new one
		std::set<std::string> used;					// new names given out for this pk3, lower case
		auto isFree = [&](const std::string &lowPath) { return !taken.count(lowPath) && !own.count(lowPath) && !used.count(lowPath); };
		auto clashes = [&](const std::string &lowPath, const std::string &data) { std::map<std::string, size_t>::iterator t = taken.find(lowPath); return t != taken.end() && res.files[t->second].second != data; };
		auto dataOf = [&](const std::string &lowPath) -> const std::string * { for (size_t i = 0; i < in.size(); i++) if (Low(Fwd(in[i].first)) == lowPath) return &in[i].second; return NULL; };

		// 1. pictures: a different picture under a taken name gets a new name; references to it follow
		for (size_t i = 0; i < in.size(); i++)
		{
			std::string path = Fwd(in[i].first), low = Low(path), ext = ExtOf(low);
			if (!IsImage(ext) || NameOf(low).compare(0, 5, "icon_") == 0 || !clashes(low, in[i].second)) continue;
			std::string dir = DirOf(path), stem = StemOf(path), np;
			for (int n = 2; ; n++) { np = (dir.empty() ? "" : dir + "/") + ApplyPattern(pattern, stem, pk3, n) + ExtOf(path); if (isFree(Low(np))) break; }
			pathRen[low] = np; used.insert(Low(np));
			std::string oldRef = low.substr(0, low.size() - ext.size()), newRef = np.substr(0, np.size() - ext.size());
			refRen[oldRef] = newRef;
		}

		// 2. shader names this pk3 defines differently from one already in: renamed, unless a picture rename covers it.
		// Compared as they will be once step 1's picture renames are in (two pk3s can have the very same text for a
		// shader whose picture only one of them got renamed: they differ after all)
		const std::map<std::string, std::string> picRen(refRen);
		for (size_t i = 0; i < in.size(); i++)
		{
			if (ExtOf(in[i].first) != ".shader") continue;
			std::vector< std::pair<std::string, std::string> > blocks = ShaderBlocks(in[i].second);
			for (size_t b = 0; b < blocks.size(); b++)
			{
				const std::string &nm = blocks[b].first;
				std::map<std::string, std::string>::iterator t = shaderTaken.find(nm);
				int nIgnore = 0;
				if (t == shaderTaken.end() || t->second == RewriteRefs(blocks[b].second, picRen, nIgnore) || refRen.count(nm)) continue;
				std::string dir = DirOf(nm), stem = NameOf(nm), nn;
				for (int n = 2; ; n++) { nn = (dir.empty() ? "" : dir + "/") + ApplyPattern(pattern, stem, pk3, n); if (!shaderTaken.count(Low(nn)) && !refRen.count(Low(nn))) break; }
				refRen[nm] = nn;
			}
		}

		// 3. this pk3's skins, shaders ... rewritten to the new names
		int nRef = 0;
		for (size_t i = 0; i < in.size(); i++)
			if (IsRefText(ExtOf(in[i].first))) in[i].second = RewriteRefs(in[i].second, refRen, nRef);

		// 4. a skin, its menu picture and its layers file get a new name together when any of them clashes
		for (size_t i = 0; i < in.size(); i++)
		{
			std::string path = Fwd(in[i].first), low = Low(path), name = NameOf(low);
			if (ExtOf(low) != ".skin" || name.compare(0, 6, "model_") != 0) continue;
			std::string dir = DirOf(path), lowDir = Low(dir), skin = name.substr(6, name.size() - 11);
			const char *partExt[] = { ".jpg", ".tga", ".png", ".jpeg" };
			std::vector<std::string> members;	// lower case paths of this pk3 that belong to the skin
			members.push_back(low);
			for (int e = 0; e < 4; e++) if (own.count(lowDir + "/icon_" + skin + partExt[e])) members.push_back(lowDir + "/icon_" + skin + partExt[e]);
			if (own.count(lowDir + "/model_" + skin + ".mvrecolor")) members.push_back(lowDir + "/model_" + skin + ".mvrecolor");
			bool bClash = false;
			for (size_t m = 0; m < members.size(); m++) { const std::string *d = dataOf(members[m]); if (d && clashes(members[m], *d)) bClash = true; }
			if (!bClash) continue;
			std::string ns;
			for (int n = 2; ; n++)
			{
				ns = ApplyPattern(pattern, skin, pk3, n);
				bool bFree = isFree(lowDir + "/model_" + Low(ns) + ".skin");
				for (int e = 0; e < 4 && bFree; e++) bFree = isFree(lowDir + "/icon_" + Low(ns) + partExt[e]);
				if (bFree) break;
			}
			for (size_t m = 0; m < members.size(); m++)
			{
				std::string mn = NameOf(members[m]), np;
				if (mn.compare(0, 5, "icon_") == 0) np = dir + "/icon_" + ns + ExtOf(mn);
				else np = dir + "/model_" + ns + ExtOf(mn);
				pathRen[members[m]] = np; used.insert(Low(np));
			}
		}

		// 5. everything else that clashes: renamed if it can be, else the first one stays
		std::string srcLog;
		int nAdd = 0, nDupHere = 0, nRenHere = 0, nLeftHere = 0;
		for (size_t i = 0; i < in.size(); i++)
		{
			std::string path = Fwd(in[i].first), low = Low(path);
			if (path.empty() || path[path.size() - 1] == '/') continue;		// folder entries: the writer makes them
			std::map<std::string, std::string>::iterator r = pathRen.find(low);
			if (r == pathRen.end())
			{
				std::map<std::string, size_t>::iterator t = taken.find(low);
				if (t != taken.end())
				{
					if (res.files[t->second].second == in[i].second) { nDupHere++; continue; }
					if (IsRenameable(low))
					{
						std::string dir = DirOf(path), stem = StemOf(path), np;
						for (int n = 2; ; n++) { np = (dir.empty() ? "" : dir + "/") + ApplyPattern(pattern, stem, pk3, n) + ExtOf(path); if (isFree(Low(np))) break; }
						pathRen[low] = np; used.insert(Low(np));
						r = pathRen.find(low);
					}
					else { leftLog += "  " + path + " (from " + NameOf(srcs[s]) + ")\n"; nLeftHere++; continue; }
				}
			}
			std::string outPath = r == pathRen.end() ? in[i].first : r->second;
			if (r != pathRen.end()) { if (nRenHere < 40) srcLog += "  " + path + "  ->  " + NameOf(r->second) + "\n"; nRenHere++; }
			taken[Low(Fwd(outPath))] = res.files.size();
			res.files.push_back(std::make_pair(outPath, in[i].second));
			nAdd++;
		}
		// the shader names now in, for the next pk3s to compare against
		for (size_t i = 0; i < in.size(); i++)
			if (ExtOf(in[i].first) == ".shader")
			{
				std::vector< std::pair<std::string, std::string> > blocks = ShaderBlocks(in[i].second);
				for (size_t b = 0; b < blocks.size(); b++) if (!shaderTaken.count(blocks[b].first)) shaderTaken[blocks[b].first] = blocks[b].second;
			}
		for (std::map<std::string, std::string>::iterator it = refRen.begin(); it != refRen.end(); ++it)
			if (!pathRen.count(it->first + ".tga") && !pathRen.count(it->first + ".jpg") && !pathRen.count(it->first + ".png") && !pathRen.count(it->first + ".jpeg"))
				srcLog += "  shader " + it->first + "  ->  " + it->second + "\n";

		char sLine[256];
		sprintf(sLine, "%.100s: %d file(s) in, %d already there (same contents, kept once), %d renamed, %d left out\n", NameOf(srcs[s]).c_str(), nAdd, nDupHere, nRenHere, nLeftHere);
		renLog += sLine + srcLog + (nRef ? "  (" + std::to_string((long long)nRef) + " reference(s) in its skins / shaders point at the new names)\n" : "");
		res.nRenamed += nRenHere; res.nDup += nDupHere; res.nLeft += nLeftHere;
	}
	res.report = renLog;
	if (!leftLog.empty())
		res.report += "\nLeft out (the game finds these by their exact name, so they can't be renamed; the first pk3's copy is used):\n" + leftLog;
	return true;
}

// GameData/ministudio_backups/<name> (time stamp added if the name is taken); "" if the folder can't be made
std::string BackupPathFor(const std::string &pk3)
{
	std::string dir = DirOf(DirOf(pk3));
	if (dir.empty()) dir = DirOf(pk3);
	dir += "/ministudio_backups";
	::CreateDirectoryA(Back(dir).c_str(), NULL);
	if (!Exists(dir)) return "";
	std::string target = dir + "/" + NameOf(pk3);
	if (Exists(target))
	{
		SYSTEMTIME st; ::GetLocalTime(&st);
		char sTime[32]; sprintf(sTime, "_%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
		target = dir + "/" + StemOf(pk3) + sTime + ".pk3";
	}
	return target;
}

class CMergeDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	bool m_bOutEdited = false;
	std::vector<std::string> m_paths;	// full paths, in list order (the list shows "name.pk3   (folder)")

	CString Text(int id) { CString s; GetDlgItemText(id, s); s.Trim(); return s; }
	CListBox *List() { return (CListBox *)GetDlgItem(IDM_LIST); }
	std::vector<std::string> Sources()
	{
		return m_paths;
	}
	void Refresh()
	{
		std::vector<std::string> v = Sources();
		if (!m_bOutEdited && !v.empty()) SetDlgItemText(IDM_OUT, Back(DirOf(v[0]) + "/" + StemOf(v[0]) + "_merged.pk3").c_str());
		int sel = List()->GetCurSel();
		GetDlgItem(IDM_REMOVE)->EnableWindow(sel >= 0);
		GetDlgItem(IDM_UP)->EnableWindow(sel > 0);
		GetDlgItem(IDM_DOWN)->EnableWindow(sel >= 0 && sel < List()->GetCount() - 1);
		GetDlgItem(IDOK)->EnableWindow(v.size() >= 2);
		SetDlgItemText(IDM_HINT, v.size() < 2 ? "Add two or more pk3s. The first in the list keeps its names; later ones get renamed where a name is taken by something different."
											  : "Files with the same name and contents are kept once. A different file under a taken name gets a new name from the pattern, and its pk3's skins and shaders are changed to match, so every skin still looks as before.");
	}
	static std::string Label(const std::string &f) { return NameOf(f) + "     (" + Back(DirOf(f)) + ")"; }
	void AddPath(const std::string &p)
	{
		std::string f = Fwd(p);
		for (size_t i = 0; i < m_paths.size(); i++) if (Low(m_paths[i]) == Low(f)) return;
		m_paths.push_back(f);
		List()->AddString(Label(f).c_str());
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		SetDlgItemText(IDM_PAT, "{name}_{n}");
		CheckDlgButton(IDM_MOVE, BST_CHECKED);
		std::string cur = Pk3Out_ModelSource();
		if (!cur.empty()) AddPath(cur);
		Refresh();
		CAutoLayout::Growers_t g;
		g.push_back(std::make_pair((UINT)IDM_LIST, 1.0f));
		if (!m_lay.Finish(this, "Dlg_MergePk3", g)) CenterWindow(GetParent());
		return TRUE;
	}

	afx_msg void OnAdd()
	{
		CFileDialog dlg(TRUE, "pk3", NULL, OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER, "pk3 files (*.pk3)|*.pk3||", this);
		std::vector<char> buf(64 * 1024, 0);
		dlg.m_ofn.lpstrFile = &buf[0]; dlg.m_ofn.nMaxFile = (DWORD)buf.size();
		std::string dir = Back(Edit_BaseFolder());
		dlg.m_ofn.lpstrInitialDir = dir.c_str();
		if (dlg.DoModal() != IDOK) return;
		POSITION pos = dlg.GetStartPosition();
		while (pos) AddPath((LPCSTR)dlg.GetNextPathName(pos));
		Refresh();
	}
	afx_msg void OnRemove() { int i = List()->GetCurSel(); if (i >= 0) { List()->DeleteString(i); m_paths.erase(m_paths.begin() + i); List()->SetCurSel(min(i, List()->GetCount() - 1)); } Refresh(); }
	void Move(int d)
	{
		int i = List()->GetCurSel(), j = i + d;
		if (i < 0 || j < 0 || j >= List()->GetCount()) return;
		std::swap(m_paths[i], m_paths[j]);
		List()->DeleteString(i); List()->InsertString(j, Label(m_paths[j]).c_str()); List()->SetCurSel(j);
		Refresh();
	}
	afx_msg void OnUp() { Move(-1); }
	afx_msg void OnDown() { Move(1); }
	afx_msg void OnSel() { Refresh(); }
	afx_msg void OnOutChange() { if (GetFocus() == GetDlgItem(IDM_OUT)) m_bOutEdited = true; }
	afx_msg void OnBrowse()
	{
		CString cur = Text(IDM_OUT);
		CFileDialog dlg(FALSE, "pk3", NameOf((LPCSTR)cur).c_str(), OFN_HIDEREADONLY, "pk3 files (*.pk3)|*.pk3||", this);
		std::string dir = Back(DirOf((LPCSTR)cur));
		dlg.m_ofn.lpstrInitialDir = dir.c_str();
		if (dlg.DoModal() == IDOK) { SetDlgItemText(IDM_OUT, dlg.GetPathName()); m_bOutEdited = true; }
	}

	virtual void OnOK()
	{
		std::vector<std::string> v = Sources();
		if (v.size() < 2) return;
		std::string out = Fwd((LPCSTR)Text(IDM_OUT)), why;
		if (out.empty()) { AfxMessageBox("Pick where to save the merged pk3."); return; }
		if (Low(out).size() < 4 || Low(out).substr(Low(out).size() - 4) != ".pk3") out += ".pk3";
		for (size_t i = 0; i < v.size(); i++) if (Low(v[i]) == Low(out)) { AfxMessageBox("Save the merged pk3 under a new name, not as one of the pk3s being merged."); return; }
		if (Low(NameOf(out)).compare(0, 6, "assets") == 0) { AfxMessageBox("That name belongs to the game's own archives."); return; }
		if (!Pk3Target_IsAllowed(out.c_str(), why)) { AfxMessageBox(why.c_str()); return; }

		std::string pattern = (LPCSTR)Text(IDM_PAT);
		if (pattern.find("{name}") == std::string::npos) { AfxMessageBox("The rename pattern needs {name} in it (the file's own name)."); return; }
		for (size_t i = 0; i < pattern.size(); i++)
			if (!(isalnum((unsigned char)pattern[i]) || strchr("_-{}", pattern[i]))) { AfxMessageBox("The rename pattern can only have letters, digits, _ and -, plus {name}, {pk3} and {n}."); return; }

		MergeResult_t res;
		std::string err;
		{
			CWaitCursor wait;
			if (!MergePk3s(v, pattern, res, err)) { AfxMessageBox(err.c_str(), MB_ICONWARNING); return; }
		}
		bool bMove = IsDlgButtonChecked(IDM_MOVE) != 0;
		std::string q = "Merge " + std::to_string((long long)v.size()) + " pk3s into " + Back(out) + "?\n\n" + res.report;
		if (Exists(out)) q += "\n" + NameOf(out) + " already exists and will be replaced.";
		if (bMove) q += "\nAfterwards the merged pk3s are moved to GameData\\ministudio_backups.";
		if (q.size() > 3500) q = q.substr(0, 3500) + "\n...";
		if (AfxMessageBox(q.c_str(), MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;

		{
			CWaitCursor wait;
			if (!Zip_WriteFiles(out.c_str(), res.files, err)) { AfxMessageBox((err + "\n\nNothing was changed.").c_str(), MB_ICONWARNING); return; }
			Pk3Target_Written(out.c_str());
		}
		std::string moved;
		if (bMove)
			for (size_t i = 0; i < v.size(); i++)
			{
				std::string bk = BackupPathFor(v[i]);
				if (!bk.empty() && ::MoveFileExA(Back(v[i]).c_str(), Back(bk).c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH))
				{
					if (Pk3_IsMountedFile(v[i].c_str())) Pk3_RenameMounted(v[i].c_str(), out.c_str());
					moved += "  " + NameOf(v[i]) + "\n";
				}
				else moved += "  " + NameOf(v[i]) + " could NOT be moved: remove it from the game folder yourself\n";
			}
		Pk3_Rescan();
		std::string rep = "Saved " + Back(out) + " (" + std::to_string((long long)res.files.size()) + " files).\n\n" + res.report;
		if (!moved.empty()) rep += "\nMoved to GameData\\ministudio_backups:\n" + moved;
		if (!MenuIcons_LastReport().empty()) rep += "\n" + MenuIcons_LastReport();
		if (rep.size() > 3500) rep = rep.substr(0, 3500) + "\n...";
		AfxMessageBox(rep.c_str(), MB_ICONINFORMATION);
		CDialog::OnOK();
	}

	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CMergeDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_BN_CLICKED(IDM_ADD, OnAdd)
	ON_BN_CLICKED(IDM_REMOVE, OnRemove)
	ON_BN_CLICKED(IDM_UP, OnUp)
	ON_BN_CLICKED(IDM_DOWN, OnDown)
	ON_BN_CLICKED(IDM_BROWSE, OnBrowse)
	ON_LBN_SELCHANGE(IDM_LIST, OnSel)
	ON_EN_CHANGE(IDM_OUT, OnOutChange)
END_MESSAGE_MAP()

}	// anonymous namespace


void Pk3Merge_Show(CWnd *pParent)
{
	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Merge pk3s", 340, 236);
	t.Add(C | SS_LEFT, 8, 8, 260, 10, IDM_LISTL, CDlgTemplate::STATIC, L"pk3s to merge, in order (the first one keeps its names):");
	t.Add(C | T | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 8, 20, 262, 96, IDM_LIST, CDlgTemplate::LISTBOX, L"");
	t.Add(C | T | BS_PUSHBUTTON, 276, 20, 56, 14, IDM_ADD, CDlgTemplate::BUTTON, L"Add...");
	t.Add(C | T | BS_PUSHBUTTON, 276, 38, 56, 14, IDM_REMOVE, CDlgTemplate::BUTTON, L"Remove");
	t.Add(C | T | BS_PUSHBUTTON, 276, 62, 56, 14, IDM_UP, CDlgTemplate::BUTTON, L"Up");
	t.Add(C | T | BS_PUSHBUTTON, 276, 80, 56, 14, IDM_DOWN, CDlgTemplate::BUTTON, L"Down");
	t.Add(C | SS_LEFT, 8, 126, 70, 10, IDM_PATL, CDlgTemplate::STATIC, L"Rename pattern:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 78, 124, 90, 13, IDM_PAT, CDlgTemplate::EDIT, L"");
	t.Add(C | SS_LEFT, 174, 126, 158, 10, IDM_PATH, CDlgTemplate::STATIC, L"{name} file name, {pk3} its pk3, {n} 2, 3 ...");
	t.Add(C | SS_LEFT, 8, 146, 40, 10, IDM_OUTL, CDlgTemplate::STATIC, L"Save as:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 50, 144, 222, 13, IDM_OUT, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_PUSHBUTTON, 278, 143, 54, 14, IDM_BROWSE, CDlgTemplate::BUTTON, L"Browse...");
	t.Add(C | T | BS_AUTOCHECKBOX, 8, 164, 324, 12, IDM_MOVE, CDlgTemplate::BUTTON, L"Move the merged pk3s to ministudio_backups afterwards (so the game doesn't load them twice)");
	t.Add(C | SS_LEFT | SS_SUNKEN, 8, 182, 324, 28, IDM_HINT, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_DEFPUSHBUTTON, 222, 216, 54, 14, IDOK, CDlgTemplate::BUTTON, L"Merge...");
	t.Add(C | T | BS_PUSHBUTTON, 280, 216, 52, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Close");

	CMergeDlg dlg;
	if (!dlg.InitModalIndirect(t.Get(), pParent)) return;
	dlg.DoModal();
}
