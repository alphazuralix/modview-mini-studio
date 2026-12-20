// Filename:-	shader_tools.cpp
//
// Shader check & tidy-up, and copying shaders from another pk3.
//
// The checker reads .shader text the way the game does (a name, then { general keywords, { stages } }) and writes it
// back cleanly. What it fixes:
//  - missing or extra braces, a { on the name's line, a shader that runs into the next one
//  - stray text between shaders (the game takes it as a shader name and the next shader is lost)
//  - the same shader defined twice in one file (the game uses the first one; the later copies are removed)
//  - layout: one keyword per line, tabs, single spaces, a blank line between shaders and at the end
// What it only reports: map lines whose image isn't in the pk3 or the game, and keywords the game doesn't know
// (with a "did you mean" for typos).
//

#include "stdafx.h"
#include "includes.h"
#include "model.h"
#include "pk3.h"
#include "shader.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "dlg_template.h"
#include <string>
#include <vector>
#include <set>
#include <map>
#include <algorithm>
#include <functional>
#include "shader_tools.h"

namespace {

std::string Lower(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string Back(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '/') s[i] = '\\'; return s; }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? f : f.substr(i + 1); }
std::string DirOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? "" : f.substr(0, i); }
std::string StemOf(const std::string &p) { std::string n = NameOf(p); size_t i = n.find_last_of('.'); return i == std::string::npos ? n : n.substr(0, i); }
std::string NoExt(const std::string &p) { size_t s = p.find_last_of('/'), d = p.find_last_of('.'); return (d != std::string::npos && (s == std::string::npos || d > s)) ? p.substr(0, d) : p; }
std::string ToCRLF(const std::string &s) { std::string o; for (size_t i = 0; i < s.size(); i++) { if (s[i] == '\n' && (i == 0 || s[i-1] != '\r')) o += '\r'; o += s[i]; } return o; }

// ------------------------------------------------------------------------------------------ keywords the game knows

const char *g_general[] = {
	"surfaceparm", "cull", "nopicmip", "nomipmaps", "notc", "sort", "deformvertexes", "polygonoffset", "portal", "fogparms",
	"skyparms", "entitymergable", "tesssize", "light", "material", "hitlocation", "hitmaterial", "spritegen", "spritescale",
	"sun", "fogonly", "nomerge", "noshadows", "clamptime", "lightcolor", "nolightmap", "noglfog", "nodlight", NULL };
const char *g_stage[] = {
	"map", "clampmap", "animmap", "oneshotanimmap", "videomap", "blendfunc", "rgbgen", "alphagen", "tcgen", "tcmod",
	"depthfunc", "depthwrite", "detail", "alphafunc", "glow", "surfacesprites", NULL };

bool InList(const char **list, const std::string &w) { for (int i = 0; list[i]; i++) if (w == list[i]) return true; return false; }
bool KnownPrefix(const std::string &w) { return w.compare(0, 6, "q3map_") == 0 || w.compare(0, 4, "qer_") == 0 || w.compare(0, 2, "ss") == 0 || w.compare(0, 3, "q3r") == 0; }

int EditDistance(const std::string &a, const std::string &b)
{
	std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
	for (size_t j = 0; j <= b.size(); j++) prev[j] = (int)j;
	for (size_t i = 1; i <= a.size(); i++)
	{
		cur[0] = (int)i;
		for (size_t j = 1; j <= b.size(); j++)
			cur[j] = (std::min)((std::min)(prev[j] + 1, cur[j-1] + 1), prev[j-1] + (a[i-1] == b[j-1] ? 0 : 1));
		prev.swap(cur);
	}
	return prev[b.size()];
}
std::string Suggest(const std::string &w)
{
	std::string best; int bestD = 3;
	for (int k = 0; k < 2; k++)
	{
		const char **list = k ? g_stage : g_general;
		for (int i = 0; list[i]; i++) { int d = EditDistance(w, list[i]); if (d < bestD) { bestD = d; best = list[i]; } }
	}
	return best;
}

// ---------------------------------------------------------------------------------------------------- lexing

enum { IT_WORDS, IT_OPEN, IT_CLOSE, IT_COMMENT };
struct Item_t { int type; std::vector<std::string> words; std::string text; int line; };

std::vector<Item_t> Lex(const std::string &src)
{
	std::vector<Item_t> items;
	int line = 1;
	Item_t cur; cur.type = IT_WORDS; cur.line = 1;
	auto flush = [&]() { if (!cur.words.empty()) items.push_back(cur); cur.words.clear(); cur.line = line; };
	size_t i = 0, n = src.size();
	while (i < n)
	{
		char c = src[i];
		if (c == '\n') { flush(); line++; cur.line = line; i++; continue; }
		if (c == '\r' || c == ' ' || c == '\t' || (unsigned char)c < 32) { i++; continue; }
		if (c == '/' && i + 1 < n && src[i+1] == '/')
		{
			flush();
			size_t e = src.find('\n', i); if (e == std::string::npos) e = n;
			Item_t it; it.type = IT_COMMENT; it.line = line; it.text = src.substr(i, e - i);
			while (!it.text.empty() && (it.text.back() == '\r' || it.text.back() == ' ' || it.text.back() == '\t')) it.text.pop_back();
			items.push_back(it); i = e; continue;
		}
		if (c == '/' && i + 1 < n && src[i+1] == '*')
		{
			flush();
			size_t e = src.find("*/", i + 2); e = (e == std::string::npos) ? n : e + 2;
			std::string body = src.substr(i, e - i);
			Item_t it; it.type = IT_COMMENT; it.line = line;
			// keep it as // lines, so the layout below can indent it
			size_t a = 0;
			body = body.substr(2, body.size() >= 4 ? body.size() - 4 : 0);
			while (a <= body.size())
			{
				size_t b = body.find('\n', a); if (b == std::string::npos) b = body.size();
				std::string l = body.substr(a, b - a);
				while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
				size_t f = l.find_first_not_of(" \t*"); l = f == std::string::npos ? "" : l.substr(f);
				if (!l.empty()) { it.text = "// " + l; items.push_back(it); }
				a = b + 1;
			}
			for (size_t k = i; k < e; k++) if (src[k] == '\n') line++;
			cur.line = line; i = e; continue;
		}
		if (c == '{' || c == '}')
		{
			flush();
			Item_t it; it.type = c == '{' ? IT_OPEN : IT_CLOSE; it.line = line; items.push_back(it);
			i++; continue;
		}
		if (c == '"')
		{
			size_t e = src.find('"', i + 1); if (e == std::string::npos) e = n - 1;
			if (cur.words.empty()) cur.line = line;
			cur.words.push_back(src.substr(i + 1, e - i - 1)); i = e + 1; continue;
		}
		size_t s = i;
		while (i < n && !isspace((unsigned char)src[i]) && src[i] != '{' && src[i] != '}') i++;
		if (i == s) i++;
		if (cur.words.empty()) cur.line = line;
		cur.words.push_back(src.substr(s, i - s));
	}
	flush();
	return items;
}

// ---------------------------------------------------------------------------------------------------- parsing

struct Stage_t { std::vector<Item_t> lines; };
struct Shader_t
{
	std::string name;
	int line;
	std::vector<Item_t> before;		// comments right above the name
	std::vector<Item_t> general;	// keywords before / between the stages (and comments)
	std::vector<Stage_t> stages;
};

std::string Join(const std::vector<std::string> &w) { std::string s; for (size_t i = 0; i < w.size(); i++) { if (i) s += ' '; s += w[i]; } return s; }
std::string L(int line) { return "line " + std::to_string((long long)line) + ": "; }

bool LooksLikeName(const std::vector<Item_t> &items, size_t i)
{
	const Item_t &it = items[i];
	if (it.type != IT_WORDS || it.words.size() != 1) return false;
	std::string w = Lower(it.words[0]);
	if (w.find('/') == std::string::npos || InList(g_general, w) || InList(g_stage, w)) return false;
	for (size_t k = i + 1; k < items.size(); k++)
	{
		if (items[k].type == IT_COMMENT) continue;
		return items[k].type == IT_OPEN;
	}
	return false;
}

std::vector<Shader_t> Parse(const std::vector<Item_t> &items, std::vector<std::string> &fixed, std::vector<Item_t> &tail)
{
	std::vector<Shader_t> out;
	int depth = 0, extraOpen = 0;
	bool bHaveName = false, bSkip = false;
	int skipDepth = 0;
	Shader_t cur; Stage_t stage;
	std::vector<Item_t> pendingComments;
	auto endStage = [&]() { if (stage.lines.empty()) fixed.push_back(L(cur.line) + "an empty stage { } in '" + cur.name + "' was removed"); else cur.stages.push_back(stage); stage.lines.clear(); };
	auto endShader = [&]() { out.push_back(cur); cur = Shader_t(); bHaveName = false; };

	for (size_t i = 0; i < items.size(); i++)
	{
		const Item_t &it = items[i];
		if (bSkip)
		{
			if (it.type == IT_OPEN) skipDepth++;
			else if (it.type == IT_CLOSE && --skipDepth == 0) bSkip = false;
			continue;
		}
		if (depth == 0)
		{
			if (it.type == IT_COMMENT) { pendingComments.push_back(it); continue; }
			if (it.type == IT_WORDS)
			{
				if (bHaveName) fixed.push_back(L(cur.line) + "stray text '" + cur.name + "' (no { after it) was removed; the game would have taken it as a shader name");
				cur = Shader_t(); cur.name = it.words[0]; cur.line = it.line; bHaveName = true;
				cur.before = pendingComments; pendingComments.clear();
				if (it.words.size() > 1) fixed.push_back(L(it.line) + "extra text after the shader name '" + cur.name + "' was removed: " + Join(std::vector<std::string>(it.words.begin() + 1, it.words.end())));
				continue;
			}
			if (it.type == IT_OPEN)
			{
				if (!bHaveName) { fixed.push_back(L(it.line) + "a { ... } block without a shader name was removed"); bSkip = true; skipDepth = 1; continue; }
				depth = 1; continue;
			}
			fixed.push_back(L(it.line) + "an extra } was removed");
			continue;
		}
		if (depth == 1)
		{
			if (it.type == IT_WORDS && LooksLikeName(items, i))
			{
				fixed.push_back(L(it.line) + "'" + cur.name + "' had no closing }, added before '" + it.words[0] + "'");
				endShader(); depth = 0; i--; continue;
			}
			if (it.type == IT_WORDS || it.type == IT_COMMENT) { cur.general.push_back(it); continue; }
			if (it.type == IT_OPEN) { depth = 2; stage.lines.clear(); continue; }
			endShader(); depth = 0; continue;
		}
		// depth 2: inside a stage
		if (it.type == IT_WORDS && LooksLikeName(items, i))
		{
			fixed.push_back(L(it.line) + "'" + cur.name + "' had a stage and the shader not closed; } } added before '" + it.words[0] + "'");
			endStage(); endShader(); depth = 0; extraOpen = 0; i--; continue;
		}
		if (it.type == IT_WORDS || it.type == IT_COMMENT) { stage.lines.push_back(it); continue; }
		if (it.type == IT_OPEN) { fixed.push_back(L(it.line) + "a { inside a stage of '" + cur.name + "' was removed (stages can't be nested)"); extraOpen++; continue; }
		if (extraOpen > 0) { extraOpen--; continue; }
		endStage(); depth = 1;
	}
	if (depth == 2) { fixed.push_back("end of file: '" + cur.name + "' was missing } } at the end; added"); endStage(); endShader(); }
	else if (depth == 1)
	{
		// unknown words after the last stage of a shader that never got closed are junk at the end of the file
		while (!cur.general.empty() && cur.general.back().type == IT_WORDS)
		{
			std::string w = Lower(cur.general.back().words[0]);
			if (InList(g_general, w) || InList(g_stage, w) || KnownPrefix(w)) break;
			fixed.push_back(L(cur.general.back().line) + "stray text '" + Join(cur.general.back().words) + "' at the end of the file was removed");
			cur.general.pop_back();
		}
		fixed.push_back("end of file: '" + cur.name + "' was missing its closing }; added");
		endShader();
	}
	else if (bHaveName) fixed.push_back(L(cur.line) + "stray text '" + cur.name + "' at the end of the file was removed");
	tail = pendingComments;
	return out;
}

std::string Write(const std::vector<Shader_t> &shaders, const std::vector<Item_t> &tail)
{
	std::string o;
	auto line = [&](int indent, const Item_t &it)
	{
		o.append(indent, '\t');
		o += it.type == IT_COMMENT ? it.text : Join(it.words);
		o += "\n";
	};
	for (size_t s = 0; s < shaders.size(); s++)
	{
		const Shader_t &sh = shaders[s];
		for (size_t k = 0; k < sh.before.size(); k++) line(0, sh.before[k]);
		o += sh.name + "\n{\n";
		for (size_t k = 0; k < sh.general.size(); k++) line(1, sh.general[k]);
		for (size_t g = 0; g < sh.stages.size(); g++)
		{
			o += "\t{\n";
			for (size_t k = 0; k < sh.stages[g].lines.size(); k++) line(2, sh.stages[g].lines[k]);
			o += "\t}\n";
		}
		o += "}\n\n";
	}
	for (size_t k = 0; k < tail.size(); k++) line(0, tail[k]);
	return o;
}

}	// anonymous namespace


// ---------------------------------------------------------------------------------------------- the checker

// imageExists: is "path without extension" an image the game can find (in the pk3 being checked or the game)?
ShaderCheck_t Shader_Check(const std::string &src, const std::function<bool(const std::string &)> &imageExists)
{
	ShaderCheck_t r;
	std::vector<Item_t> tail;
	std::vector<Item_t> items = Lex(src);
	std::vector<Shader_t> shaders = Parse(items, r.fixed, tail);

	// the same name twice: the game uses the first one
	std::vector<Shader_t> kept;
	std::set<std::string> seen;
	for (size_t s = 0; s < shaders.size(); s++)
	{
		std::string k = Lower(NoExt(Fwd(shaders[s].name)));
		if (seen.count(k)) { r.fixed.push_back(L(shaders[s].line) + "'" + shaders[s].name + "' was defined again; the game only uses the first one, so this copy was removed"); continue; }
		seen.insert(k);
		kept.push_back(shaders[s]);
		r.names.push_back(shaders[s].name);
	}

	// keywords and images
	for (size_t s = 0; s < kept.size(); s++)
	{
		const Shader_t &sh = kept[s];
		for (size_t k = 0; k < sh.general.size(); k++)
		{
			const Item_t &it = sh.general[k];
			if (it.type != IT_WORDS) continue;
			std::string w = Lower(it.words[0]);
			if (InList(g_general, w) || KnownPrefix(w)) continue;
			if (InList(g_stage, w)) { r.flagged.push_back(L(it.line) + "'" + it.words[0] + "' in '" + sh.name + "' belongs inside a stage { }, not before it"); continue; }
			std::string sug = Suggest(w);
			r.flagged.push_back(L(it.line) + "unknown keyword '" + it.words[0] + "' in '" + sh.name + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)"));
		}
		for (size_t g = 0; g < sh.stages.size(); g++)
			for (size_t k = 0; k < sh.stages[g].lines.size(); k++)
			{
				const Item_t &it = sh.stages[g].lines[k];
				if (it.type != IT_WORDS) continue;
				std::string w = Lower(it.words[0]);
				if (!InList(g_stage, w) && !KnownPrefix(w))
				{
					if (InList(g_general, w)) r.flagged.push_back(L(it.line) + "'" + it.words[0] + "' in '" + sh.name + "' is a general keyword; it belongs before the stages");
					else { std::string sug = Suggest(w); r.flagged.push_back(L(it.line) + "unknown keyword '" + it.words[0] + "' in '" + sh.name + "'" + (sug.empty() ? "" : " (did you mean '" + sug + "'?)")); }
					continue;
				}
				size_t first = 1, last = 1;
				if (w == "animmap" || w == "oneshotanimmap") { first = 2; last = it.words.size() - 1; }
				else if (w == "map" || w == "clampmap" || w == "videomap") last = 1;
				else continue;
				if (it.words.size() <= first) { r.flagged.push_back(L(it.line) + "'" + it.words[0] + "' without an image in '" + sh.name + "'"); continue; }
				for (size_t m = first; m <= last && m < it.words.size(); m++)
				{
					std::string img = Fwd(it.words[m]);
					if (img.empty() || img[0] == '$' || img[0] == '*') continue;
					if (!imageExists(Lower(NoExt(img)))) r.flagged.push_back(L(it.line) + "image not found: " + img + " (in '" + sh.name + "')");
				}
			}
	}
	r.text = Write(kept, tail);
	return r;
}

namespace {

// does the game find this image (in the given extra file list, the pk3s being read or loose files)?
bool GameHasImage(const std::string &noExtLower, const std::set<std::string> &extra)
{
	if (extra.count(noExtLower)) return true;
	std::string base = Edit_BaseFolder();
	const char *ext[] = { ".tga", ".jpg", ".png" };
	for (int e = 0; e < 3; e++)
	{
		std::string p = base + noExtLower + ext[e];
		if (Pk3_Exists(p.c_str()) || ::GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
	}
	return false;
}

// ---------------------------------------------------------------------------------------------- review window

#define IDV_FILES	1300
#define IDV_LIST	1301
#define IDV_BEFORE	1302
#define IDV_AFTER	1303
#define IDV_SUMMARY	1304

struct ReviewFile_t { std::string name, before; ShaderCheck_t check; };

class CReviewDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::vector<ReviewFile_t> *m_files = NULL;
	CFont m_mono;

	void ShowFile(int f)
	{
		if (!m_files || f < 0 || f >= (int)m_files->size()) return;
		const ReviewFile_t &rf = (*m_files)[f];
		CListBox *lb = (CListBox *)GetDlgItem(IDV_LIST);
		lb->ResetContent();
		for (size_t i = 0; i < rf.check.fixed.size(); i++) lb->AddString(("FIXED    " + rf.check.fixed[i]).c_str());
		for (size_t i = 0; i < rf.check.flagged.size(); i++) lb->AddString(("CHECK    " + rf.check.flagged[i]).c_str());
		if (rf.check.fixed.empty() && rf.check.flagged.empty()) lb->AddString("Nothing wrong found; only the layout was tidied.");
		SetDlgItemText(IDV_BEFORE, ToCRLF(rf.before).c_str());
		SetDlgItemText(IDV_AFTER, ToCRLF(rf.check.text).c_str());
		CString s; s.Format("%s: %d shader(s), %d fixed, %d to check yourself", rf.name.c_str(), (int)rf.check.names.size(), (int)rf.check.fixed.size(), (int)rf.check.flagged.size());
		SetDlgItemText(IDV_SUMMARY, s);
		// a wide list: let it scroll sideways
		int w = 0; CDC *dc = lb->GetDC(); CFont *old = dc->SelectObject(lb->GetFont());
		for (int i = 0; i < lb->GetCount(); i++) { CString t; lb->GetText(i, t); w = (std::max)(w, (int)dc->GetTextExtent(t).cx); }
		dc->SelectObject(old); lb->ReleaseDC(dc); lb->SetHorizontalExtent(w + 10);
	}
	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		m_mono.CreatePointFont(90, "Consolas");
		GetDlgItem(IDV_BEFORE)->SetFont(&m_mono);
		GetDlgItem(IDV_AFTER)->SetFont(&m_mono);
		CComboBox *cb = (CComboBox *)GetDlgItem(IDV_FILES);
		for (size_t i = 0; i < m_files->size(); i++)
		{
			const ReviewFile_t &rf = (*m_files)[i];
			CString s; s.Format("%s  (%d fixed, %d to check)", rf.name.c_str(), (int)rf.check.fixed.size(), (int)rf.check.flagged.size());
			cb->AddString(s);
		}
		cb->SetCurSel(0);
		cb->EnableWindow(m_files->size() > 1);
		ShowFile(0);
		CAutoLayout::Growers_t g;
		g.push_back(std::make_pair((UINT)IDV_LIST, 1.0f));
		g.push_back(std::make_pair((UINT)IDV_BEFORE, 1.5f));
		g.push_back(std::make_pair((UINT)IDV_AFTER, 1.5f));
		if (!m_lay.Finish(this, "Dlg_ShaderReview", g)) CenterWindow(GetParent());
		return TRUE;
	}
	afx_msg void OnFile() { ShowFile(((CComboBox *)GetDlgItem(IDV_FILES))->GetCurSel()); }
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CReviewDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_CBN_SELCHANGE(IDV_FILES, OnFile)
END_MESSAGE_MAP()

bool Review(CWnd *pParent, std::vector<ReviewFile_t> &files, const wchar_t *psOk)
{
	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Shader check", 420, 300);
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 8, 6, 404, 120, IDV_FILES, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | SS_LEFT | SS_ENDELLIPSIS, 8, 22, 404, 10, IDV_SUMMARY, CDlgTemplate::STATIC, L"");
	t.Add(C | T | WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOSEL, 8, 34, 404, 60, IDV_LIST, CDlgTemplate::LISTBOX, L"");
	t.Add(C | SS_LEFT, 8, 98, 200, 10, 0xFFFF, CDlgTemplate::STATIC, L"Before:");
	t.Add(C | T | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL, 8, 108, 404, 70, IDV_BEFORE, CDlgTemplate::EDIT, L"");
	t.Add(C | SS_LEFT, 8, 182, 200, 10, 0xFFFF, CDlgTemplate::STATIC, L"After (what will be saved):");
	t.Add(C | T | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL, 8, 192, 404, 82, IDV_AFTER, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_DEFPUSHBUTTON, 262, 280, 96, 14, IDOK, CDlgTemplate::BUTTON, psOk);
	t.Add(C | T | BS_PUSHBUTTON, 362, 280, 50, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Cancel");
	CReviewDlg dlg;
	dlg.m_files = &files;
	if (!dlg.InitModalIndirect(t.Get(), pParent)) return false;
	return dlg.DoModal() == IDOK;
}

std::string ToLF(const std::string &s) { std::string o; for (size_t i = 0; i < s.size(); i++) if (s[i] != '\r') o += s[i]; return o; }

}	// anonymous namespace


// Shader editor's "Check && tidy": runs on its text; true (and the new text) if the user took the tidy version
bool ShaderTools_TidyText(CWnd *pParent, std::string &text)
{
	std::vector<ReviewFile_t> files(1);
	files[0].name = "Shader editor text";
	files[0].before = ToLF(text);
	std::set<std::string> none;
	files[0].check = Shader_Check(files[0].before, [&](const std::string &p) { return GameHasImage(p, none); });
	if (!Review(pParent, files, L"Use the tidy text")) return false;
	text = ToCRLF(files[0].check.text);
	return true;
}

// Studio > Check and tidy the shaders of a pk3...
void ShaderTools_CheckPk3(CWnd *pParent)
{
	std::string source = Pk3Out_ModelSource();
	CFileDialog fd(TRUE, "pk3", source.empty() ? NULL : NameOf(source).c_str(), OFN_HIDEREADONLY | OFN_FILEMUSTEXIST, "pk3 files (*.pk3)|*.pk3||", pParent);
	std::string startDir = Back(source.empty() ? Edit_BaseFolder() : DirOf(source));
	fd.m_ofn.lpstrInitialDir = startDir.c_str();
	fd.m_ofn.lpstrTitle = "Which pk3's shaders should be checked?";
	if (fd.DoModal() != IDOK) return;
	std::string pk3 = Fwd((LPCSTR)fd.GetPathName());
	if (Lower(NameOf(pk3)).compare(0, 6, "assets") == 0) { AfxMessageBox("That is one of the game's own archives; Mini-Studio doesn't change those."); return; }

	FileBundle_t all;
	{
		CWaitCursor wait;
		if (Pk3_ExtractAll(pk3.c_str(), all) < 0) { AfxMessageBox(("Could not read " + Back(pk3)).c_str()); return; }
	}
	std::set<std::string> own;		// images inside this pk3 (lower case, no extension)
	for (size_t i = 0; i < all.size(); i++)
	{
		std::string l = Lower(Fwd(all[i].first));
		if (l.size() > 4 && (l.substr(l.size() - 4) == ".tga" || l.substr(l.size() - 4) == ".jpg" || l.substr(l.size() - 4) == ".png")) own.insert(NoExt(l));
	}
	std::vector<ReviewFile_t> files;
	for (size_t i = 0; i < all.size(); i++)
	{
		std::string l = Lower(all[i].first);
		if (l.size() < 7 || l.substr(l.size() - 7) != ".shader") continue;
		ReviewFile_t rf;
		rf.name = all[i].first;
		rf.before = ToLF(all[i].second);
		rf.check = Shader_Check(rf.before, [&](const std::string &p) { return GameHasImage(p, own); });
		files.push_back(rf);
	}
	if (files.empty()) { AfxMessageBox((NameOf(pk3) + " has no .shader files.").c_str()); return; }
	if (!Review(pParent, files, L"Save the tidy files...")) return;

	FileBundle_t changed;
	for (size_t i = 0; i < files.size(); i++)
		if (files[i].check.text != files[i].before) changed.push_back(std::make_pair(files[i].name, files[i].check.text));
	if (changed.empty()) { AfxMessageBox("The shader files are already tidy; nothing to save."); return; }

	int mode = PK3OUT_VERSION;
	std::string addon = DirOf(pk3) + "/" + StemOf(pk3) + "_shaderfix.pk3", report;
	std::string what = std::to_string((long long)changed.size()) + " tidied shader file(s)";
	if (!Pk3Out_Choose(pParent, "Save the tidy shaders", what.c_str(), pk3, addon, mode, addon)) return;
	bool ok = Pk3Out_Save(pk3, changed, mode, addon, report);
	AfxMessageBox(report.c_str(), ok ? MB_ICONINFORMATION : MB_ICONWARNING);
}


// ---------------------------------------------------------------------------------------------- copying shaders

namespace {

struct SrcShader_t { std::string name, file, block; };		// block = "{ ... }" text

// all shaders of a set of .shader files (name, the file it is in, its { } text)
std::vector<SrcShader_t> ShadersOf(const FileBundle_t &files)
{
	std::vector<SrcShader_t> out;
	for (size_t i = 0; i < files.size(); i++)
	{
		std::string l = Lower(files[i].first);
		if (l.size() < 7 || l.substr(l.size() - 7) != ".shader") continue;
		std::set<std::string> none;
		ShaderCheck_t c = Shader_Check(ToLF(files[i].second), [](const std::string &) { return true; });
		// split the tidy text back into shaders (it is regular now: name / { / ... / } / blank)
		const std::string &t = c.text;
		size_t p = 0;
		std::vector<std::string> pending;
		while (p < t.size())
		{
			size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
			std::string line = t.substr(p, e - p);
			if (!line.empty() && line[0] != '\t' && line[0] != '{' && line[0] != '}' && line.compare(0, 2, "//") != 0)
			{
				SrcShader_t s; s.name = line; s.file = files[i].first;
				size_t open = t.find("\n{\n", e);
				size_t close = t.find("\n}\n", open == std::string::npos ? e : open);
				if (open == std::string::npos || close == std::string::npos) break;
				s.block = t.substr(open + 1, close - open + 1);
				out.push_back(s);
				p = close + 3;
				continue;
			}
			p = e + 1;
		}
	}
	return out;
}

std::vector<std::string> ImagesIn(const std::string &block)
{
	std::vector<std::string> out;
	std::vector<Item_t> items = Lex(block);
	for (size_t i = 0; i < items.size(); i++)
	{
		const Item_t &it = items[i];
		if (it.type != IT_WORDS) continue;
		std::string w = Lower(it.words[0]);
		size_t first = 1, last = 1;
		if (w == "animmap" || w == "oneshotanimmap") { first = 2; last = it.words.size() - 1; }
		else if (w != "map" && w != "clampmap" && w != "videomap") continue;
		for (size_t m = first; m <= last && m < it.words.size(); m++)
			if (!it.words[m].empty() && it.words[m][0] != '$' && it.words[m][0] != '*') out.push_back(Fwd(it.words[m]));
	}
	return out;
}

// whole-path replace of image names in a { } block (old/new without extension; an extension in the text is kept)
std::string RenameImages(const std::string &block, const std::map<std::string, std::string> &ren)
{
	std::string out, low = Lower(Fwd(block));
	size_t i = 0;
	while (i < block.size())
	{
		bool hit = false;
		for (std::map<std::string, std::string>::const_iterator it = ren.begin(); it != ren.end() && !hit; ++it)
		{
			const std::string &k = it->first;
			if (low.compare(i, k.size(), k) != 0) continue;
			if (i > 0 && !isspace((unsigned char)low[i-1])) continue;
			size_t j = i + k.size();
			if (j < low.size() && low[j] != '.' && !isspace((unsigned char)low[j])) continue;
			out += it->second; i = j; hit = true;
		}
		if (!hit) out += block[i++];
	}
	return out;
}

#define IDC_SRCLIST		1400
#define IDC_SRCFILTER	1401
#define IDC_SRCINFO		1402
#define IDC_COPYTEX		1403

class CPickShadersDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::vector<SrcShader_t> *m_all = NULL;
	std::set<std::string> m_checked;		// names (lower case) ticked, kept across filtering
	std::string m_info;
	bool m_bCopyTex = true;
	bool m_bFilling = false;

	CListCtrl *List() { return (CListCtrl *)GetDlgItem(IDC_SRCLIST); }
	void Fill()
	{
		CString f; GetDlgItemText(IDC_SRCFILTER, f); f.MakeLower();
		m_bFilling = true;
		CListCtrl *l = List();
		l->DeleteAllItems();
		for (size_t i = 0; i < m_all->size(); i++)
		{
			std::string n = (*m_all)[i].name;
			if (!f.IsEmpty() && Lower(n + " " + (*m_all)[i].file).find((LPCSTR)f) == std::string::npos) continue;
			int row = l->InsertItem(l->GetItemCount(), n.c_str());
			l->SetItemText(row, 1, (*m_all)[i].file.c_str());
			l->SetItemData(row, (DWORD_PTR)i);
			l->SetCheck(row, m_checked.count(Lower(n)) ? TRUE : FALSE);
		}
		m_bFilling = false;
	}
	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		SetDlgItemText(IDC_SRCINFO, m_info.c_str());
		CListCtrl *l = List();
		l->SetExtendedStyle(l->GetExtendedStyle() | LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
		l->InsertColumn(0, "Shader", LVCFMT_LEFT, 330);
		l->InsertColumn(1, "File", LVCFMT_LEFT, 180);
		CheckDlgButton(IDC_COPYTEX, BST_CHECKED);
		Fill();
		CAutoLayout::Growers_t g; g.push_back(std::make_pair((UINT)IDC_SRCLIST, 1.0f));
		if (!m_lay.Finish(this, "Dlg_CopyShaders", g)) CenterWindow(GetParent());
		return TRUE;
	}
	afx_msg void OnFilter() { Fill(); }
	afx_msg void OnItemChanged(NMHDR *pNM, LRESULT *pRes)
	{
		*pRes = 0;
		NMLISTVIEW *nm = (NMLISTVIEW *)pNM;
		if (m_bFilling || !(nm->uChanged & LVIF_STATE) || ((nm->uNewState ^ nm->uOldState) & LVIS_STATEIMAGEMASK) == 0) return;
		std::string n = Lower((*m_all)[List()->GetItemData(nm->iItem)].name);
		if (List()->GetCheck(nm->iItem)) m_checked.insert(n); else m_checked.erase(n);
	}
	virtual void OnOK()
	{
		if (m_checked.empty()) { AfxMessageBox("Tick the shaders to copy."); return; }
		m_bCopyTex = IsDlgButtonChecked(IDC_COPYTEX) != 0;
		CDialog::OnOK();
	}
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CPickShadersDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_EN_CHANGE(IDC_SRCFILTER, OnFilter)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_SRCLIST, OnItemChanged)
END_MESSAGE_MAP()

// one name clash: 0 keep mine, 1 replace mine, 2 add theirs renamed; -1 cancel. bAll: same answer for the rest
#define IDK_TEXT	1500
#define IDK_KEEP	1501
#define IDK_REPLACE	1502
#define IDK_RENAME	1503
#define IDK_ALL		1504
class CClashDlg : public CDialog
{
public:
	std::string m_text;
	int m_answer = -1;
	bool m_bAll = false;
	virtual BOOL OnInitDialog() { CDialog::OnInitDialog(); SetDlgItemText(IDK_TEXT, m_text.c_str()); CenterWindow(GetParent()); return TRUE; }
	void Done(int a) { m_answer = a; m_bAll = IsDlgButtonChecked(IDK_ALL) != 0; EndDialog(IDOK); }
	afx_msg void OnKeep() { Done(0); }
	afx_msg void OnReplace() { Done(1); }
	afx_msg void OnRename() { Done(2); }
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CClashDlg, CDialog)
	ON_BN_CLICKED(IDK_KEEP, OnKeep)
	ON_BN_CLICKED(IDK_REPLACE, OnReplace)
	ON_BN_CLICKED(IDK_RENAME, OnRename)
END_MESSAGE_MAP()

int AskClash(CWnd *pParent, const std::string &text, bool &bAll)
{
	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Shader name already used", 300, 112, DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
	t.Add(C | SS_LEFT, 8, 8, 284, 56, IDK_TEXT, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_PUSHBUTTON, 8, 72, 90, 14, IDK_KEEP, CDlgTemplate::BUTTON, L"Keep mine");
	t.Add(C | T | BS_PUSHBUTTON, 104, 72, 90, 14, IDK_REPLACE, CDlgTemplate::BUTTON, L"Replace mine");
	t.Add(C | T | BS_DEFPUSHBUTTON, 200, 72, 92, 14, IDK_RENAME, CDlgTemplate::BUTTON, L"Add theirs renamed");
	t.Add(C | T | BS_AUTOCHECKBOX, 8, 94, 200, 12, IDK_ALL, CDlgTemplate::BUTTON, L"Same answer for the other clashes");
	t.Add(C | T | BS_PUSHBUTTON, 242, 93, 50, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Cancel");
	CClashDlg dlg; dlg.m_text = text;
	if (!dlg.InitModalIndirect(t.Get(), pParent) || dlg.DoModal() != IDOK) return -1;
	bAll = dlg.m_bAll;
	return dlg.m_answer;
}

}	// anonymous namespace

std::vector<std::string> Shader_ImagesIn(const std::string &block) { return ImagesIn(block); }

// Studio > Copy shaders from another pk3...
void ShaderTools_CopyShaders(CWnd *pParent)
{
	std::string dest = Pk3Out_ModelSource();
	CFileDialog fd(TRUE, "pk3", NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST, "pk3 files (*.pk3)|*.pk3|Shader files (*.shader)|*.shader||", pParent);
	std::string startDir = Back(Edit_BaseFolder());
	fd.m_ofn.lpstrInitialDir = startDir.c_str();
	fd.m_ofn.lpstrTitle = "Copy shaders from which pk3 (or .shader file)?";
	if (fd.DoModal() != IDOK) return;
	std::string src = Fwd((LPCSTR)fd.GetPathName());
	if (!dest.empty() && Lower(src) == Lower(dest)) { AfxMessageBox("That is the pk3 the model comes from; pick another one to copy from."); return; }

	FileBundle_t srcFiles;
	{
		CWaitCursor wait;
		if (Lower(src).size() > 7 && Lower(src).substr(Lower(src).size() - 7) == ".shader")
		{
			FILE *f = fopen(src.c_str(), "rb");
			if (!f) { AfxMessageBox("Could not read that file."); return; }
			std::string data; char buf[65536]; size_t n;
			while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
			fclose(f);
			srcFiles.push_back(std::make_pair("shaders/" + NameOf(src), data));
		}
		else if (Pk3_ExtractAll(src.c_str(), srcFiles) < 0) { AfxMessageBox(("Could not read " + Back(src)).c_str()); return; }
	}
	std::vector<SrcShader_t> theirs = ShadersOf(srcFiles);
	if (theirs.empty()) { AfxMessageBox((NameOf(src) + " has no shaders.").c_str()); return; }

	// pick
	CPickShadersDlg pick;
	pick.m_all = &theirs;
	pick.m_info = "Tick the shaders of " + NameOf(src) + " to add to " + (dest.empty() ? std::string("a new pk3") : NameOf(dest)) + ":";
	{
		const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
		CDlgTemplate t(L"Copy shaders", 360, 250);
		t.Add(C | SS_LEFT | SS_ENDELLIPSIS, 8, 8, 344, 10, IDC_SRCINFO, CDlgTemplate::STATIC, L"");
		t.Add(C | SS_LEFT, 8, 24, 30, 10, 0xFFFF, CDlgTemplate::STATIC, L"Filter:");
		t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 40, 22, 312, 13, IDC_SRCFILTER, CDlgTemplate::EDIT, L"");
		t.AddCls(C | T | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS, 8, 40, 344, 166, IDC_SRCLIST, L"SysListView32");
		t.Add(C | T | BS_AUTOCHECKBOX, 8, 212, 344, 12, IDC_COPYTEX, CDlgTemplate::BUTTON, L"Also copy the images these shaders use (from the same pk3)");
		t.Add(C | T | BS_DEFPUSHBUTTON, 244, 230, 54, 14, IDOK, CDlgTemplate::BUTTON, L"Copy...");
		t.Add(C | T | BS_PUSHBUTTON, 302, 230, 50, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Cancel");
		if (!pick.InitModalIndirect(t.Get(), pParent) || pick.DoModal() != IDOK) return;
	}

	// what the destination has: its shader files and their shaders, its files
	FileBundle_t destFiles;
	if (!dest.empty()) { CWaitCursor wait; Pk3_ExtractAll(dest.c_str(), destFiles); }
	std::vector<SrcShader_t> mine = ShadersOf(destFiles);
	std::map<std::string, size_t> mineByName;
	for (size_t i = 0; i < mine.size(); i++) mineByName[Lower(NoExt(Fwd(mine[i].name)))] = i;
	std::map<std::string, std::string> destData;		// lower path -> contents
	for (size_t i = 0; i < destFiles.size(); i++) destData[Lower(Fwd(destFiles[i].first))] = destFiles[i].second;
	std::map<std::string, std::string> srcData;
	for (size_t i = 0; i < srcFiles.size(); i++) srcData[Lower(Fwd(srcFiles[i].first))] = srcFiles[i].second;

	std::string tag = Edit_CleanName(StemOf(src).c_str()); if (tag.empty()) tag = "copy";
	std::string added;							// shader text for the new file
	std::map<std::string, std::string> replacedBlocks;	// my shader name (lower) -> their block, for "replace mine"
	FileBundle_t out;
	std::set<std::string> outNames;
	int nAdded = 0, nReplaced = 0, nKept = 0, nImages = 0;
	std::string notes;
	int allAnswer = -1;
	for (size_t i = 0; i < theirs.size(); i++)
	{
		if (!pick.m_checked.count(Lower(theirs[i].name))) continue;
		SrcShader_t s = theirs[i];
		std::string key = Lower(NoExt(Fwd(s.name)));
		int answer = 2;
		bool bClash = mineByName.count(key) > 0;
		if (bClash)
		{
			if (allAnswer >= 0) answer = allAnswer;
			else
			{
				bool bAll = false;
				answer = AskClash(pParent, "'" + s.name + "' (from " + NameOf(src) + ")\n\nyour pk3 already has a shader of that name, in " + mine[mineByName[key]].file +
										   ".\n\nKeep mine: theirs is skipped.\nReplace mine: yours is overwritten with theirs.\nAdd theirs renamed: it comes in as " +
										   s.name + "_" + tag + "; point surfaces at it in the skin editor.", bAll);
				if (answer < 0) return;
				if (bAll) allAnswer = answer;
			}
		}
		if (bClash && answer == 0) { nKept++; continue; }

		// images it uses
		std::map<std::string, std::string> ren;
		if (pick.m_bCopyTex)
		{
			std::vector<std::string> imgs = ImagesIn(s.block);
			for (size_t k = 0; k < imgs.size(); k++)
			{
				std::string base = Lower(NoExt(imgs[k]));
				const char *ext[] = { ".tga", ".jpg", ".png" };
				for (int e = 0; e < 3; e++)
				{
					std::map<std::string, std::string>::const_iterator it = srcData.find(base + ext[e]);
					if (it == srcData.end()) continue;
					// does my pk3 (or the game) already have an image of that name, in any of the three formats?
					bool bSame = false, bOther = false;
					for (int f = 0; f < 3; f++)
					{
						std::map<std::string, std::string>::const_iterator d = destData.find(base + ext[f]);
						if (d != destData.end()) { if (f == e && d->second == it->second) bSame = true; else bOther = true; }
					}
					if (bSame) break;											// the very same image is there already
					std::set<std::string> none;
					if (!bOther && GameHasImage(base, none) && Lower(Fwd(Pk3_SourcePathOf((Edit_BaseFolder() + base + ext[e]).c_str()))) != Lower(src)) bOther = true;
					std::string target = base + ext[e];
					if (bOther)
					{
						// a different image of that name exists: bring theirs in under a new name, so mine stays as it is
						std::string nb = base + "_" + tag;
						ren[base] = nb;
						target = nb + ext[e];
					}
					if (!outNames.count(target)) { out.push_back(std::make_pair(target, it->second)); outNames.insert(target); nImages++; }
					break;
				}
			}
		}
		std::string block = ren.empty() ? s.block : RenameImages(s.block, ren);
		if (bClash && answer == 1) { replacedBlocks[key] = block; nReplaced++; }
		else
		{
			std::string name = bClash ? s.name + "_" + tag : s.name;
			added += name + "\n" + block + "\n\n";
			nAdded++;
		}
	}
	if (!added.empty())
	{
		std::string fname = "shaders/" + (dest.empty() ? Edit_ModelName() : Edit_CleanName(StemOf(dest).c_str())) + "_from_" + tag + ".shader";
		out.push_back(std::make_pair(fname, "// copied from " + NameOf(src) + " by ModView Mini-Studio\n\n" + added));
	}
	// "replace mine": rewrite my shader files with their block in place of mine
	if (!replacedBlocks.empty())
	{
		std::map<std::string, std::string> fileText;		// my file -> new text
		for (std::map<std::string, std::string>::const_iterator r = replacedBlocks.begin(); r != replacedBlocks.end(); ++r)
		{
			const SrcShader_t &m = mine[mineByName[r->first]];
			if (!fileText.count(m.file))
				fileText[m.file] = Shader_Check(ToLF(destData[Lower(Fwd(m.file))]), [](const std::string &) { return true; }).text;
			std::string &t = fileText[m.file];
			size_t at = t.find(m.name + "\n" + m.block);
			if (at != std::string::npos) t.replace(at + m.name.size() + 1, m.block.size(), r->second);
		}
		for (std::map<std::string, std::string>::const_iterator f = fileText.begin(); f != fileText.end(); ++f) out.push_back(std::make_pair(f->first, f->second));
	}
	if (out.empty()) { AfxMessageBox("Nothing to copy (every shader was kept as yours)."); return; }

	std::string what = std::to_string((long long)(nAdded + nReplaced)) + " shader(s) and " + std::to_string((long long)nImages) + " image(s)";
	int mode = dest.empty() ? PK3OUT_ADDON : PK3OUT_VERSION;
	std::string addon = (dest.empty() ? Edit_BaseFolder() + Edit_ModelName() : DirOf(dest) + "/" + StemOf(dest)) + "_shaders.pk3", report;
	if (!Pk3Out_Choose(pParent, "Save the copied shaders", what.c_str(), dest, addon, mode, addon)) return;
	bool ok = Pk3Out_Save(dest, out, mode, addon, report);
	char sCounts[160];
	sprintf(sCounts, "\n\nAdded %d, replaced %d, kept yours %d; %d image(s) copied.", nAdded, nReplaced, nKept, nImages);
	AfxMessageBox((report + (ok ? sCounts : "")).c_str(), ok ? MB_ICONINFORMATION : MB_ICONWARNING);
}
