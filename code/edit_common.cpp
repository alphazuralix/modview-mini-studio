// Filename:-	edit_common.cpp
//
// See edit_common.h
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "model.h"
#include "recolor.h"
#include "pk3.h"
#include "generic_stuff.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "text.h"
#include "shader.h"
#include "oldskins.h"
#include <math.h>
#include <algorithm>
#include <set>

extern bool g_bReportImageLoadErrors;								// r_image.cpp
extern int g_iQuietShaderWarnings;									// shader.cpp
extern bool ModView_MakeGLCurrent(void);							// modviewview.cpp
extern unsigned char *ScreenShot_GetRGBA(int iWidth, int iHeight);	// clipboard.cpp, malloc'd, caller frees (bottom row first)

// ============================================================================================ names

std::string Edit_ModelFolder(void)
{
	return Recolor_ModelFolder();
}

std::string Edit_ModelName(void)
{
	std::string f = Edit_ModelFolder();
	size_t n = f.find_last_of('/');
	std::string s = n == std::string::npos ? f : f.substr(n + 1);
	for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]);
	return s;
}

std::string Edit_ModelKey(void)
{
	ModelHandle_t h = Model_GetPrimaryHandle();
	if (!h || !ModelContainer_FindFromModelHandle(h)) return std::string();
	char b[32];
	sprintf(b, "#%d", (int)h);
	return std::string(Model_GetFilename(h)) + b;
}

std::string Edit_CleanName(const char *ps)
{
	std::string out;
	for (; ps && *ps; ps++)
	{
		unsigned char c = (unsigned char)*ps;
		if (isalnum(c) || c == '_') out += (char)tolower(c);
		else if (c == ' ' || c == '-') out += '_';
	}
	return out;
}

// ============================================================================================ pick-from-list box

namespace {

void PutWord(std::vector<WORD> &v, WORD w) { v.push_back(w); }
void PutStr(std::vector<WORD> &v, const wchar_t *s) { do { v.push_back(*s); } while (*s++); }
void Align4(std::vector<WORD> &v) { while ((v.size() * 2) % 4) v.push_back(0); }
void PutItem(std::vector<WORD> &v, DWORD style, short x, short y, short cx, short cy, WORD id, WORD cls, const wchar_t *text)
{
	Align4(v);
	PutWord(v, LOWORD(style)); PutWord(v, HIWORD(style));
	PutWord(v, 0); PutWord(v, 0);
	PutWord(v, x); PutWord(v, y); PutWord(v, cx); PutWord(v, cy);
	PutWord(v, id);
	PutWord(v, 0xFFFF); PutWord(v, cls);
	PutStr(v, text);
	PutWord(v, 0);
}

#define IDC_PK_FILTER	2001
#define IDC_PK_LIST		2002
#define IDC_PK_COUNT	2003

class CPickDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	CString							m_title, m_filter;
	const std::vector<std::string>	*m_items;
	std::vector<int>				m_shown;
	std::string						m_chosen;

	void Refill()
	{
		CString f; GetDlgItemText(IDC_PK_FILTER, f); f.MakeLower();
		CListBox *lb = (CListBox *)GetDlgItem(IDC_PK_LIST);
		lb->SetRedraw(FALSE);
		lb->ResetContent();
		m_shown.clear();
		const int MAXSHOWN = 4000;
		for (size_t i = 0; i < m_items->size(); i++)
		{
			CString low = (*m_items)[i].c_str(); low.MakeLower();
			if (!f.IsEmpty() && low.Find(f) < 0) continue;
			if ((int)m_shown.size() >= MAXSHOWN) break;
			lb->AddString((*m_items)[i].c_str());
			m_shown.push_back((int)i);
		}
		lb->SetRedraw(TRUE);
		CString c;
		if ((int)m_shown.size() >= MAXSHOWN) c.Format("first %d shown - type in the filter to narrow it down", MAXSHOWN);
		else c.Format("%d found", (int)m_shown.size());
		SetDlgItemText(IDC_PK_COUNT, c);
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		SetWindowText(m_title);
		SetDlgItemText(IDC_PK_FILTER, m_filter);
		Refill();
		{
			CAutoLayout::Growers_t g;
			g.push_back(std::make_pair((UINT)IDC_PK_LIST, 1.0f));
			if (!m_lay.Finish(this, "Dlg_Pick", g)) CenterWindow(GetParent());
		}
		GetDlgItem(IDC_PK_FILTER)->SetFocus();
		return FALSE;
	}
	afx_msg void OnFilter() { Refill(); }
	afx_msg void OnDblClk() { OnOK(); }
	virtual void OnOK()
	{
		CListBox *lb = (CListBox *)GetDlgItem(IDC_PK_LIST);
		int sel = lb->GetCurSel();
		if (sel < 0 || sel >= (int)m_shown.size()) { AfxMessageBox("Pick one from the list."); return; }
		m_chosen = (*m_items)[m_shown[sel]];
		CDialog::OnOK();
	}
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CPickDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_EN_CHANGE(IDC_PK_FILTER, OnFilter)
	ON_LBN_DBLCLK(IDC_PK_LIST, OnDblClk)
END_MESSAGE_MAP()

}	// anonymous namespace

bool PickFromList(CWnd *pParent, const char *psTitle, const std::vector<std::string> &items, const char *psFilter, std::string &out)
{
	std::vector<WORD> t;
	DWORD style = DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
	PutWord(t, LOWORD(style)); PutWord(t, HIWORD(style));
	PutWord(t, 0); PutWord(t, 0);
	PutWord(t, 5);
	PutWord(t, 0); PutWord(t, 0); PutWord(t, 300); PutWord(t, 220);
	PutWord(t, 0); PutWord(t, 0);
	PutStr(t, L"");
	PutWord(t, 8); PutStr(t, L"MS Shell Dlg");

	const DWORD C = WS_CHILD | WS_VISIBLE;
	PutItem(t, C | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 8, 8, 284, 13, IDC_PK_FILTER, 0x0081, L"");
	PutItem(t, C | WS_BORDER | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 8, 26, 284, 160, IDC_PK_LIST, 0x0083, L"");
	PutItem(t, C | SS_LEFT, 8, 194, 150, 10, IDC_PK_COUNT, 0x0082, L"");
	PutItem(t, C | WS_TABSTOP | BS_DEFPUSHBUTTON, 184, 198, 50, 14, IDOK, 0x0080, L"Use");
	PutItem(t, C | WS_TABSTOP | BS_PUSHBUTTON, 240, 198, 52, 14, IDCANCEL, 0x0080, L"Cancel");

	CPickDlg dlg;
	dlg.m_title = psTitle;
	dlg.m_filter = psFilter ? psFilter : "";
	dlg.m_items = &items;
	if (!dlg.InitModalIndirect((LPCDLGTEMPLATE)&t[0], pParent)) return false;
	if (dlg.DoModal() != IDOK) return false;
	out = dlg.m_chosen;
	return true;
}

// ============================================================================================ saving

static bool MakeDirs(const std::string &fullFilePath)
{
	for (size_t i = 0; i < fullFilePath.size(); i++)
	{
		if (fullFilePath[i] == '/' || fullFilePath[i] == '\\')
		{
			std::string dir = fullFilePath.substr(0, i);
			if (dir.size() > 2) CreateDirectoryA(dir.c_str(), NULL);
		}
	}
	return true;
}

static std::string BaseFolder(void)
{
	std::string b = Pk3_MountedGamedir();
	if (b.empty()) b = gamedir;
	for (size_t i = 0; i < b.size(); i++) if (b[i] == '\\') b[i] = '/';
	if (!b.empty() && b[b.size() - 1] != '/') b += '/';
	return b;
}

std::string Edit_BaseFolder(void) { return BaseFolder(); }

// ============================================================================================ complete skin packs

static std::string LowSlash(std::string s)
{
	for (size_t i = 0; i < s.size(); i++) s[i] = (s[i] == '\\') ? '/' : (char)tolower((unsigned char)s[i]);
	return s;
}

static bool IsGameArchive(const std::string &pk3Name)
{
	return LowSlash(pk3Name).compare(0, 6, "assets") == 0;		// assets0..3.pk3: the game's own files, never copied
}

// Where a file the pack might need comes from. Only the mod's own files are copied: the pk3 the model is read from (or
// loose files). The game's archives are never copied, and neither are files another mod puts on top of them.
enum { SRC_NONE = 0, SRC_GAME, SRC_MOD, SRC_OTHER };
static std::string s_strModPk3;		// lower-case name of the pk3 the model comes from ("" = the model is a loose file)

static int ReadPackFile(const std::string &rel, std::string &data, std::string *pSrcName = NULL)
{
	data.clear();
	std::string full = BaseFolder() + rel;
	FILE *f = fopen(full.c_str(), "rb");
	if (f) fclose(f);
	else
	{
		std::string src = Pk3_SourceOf(full.c_str());
		if (src.empty()) return SRC_NONE;
		if (pSrcName) *pSrcName = src;
		if (IsGameArchive(src)) return SRC_GAME;
		if (LowSlash(src) != s_strModPk3) return SRC_OTHER;
	}
	void *p = NULL;
	int len = LoadFile(full.c_str(), &p, false);
	if (len < 0 || !p) return SRC_NONE;
	data.assign((char *)p, len);
	free(p);
	return SRC_MOD;
}

// the image a skin / shader name points at: as written, or with the usual extensions
static int FindImage(const std::string &name, std::string &rel, std::string &data, std::string &srcName)
{
	std::string n = LowSlash(name);
	size_t dot = n.find_last_of('.');
	std::string stem = (dot != std::string::npos && n.find('/', dot) == std::string::npos) ? n.substr(0, dot) : n;
	const char *exts[] = { "", ".tga", ".jpg", ".png" };
	for (int i = 0; i < 4; i++)
	{
		rel = i == 0 ? n : stem + exts[i];
		if (i == 0 && rel == stem) continue;
		int src = ReadPackFile(rel, data, &srcName);
		if (src != SRC_NONE) return src;
	}
	return SRC_NONE;
}

// images a shader block uses (map / clampMap / animMap stages)
static void ShaderImages(const std::string &block, std::vector<std::string> &out)
{
	std::vector<std::string> tok;
	std::string cur;
	for (size_t i = 0; i <= block.size(); i++)
	{
		char c = i < block.size() ? block[i] : ' ';
		if (isspace((unsigned char)c) || c == '{' || c == '}') { if (!cur.empty()) tok.push_back(cur); cur.clear(); }
		else cur += c;
	}
	for (size_t i = 0; i + 1 < tok.size(); i++)
	{
		std::string k = LowSlash(tok[i]);
		if (k == "map" || k == "clampmap") { if (tok[i + 1][0] != '$' && tok[i + 1][0] != '*') out.push_back(tok[i + 1]); }
		else if (k == "animmap")
			for (size_t j = i + 2; j < tok.size() && tok[j].find('/') != std::string::npos; j++) out.push_back(tok[j]);
	}
}

// does this .shader text define the shader (its name at the start of a line, followed by a '{')?
static bool DefinesShader(const std::string &lowText, const std::string &lowName)
{
	size_t at = 0;
	while ((at = lowText.find(lowName, at)) != std::string::npos)
	{
		bool startOk = at == 0 || lowText[at - 1] == '\n' || lowText[at - 1] == '\r' || lowText[at - 1] == ' ' || lowText[at - 1] == '\t';
		size_t e = at + lowName.size();
		while (e < lowText.size() && isspace((unsigned char)lowText[e])) e++;
		if (startOk && e < lowText.size() && lowText[e] == '{' && (at + lowName.size() == lowText.size() || isspace((unsigned char)lowText[at + lowName.size()]) || lowText[at + lowName.size()] == '{'))
			return true;
		at += lowName.size();
	}
	return false;
}

int Bundle_CompleteForSkins(FileBundle_t &files, std::string &strSummary, size_t &uBytes)
{
	strSummary.clear();
	uBytes = 0;
	std::set<std::string> have;
	std::vector<size_t> skins;
	for (size_t i = 0; i < files.size(); i++)
	{
		std::string l = LowSlash(files[i].first);
		have.insert(l);
		if (l.size() > 5 && l.compare(l.size() - 5, 5, ".skin") == 0) skins.push_back(i);
	}
	if (skins.empty() || !Model_GetPrimaryHandle()) return 0;

	// the mod = the pk3 the model is read from
	std::string modelRel = LowSlash(Model_GetFilename(Model_GetPrimaryHandle()));
	s_strModPk3 = LowSlash(Pk3_SourceOf((BaseFolder() + modelRel).c_str()));
	std::string folder = modelRel.substr(0, modelRel.find_last_of('/') + 1);					// models/players/x/
	std::string modelName = folder.size() > 1 ? folder.substr(0, folder.size() - 1) : folder;
	modelName = modelName.substr(modelName.find_last_of('/') + 1);								// x

	size_t before = files.size();
	std::set<std::string> fromGame, fromOther;
	auto add = [&](const std::string &rel, const std::string &data)
	{
		std::string l = LowSlash(rel);
		if (have.count(l)) return;
		have.insert(l);
		files.push_back(std::make_pair(rel, data));
		uBytes += data.size();
	};
	auto take = [&](const std::string &rel, int src, const std::string &data, const std::string &srcName)
	{
		if (src == SRC_MOD) add(rel, data);
		else if (src == SRC_GAME) fromGame.insert(rel);
		else if (src == SRC_OTHER) fromOther.insert(rel + "  (" + srcName + ")");
	};

	{	// the model itself
		std::string data, srcName;
		take(modelRel, ReadPackFile(modelRel, data, &srcName), data, srcName);
	}

	// what the skins use: images, and shaders (and their images)
	std::set<std::string> shaderNames, images;
	for (size_t s = 0; s < skins.size(); s++)
	{
		const std::string &txt = files[skins[s]].second;
		size_t pos = 0;
		while (pos < txt.size())
		{
			size_t e = txt.find('\n', pos);
			std::string line = txt.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
			pos = e == std::string::npos ? txt.size() : e + 1;
			size_t c = line.find(',');
			if (c == std::string::npos) continue;
			std::string tex = line.substr(c + 1);
			while (!tex.empty() && isspace((unsigned char)tex[tex.size() - 1])) tex.erase(tex.size() - 1);
			while (!tex.empty() && isspace((unsigned char)tex[0])) tex.erase(0, 1);
			if (tex.empty() || tex[0] == '*') continue;
			std::string noExt = LowSlash(tex);
			size_t dot = noExt.find_last_of('.');
			if (dot != std::string::npos && noExt.find('/', dot) == std::string::npos) noExt = noExt.substr(0, dot);
			std::string block;
			if (Shader_GetBlockText(noExt.c_str(), block))
			{
				shaderNames.insert(noExt);
				std::vector<std::string> v; ShaderImages(block, v);
				for (size_t k = 0; k < v.size(); k++) images.insert(LowSlash(v[k]));
			}
			images.insert(LowSlash(tex));
		}
	}
	// shader files already in the bundle (made in the shader editor, or by a recolor export) use images too
	for (size_t i = 0; i < before; i++)
	{
		std::string l = LowSlash(files[i].first);
		if (l.size() > 7 && l.compare(l.size() - 7, 7, ".shader") == 0)
		{
			std::vector<std::string> v; ShaderImages(files[i].second, v);
			for (size_t k = 0; k < v.size(); k++) images.insert(LowSlash(v[k]));
		}
	}
	for (std::set<std::string>::const_iterator it = images.begin(); it != images.end(); ++it)
	{
		std::string rel, data, srcName;
		int src = FindImage(*it, rel, data, srcName);
		take(rel, src, data, srcName);
	}

	// .shader files that define those shaders: the mod's own are copied whole; ones from other mods are only reported
	if (!shaderNames.empty())
	{
		std::vector< std::pair<std::string, std::string> > list;
		Pk3_ListEntries(".shader", list);
		std::set<std::string> rels;
		for (size_t i = 0; i < list.size(); i++) if (!IsGameArchive(list[i].second)) rels.insert(LowSlash(list[i].first));
		WIN32_FIND_DATAA fd;
		HANDLE h = ::FindFirstFileA((BaseFolder() + "shaders/*.shader").c_str(), &fd);
		if (h != INVALID_HANDLE_VALUE)
		{
			do { rels.insert(LowSlash(std::string("shaders/") + fd.cFileName)); } while (::FindNextFileA(h, &fd));
			::FindClose(h);
		}
		for (std::set<std::string>::const_iterator it = rels.begin(); it != rels.end(); ++it)
		{
			if (have.count(*it)) continue;
			std::string data, srcName;
			int src = ReadPackFile(*it, data, &srcName);
			if (src == SRC_NONE || src == SRC_GAME) continue;
			if (src == SRC_OTHER)
			{
				// read it just to see whether it matters to this skin
				void *p = NULL;
				int len = LoadFile((BaseFolder() + *it).c_str(), &p, false);
				if (len < 0 || !p) continue;
				data.assign((char *)p, len);
				free(p);
			}
			std::string low = LowSlash(data);
			for (std::set<std::string>::const_iterator n = shaderNames.begin(); n != shaderNames.end(); ++n)
				if (DefinesShader(low, *n)) { take(*it, src, data, srcName); break; }
		}
	}

	// the model's settings and voice: <folder>*.cfg (sounds, animation) and sound/chars/<model>/ from the mod's pk3
	if (!s_strModPk3.empty())
	{
		const char *exts[] = { ".cfg", ".mp3", ".wav", ".ogg" };
		std::string soundDir = "sound/chars/" + modelName + "/";
		for (int x = 0; x < 4; x++)
		{
			std::vector< std::pair<std::string, std::string> > list;
			Pk3_ListEntries(exts[x], list);
			for (size_t i = 0; i < list.size(); i++)
			{
				if (LowSlash(list[i].second) != s_strModPk3) continue;
				std::string l = LowSlash(list[i].first);
				bool bCfg = x == 0 && l.compare(0, folder.size(), folder) == 0 && l.find('/', folder.size()) == std::string::npos;
				bool bSnd = l.compare(0, soundDir.size(), soundDir) == 0;
				if (!bCfg && !bSnd) continue;
				std::string data;
				if (ReadPackFile(list[i].first, data) == SRC_MOD) add(list[i].first, data);
			}
		}
	}

	// a menu picture for each skin (the game's character menu only lists skins that have icon_<name>): the skin's own,
	// else a copy of the mod's icon_default
	std::string iconNote;
	for (size_t s = 0; s < skins.size(); s++)
	{
		std::string l = LowSlash(files[skins[s]].first);
		size_t sl = l.find_last_of('/');
		std::string dir = l.substr(0, sl + 1), file = l.substr(sl + 1);
		if (file.compare(0, 6, "model_") != 0) continue;
		std::string name = file.substr(6, file.size() - 6 - 5);
		const char *ext[] = { ".tga", ".jpg", ".png" };
		bool bDone = false;
		for (int k = 0; k < 3 && !bDone; k++) if (have.count(dir + "icon_" + name + ext[k])) bDone = true;
		for (int k = 0; k < 3 && !bDone; k++)
		{
			std::string data;
			if (ReadPackFile(dir + "icon_" + name + ext[k], data) == SRC_MOD) { add(dir + "icon_" + name + ext[k], data); bDone = true; }
		}
		for (int k = 0; k < 3 && !bDone; k++)
		{
			std::string data;
			if (ReadPackFile(dir + "icon_default" + ext[k], data) == SRC_MOD)
			{
				add(dir + "icon_" + name + ext[k], data);
				iconNote += "The menu picture icon_" + name + ext[k] + " is a copy of the mod's icon_default; 'New menu entry' makes one of this skin.\n";
				bDone = true;
			}
		}
		if (!bDone) iconNote += "No menu picture for '" + name + "' (the mod has no icon_default to copy): use 'New menu entry' so the skin shows in the character menu.\n";
	}

	int n = (int)(files.size() - before);
	std::string list;
	for (size_t i = before; i < files.size() && i < before + 12; i++) list += "   " + files[i].first + "\n";
	if (files.size() > before + 12) list += "   ...\n";
	char b[200];
	sprintf(b, "%d file(s) from %.120s, %.1f MB", n, s_strModPk3.empty() ? "the mod's loose files" : s_strModPk3.c_str(), uBytes / (1024.0 * 1024.0));
	strSummary = std::string(b) + ":\n" + list;
	if (!fromGame.empty()) { sprintf(b, "%d file(s) it uses come with the game itself and are not copied.\n", (int)fromGame.size()); strSummary += b; }
	if (!fromOther.empty())
	{
		strSummary += "Not copied, because another mod provides them (the game's own version is used without it):\n";
		int k = 0;
		for (std::set<std::string>::const_iterator it = fromOther.begin(); it != fromOther.end() && k < 5; ++it, ++k) strSummary += "   " + *it + "\n";
		if (fromOther.size() > 5) strSummary += "   ...\n";
	}
	strSummary += iconNote;
	return n;
}

bool Pk3Target_IsAllowed(const char *psPath, std::string &strWhy)
{
	strWhy.clear();
	std::string p = psPath ? psPath : "";
	size_t sl = p.find_last_of("/\\");
	std::string name = sl == std::string::npos ? p : p.substr(sl + 1);
	for (size_t i = 0; i < name.size(); i++) name[i] = (char)tolower((unsigned char)name[i]);
	if (name.compare(0, 6, "assets") == 0)
	{
		strWhy = "That name belongs to the game's own archives; pick a different name.";
		return false;
	}
	if (Pk3_IsMountedFile(psPath))
	{
		strWhy = "ModView is reading models from that pk3 right now. Replacing it would throw away everything else in it "
				 "(the model the edit came from, for one). Pick a new name.";
		return false;
	}
	return true;
}

void Pk3Target_Written(const char *psPath)
{
	extern void KillAllShaderFiles(void);		// shader.cpp: the new pk3's shaders count from now on (shader checks, fixes)
	KillAllShaderFiles();
	std::string base = Pk3_MountedGamedir();
	if (base.empty() || !psPath) return;
	std::string p = psPath;
	for (size_t i = 0; i < p.size(); i++) { if (p[i] == '\\') p[i] = '/'; p[i] = (char)tolower((unsigned char)p[i]); }
	if (p.compare(0, base.size(), base) == 0 && p.find('/', base.size()) == std::string::npos) Pk3_Rescan();
}

bool Bundle_Save(CWnd *pParent, const char *psDefaultPk3Name, const FileBundle_t &filesIn, std::string &report)
{
	FileBundle_t files = filesIn;
	report.clear();
	if (files.empty()) { report = "Nothing to save."; return false; }

	std::string base = BaseFolder();
	if (base.empty()) { report = "ModView does not know the game's base folder yet. Open a model first."; return false; }

	std::string list;
	for (size_t i = 0; i < files.size() && i < 10; i++) list += "   " + files[i].first + "\n";
	if (files.size() > 10) list += "   ...\n";

	CString msg;
	msg.Format("Save these %d file(s)?\n\n%s\n"
			   "YES  = put them in a NEW pk3 (recommended, nothing that exists is touched)\n"
			   "NO   = save them as loose files in the base folder\n"
			   "CANCEL = don't save",
			   (int)files.size(), list.c_str());
	int r = ::MessageBox(pParent ? pParent->m_hWnd : NULL, msg, "Save", MB_YESNOCANCEL | MB_ICONQUESTION);
	if (r == IDCANCEL) { report = "Not saved."; return false; }

	if (r == IDYES)
	{
		// a skin on its own only works while the mod it belongs to is installed too: offer a pack that stands alone
		{
			FileBundle_t full = files;
			std::string summary;
			size_t bytes = 0;
			if (Bundle_CompleteForSkins(full, summary, bytes) > 0)
			{
				CString q;
				q.Format("Make it a complete pack that works on its own?\n\nIt would add what the skin needs from the mod: %s\n"
						 "YES = complete pack (works even without the original mod pk3)\n"
						 "NO = only the file(s) above (the original mod pk3 must stay installed)\n"
						 "CANCEL = don't save", summary.c_str());
				int a = ::MessageBox(pParent ? pParent->m_hWnd : NULL, q, "Complete pack?", MB_YESNOCANCEL | MB_ICONQUESTION);
				if (a == IDCANCEL) { report = "Not saved."; return false; }
				if (a == IDYES)
				{
					files = full;
					list.clear();
					for (size_t i = 0; i < files.size() && i < 10; i++) list += "   " + files[i].first + "\n";
					if (files.size() > 10) { char b[64]; sprintf(b, "   ... (%d files in all)\n", (int)files.size()); list += b; }
				}
			}
		}
		CString dir = base.c_str(); dir.Replace('/', '\\');
		CFileDialog dlg(FALSE, "pk3", psDefaultPk3Name, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR, "pk3 files (*.pk3)|*.pk3||", pParent);
		dlg.m_ofn.lpstrInitialDir = dir;
		if (dlg.DoModal() != IDOK) { report = "Not saved."; return false; }
		CString path = dlg.GetPathName();

		// never overwrite the game's own archives, or a pk3 the model is being read from
		std::string why;
		if (!Pk3Target_IsAllowed(path, why)) { report = why; return false; }
		std::string err;
		if (!Zip_WriteFiles(path, files, err)) { report = err.empty() ? "Writing the pk3 failed." : err; return false; }
		Pk3Target_Written(path);
		report = std::string("Saved ") + (LPCSTR)path + "\n\n" + list;
		if (!MenuIcons_LastReport().empty()) report += "\n" + MenuIcons_LastReport();
		return true;
	}

	// loose files
	std::string exists;
	for (size_t i = 0; i < files.size(); i++)
	{
		FILE *f = fopen((base + files[i].first).c_str(), "rb");
		if (f) { fclose(f); exists += "   " + files[i].first + "\n"; }
	}
	if (!exists.empty())
	{
		CString m2;
		m2.Format("These files already exist and would be REPLACED (this can't be undone):\n\n%s\nReplace them?", exists.c_str());
		if (::MessageBox(pParent ? pParent->m_hWnd : NULL, m2, "Replace files?", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
		{ report = "Not saved."; return false; }
	}
	for (size_t i = 0; i < files.size(); i++)
	{
		std::string full = base + files[i].first;
		MakeDirs(full);
		if (!File_WriteSafe(full.c_str(), files[i].second.data(), files[i].second.size())) { report = "Could not write " + full + "\n(no permission, or the disk is full)"; return false; }
	}
	report = std::string("Saved as loose files under ") + base + "\n\n" + list;
	return true;
}

// ============================================================================================ menu icon

// The model as shown now, cut to its outline and shrunk to iSize x iSize RGBA (top row first, alpha = coverage).
static bool Icon_RenderRGBA(int iSize, std::vector<unsigned char> &out)
{
	out.clear();
	if (!ModView_MakeGLCurrent()) return false;

	// the viewport is the biggest we can read back; use as much of it as possible (up to 512) for a smooth shrink
	int S = g_iScreenWidth < g_iScreenHeight ? g_iScreenWidth : g_iScreenHeight;
	if (S > 512) S = 512;
	S &= ~1;
	if (S < iSize) return false;

	// no selection highlight in the picture
	ModelContainer_t *c = ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle());
	int iSurfHL = 0, iBoneHL = 0;
	if (c)
	{
		iSurfHL = c->iSurfaceHighlightNumber; iBoneHL = c->iBoneHighlightNumber;
		c->iSurfaceHighlightNumber = iITEMHIGHLIGHT_NONE; c->iBoneHighlightNumber = iITEMHIGHLIGHT_NONE;
	}
	unsigned char *px = ScreenShot_GetRGBA(S, S);
	if (c) { c->iSurfaceHighlightNumber = iSurfHL; c->iBoneHighlightNumber = iBoneHL; }
	if (!px) return false;

	// px is bottom row first. Find the model's bounding box (top-down rows), then make it a square with a small margin.
	int minX = S, minY = S, maxX = -1, maxY = -1;
	for (int row = 0; row < S; row++)
		for (int x = 0; x < S; x++)
		{
			const unsigned char *p = px + ((S - 1 - row) * S + x) * 4;
			if (p[3] > 16) { if (x < minX) minX = x; if (x > maxX) maxX = x; if (row < minY) minY = row; if (row > maxY) maxY = row; }
		}
	if (maxX < 0) { free(px); return false; }
	float bw = (float)(maxX - minX + 1), bh = (float)(maxY - minY + 1);
	float side = (bw > bh ? bw : bh) * 1.10f;
	float x0 = (minX + maxX + 1) * 0.5f - side * 0.5f, y0 = (minY + maxY + 1) * 0.5f - side * 0.5f;
	float step = side / iSize;

	out.resize(iSize * iSize * 4);
	for (int y = 0; y < iSize; y++)
		for (int x = 0; x < iSize; x++)
		{
			int ix0 = (int)floorf(x0 + x * step), ix1 = (int)ceilf(x0 + (x + 1) * step);
			int iy0 = (int)floorf(y0 + y * step), iy1 = (int)ceilf(y0 + (y + 1) * step);
			if (ix1 <= ix0) ix1 = ix0 + 1;
			if (iy1 <= iy0) iy1 = iy0 + 1;
			long sumR = 0, sumG = 0, sumB = 0, sumA = 0, n = 0;
			for (int sy = iy0; sy < iy1; sy++)
				for (int sx = ix0; sx < ix1; sx++)
				{
					n++;
					if (sx < 0 || sy < 0 || sx >= S || sy >= S) continue;		// outside the picture counts as empty
					const unsigned char *p = px + ((S - 1 - sy) * S + sx) * 4;
					sumR += p[0] * p[3]; sumG += p[1] * p[3]; sumB += p[2] * p[3]; sumA += p[3];
				}
			unsigned char *o = &out[(y * iSize + x) * 4];
			if (sumA > 0) { o[0] = (unsigned char)(sumR / sumA); o[1] = (unsigned char)(sumG / sumA); o[2] = (unsigned char)(sumB / sumA); }
			else { o[0] = o[1] = o[2] = 0; }
			o[3] = (unsigned char)(n ? sumA / n : 0);
		}
	free(px);
	ModelList_ForceRedraw();
	return true;
}

bool Icon_RenderTGA(int iSize, std::string &tga)
{
	std::vector<unsigned char> out;
	tga.clear();
	if (!Icon_RenderRGBA(iSize, out)) return false;
	tga = Tga_FromRGBA(out, iSize, iSize);
	return !tga.empty();
}

// The menu picture the way the game's own icons are: a JPG (the tutorials and the stock icons use icon_<skin>.jpg),
// the model on a black background.
bool Icon_RenderJPG(int iSize, std::string &jpg)
{
	std::vector<unsigned char> out;
	jpg.clear();
	if (!Icon_RenderRGBA(iSize, out)) return false;
	// the 3D view lights models dimly; the game's own menu pictures are bright portraits. Lift the picture so its
	// brightest parts (the 98th percentile, ignoring a few hot pixels) come near white, at most 3x.
	{
		std::vector<int> lum;
		for (size_t i = 0; i < out.size(); i += 4)
			if (out[i + 3] > 128) lum.push_back((std::max)((std::max)(out[i], out[i + 1]), out[i + 2]));
		if (!lum.empty())
		{
			std::sort(lum.begin(), lum.end());
			int p98 = lum[lum.size() * 98 / 100];
			float gain = p98 > 0 ? 235.0f / p98 : 1.0f;
			if (gain > 3.0f) gain = 3.0f;
			if (gain > 1.0f)
				for (size_t i = 0; i < out.size(); i += 4)
					for (int c = 0; c < 3; c++) { int v = (int)(out[i + c] * gain + 0.5f); out[i + c] = (unsigned char)(v > 255 ? 255 : v); }
		}
	}
	// on black, edges blended by how much of the pixel the model covers
	for (size_t i = 0; i < out.size(); i += 4)
	{
		unsigned a = out[i + 3];
		out[i] = (unsigned char)(out[i] * a / 255); out[i + 1] = (unsigned char)(out[i + 1] * a / 255); out[i + 2] = (unsigned char)(out[i + 2] * a / 255);
		out[i + 3] = 255;
	}
	jpg = Jpg_FromRGBA(out, iSize, iSize);
	return !jpg.empty();
}

// ---- JPG writing through GDI+ (part of Windows), baseline (not progressive), as the game's loader wants

#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

bool GdiPlus_Ready(void)
{
	static int s_state = 0;		// 0 not tried, 1 ok, -1 failed
	if (s_state == 0)
	{
		Gdiplus::GdiplusStartupInput in;
		ULONG_PTR token = 0;
		s_state = Gdiplus::GdiplusStartup(&token, &in, NULL) == Gdiplus::Ok ? 1 : -1;	// left running until exit
	}
	return s_state == 1;
}

static bool JpegEncoder(CLSID &clsid)
{
	UINT n = 0, size = 0;
	if (Gdiplus::GetImageEncodersSize(&n, &size) != Gdiplus::Ok || !size) return false;
	std::vector<BYTE> buf(size);
	Gdiplus::ImageCodecInfo *info = (Gdiplus::ImageCodecInfo *)&buf[0];
	if (Gdiplus::GetImageEncoders(n, size, info) != Gdiplus::Ok) return false;
	for (UINT i = 0; i < n; i++) if (wcscmp(info[i].MimeType, L"image/jpeg") == 0) { clsid = info[i].Clsid; return true; }
	return false;
}

static bool EncoderFor(const wchar_t *mime, CLSID &clsid)
{
	UINT n = 0, size = 0;
	if (Gdiplus::GetImageEncodersSize(&n, &size) != Gdiplus::Ok || !size) return false;
	std::vector<BYTE> buf(size);
	Gdiplus::ImageCodecInfo *info = (Gdiplus::ImageCodecInfo *)&buf[0];
	if (Gdiplus::GetImageEncoders(n, size, info) != Gdiplus::Ok) return false;
	for (UINT i = 0; i < n; i++) if (wcscmp(info[i].MimeType, mime) == 0) { clsid = info[i].Clsid; return true; }
	return false;
}

bool Jpg_DecodeWindows(const unsigned char *data, int len, unsigned char **pic, int *width, int *height)
{
	*pic = NULL;
	if (!data || len <= 0 || !GdiPlus_Ready()) return false;
	HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, len);
	if (!mem) return false;
	void *p = GlobalLock(mem);
	if (!p) { GlobalFree(mem); return false; }
	memcpy(p, data, len);
	GlobalUnlock(mem);
	IStream *stream = NULL;
	if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &stream))) { GlobalFree(mem); return false; }
	{
		Gdiplus::Bitmap bmp(stream);		// has to be gone before the stream is
		int w = (int)bmp.GetWidth(), h = (int)bmp.GetHeight();
		Gdiplus::BitmapData bd;
		Gdiplus::Rect r(0, 0, w, h);
		if (bmp.GetLastStatus() == Gdiplus::Ok && w > 0 && h > 0 && (__int64)w * h <= 8192 * 8192
			&& bmp.LockBits(&r, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bd) == Gdiplus::Ok)
		{
			unsigned char *out = (unsigned char *)malloc((size_t)w * h * 4);
			for (int y = 0; out && y < h; y++)
			{
				const unsigned char *s = (const unsigned char *)bd.Scan0 + y * bd.Stride;
				unsigned char *d = out + (size_t)y * w * 4;
				for (int x = 0; x < w; x++, s += 4, d += 4) { d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = 255; }
			}
			bmp.UnlockBits(&bd);
			if (out) { *pic = out; *width = w; *height = h; }
		}
	}
	stream->Release();
	return *pic != NULL;
}

// PNG with alpha, through GDI+
std::string Png_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h)
{
	std::string result;
	if (w <= 0 || h <= 0 || (int)rgba.size() < w * h * 4 || !GdiPlus_Ready()) return result;
	CLSID clsid;
	if (!EncoderFor(L"image/png", clsid)) return result;
	Gdiplus::Bitmap bmp(w, h, PixelFormat32bppARGB);
	Gdiplus::Rect r(0, 0, w, h);
	Gdiplus::BitmapData bd;
	if (bmp.LockBits(&r, Gdiplus::ImageLockModeWrite, PixelFormat32bppARGB, &bd) != Gdiplus::Ok) return result;
	for (int y = 0; y < h; y++)
	{
		unsigned char *d = (unsigned char *)bd.Scan0 + y * bd.Stride;
		const unsigned char *s = &rgba[(size_t)y * w * 4];
		for (int x = 0; x < w; x++) { d[x*4] = s[x*4 + 2]; d[x*4 + 1] = s[x*4 + 1]; d[x*4 + 2] = s[x*4]; d[x*4 + 3] = s[x*4 + 3]; }
	}
	bmp.UnlockBits(&bd);
	IStream *stream = NULL;
	if (FAILED(::CreateStreamOnHGlobal(NULL, TRUE, &stream))) return result;
	if (bmp.Save(stream, &clsid, NULL) == Gdiplus::Ok)
	{
		HGLOBAL hg = NULL;
		if (SUCCEEDED(::GetHGlobalFromStream(stream, &hg)))
		{
			STATSTG st; stream->Stat(&st, STATFLAG_NONAME);
			const char *p = (const char *)::GlobalLock(hg);
			if (p) { result.assign(p, (size_t)st.cbSize.QuadPart); ::GlobalUnlock(hg); }
		}
	}
	stream->Release();
	return result;
}

std::string Jpg_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h, int iQuality)
{
	std::string result;
	if (w <= 0 || h <= 0 || (int)rgba.size() < w * h * 4 || !GdiPlus_Ready()) return result;
	CLSID clsid;
	if (!JpegEncoder(clsid)) return result;
	{
		Gdiplus::Bitmap bmp(w, h, PixelFormat24bppRGB);
		Gdiplus::Rect r(0, 0, w, h);
		Gdiplus::BitmapData bd;
		if (bmp.LockBits(&r, Gdiplus::ImageLockModeWrite, PixelFormat24bppRGB, &bd) != Gdiplus::Ok) return result;
		for (int y = 0; y < h; y++)
		{
			unsigned char *d = (unsigned char *)bd.Scan0 + y * bd.Stride;
			const unsigned char *s = &rgba[(size_t)y * w * 4];
			for (int x = 0; x < w; x++) { d[x*3] = s[x*4 + 2]; d[x*3 + 1] = s[x*4 + 1]; d[x*3 + 2] = s[x*4]; }
		}
		bmp.UnlockBits(&bd);

		IStream *stream = NULL;
		if (FAILED(::CreateStreamOnHGlobal(NULL, TRUE, &stream))) return result;
		Gdiplus::EncoderParameters ep;
		ULONG q = (ULONG)iQuality;
		ep.Count = 1;
		ep.Parameter[0].Guid = Gdiplus::EncoderQuality;
		ep.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
		ep.Parameter[0].NumberOfValues = 1;
		ep.Parameter[0].Value = &q;
		if (bmp.Save(stream, &clsid, &ep) == Gdiplus::Ok)
		{
			HGLOBAL hg = NULL;
			if (SUCCEEDED(::GetHGlobalFromStream(stream, &hg)))
			{
				STATSTG st; stream->Stat(&st, STATFLAG_NONAME);
				const char *p = (const char *)::GlobalLock(hg);
				if (p) { result.assign(p, (size_t)st.cbSize.QuadPart); ::GlobalUnlock(hg); }
			}
		}
		stream->Release();
	}
	return result;
}


// ============================================================================================ menu pictures

static int s_iMenuIconsOff = 0;
static std::string s_menuIconsReport;
MenuIconsOff::MenuIconsOff() { s_iMenuIconsOff++; }
MenuIconsOff::~MenuIconsOff() { s_iMenuIconsOff--; }
bool MenuIcons_Enabled(void) { return AfxGetApp()->GetProfileInt("Settings", "MenuIcons", 1) != 0; }
void MenuIcons_SetEnabled(bool bOn) { AfxGetApp()->WriteProfileInt("Settings", "MenuIcons", bOn ? 1 : 0); }
std::string MenuIcons_LastReport(void) { return s_menuIconsReport; }

static std::string MI_Low(std::string s) { for (size_t i = 0; i < s.size(); i++) { s[i] = (char)tolower((unsigned char)s[i]); if (s[i] == '\\') s[i] = '/'; } return s; }

// a .skin's surface,shader pairs the way ModView reads them (comments, spaces and lines without a comma left out)
static StringPairVector_t MI_ParseSkin(const std::string &text)
{
	StringPairVector_t out;
	std::string line;
	for (size_t i = 0; i <= text.size(); i++)
	{
		char ch = i < text.size() ? text[i] : '\n';
		if (ch != '\n' && ch != '\r') { if (ch != ' ' && ch != '\t') line += (char)tolower((unsigned char)ch); continue; }
		size_t cm = line.find("//"); if (cm != std::string::npos) line.erase(cm);
		size_t c = line.find(',');
		if (c != std::string::npos && c > 0 && line[0] != '*' && c + 1 < line.size()) out.push_back(StringPairVector_t::value_type(line.substr(0, c), line.substr(c + 1)));
		line.clear();
	}
	return out;
}

// renders the model on screen in one skin (a skin ModView knows, or the given pairs) and puts the view back as it was
static bool MI_RenderSkin(ModelContainer_t *c, const std::string &key, const StringPairVector_t *pPairs, std::string &jpg)
{
	std::string prevSkin = c->strCurrentSkinFile, prevHead = c->strCurrentPartSkin_Head, prevTorso = c->strCurrentPartSkin_Torso, prevLower = c->strCurrentPartSkin_Lower;
	bool bPrev = g_bReportImageLoadErrors;
	g_bReportImageLoadErrors = false;
	g_iQuietShaderWarnings++;
	Recolor_Suspend(true);		// a skin that exists is pictured as it is, not with the layers being worked on
	if (pPairs) { c->OldSkinSets["~menuicon"] = *pPairs; OldSkins_Apply(c, "~menuicon"); }
	else OldSkins_Apply(c, key.c_str());
	bool ok = Icon_RenderJPG(128, jpg);
	c->OldSkinSets.erase("~menuicon");
	if (!prevSkin.empty() && c->OldSkinSets.find(prevSkin) != c->OldSkinSets.end())
	{
		OldSkins_Apply(c, prevSkin.c_str());
		if (!prevHead.empty()) OldSkins_Apply(c, prevHead.c_str());
		if (!prevTorso.empty()) OldSkins_Apply(c, prevTorso.c_str());
		if (!prevLower.empty()) OldSkins_Apply(c, prevLower.c_str());
	}
	else { c->MaterialBinds.clear(); c->MaterialShaders.clear(); c->strCurrentSkinFile.clear(); OldSkins_ApplyDefault(c); }
	g_bReportImageLoadErrors = bPrev;
	Recolor_Suspend(false);
	g_iQuietShaderWarnings--;
	Recolor_InvalidateMapping();
	ModelList_ForceRedraw();
	return ok;
}

// the menu picture of one skin of the model on screen ("default", "blue" ...), whatever skin is shown now
bool MenuIcons_RenderSkin(const std::string &skin, std::string &jpg)
{
	ModelContainer_t *c = ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle());
	if (!c) return false;
	std::string s = MI_Low(skin), key;
	if (c->OldSkinSets.count(s)) key = s; else if (c->OldSkinSets.count("model_" + s)) key = "model_" + s;
	if (key.empty()) return Icon_RenderJPG(128, jpg);	// not a skin ModView knows (one being made): as shown
	return MI_RenderSkin(c, key, NULL, jpg);
}

int MenuIcons_AddMissing(FileBundle_t &files)
{
	s_menuIconsReport.clear();
	if (s_iMenuIconsOff > 0 || !MenuIcons_Enabled()) return 0;

	std::set<std::string> have;		// lower case paths in the bundle
	for (size_t i = 0; i < files.size(); i++) have.insert(MI_Low(files[i].first));
	const char *exts[] = { ".jpg", ".tga", ".png", ".jpeg" };
	ModelContainer_t *c = ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle());
	std::string onScreen = c ? MI_Low(Edit_ModelFolder()) : "";
	std::string base = Edit_BaseFolder();
	int nAdded = 0;
	std::string added, skipped;

	const size_t nFiles = files.size();
	for (size_t i = 0; i < nFiles; i++)
	{
		std::string path = files[i].first; for (size_t k = 0; k < path.size(); k++) if (path[k] == '\\') path[k] = '/';
		std::string low = MI_Low(path);
		size_t sl = low.find_last_of('/');
		if (sl == std::string::npos) continue;
		std::string dir = path.substr(0, sl), name = low.substr(sl + 1);
		if (name.size() <= 11 || name.compare(0, 6, "model_") != 0 || name.compare(name.size() - 5, 5, ".skin") != 0 || name == "model_menu.skin") continue;
		std::string skin = name.substr(6, name.size() - 11);
		std::string iconLow = MI_Low(dir) + "/icon_" + skin;
		bool bHas = false;
		for (int e = 0; e < 4 && !bHas; e++) bHas = have.count(iconLow + exts[e]) || FileExists((base + iconLow + exts[e]).c_str());
		if (bHas) continue;

		if (MI_Low(dir) != onScreen) { skipped += "  " + name + " (another model than the one on screen)\n"; continue; }
		// a skin ModView already knows is shown as it is; one that only exists in this save is put on from its text,
		// unless it points at pictures that aren't in the game yet (they'd come out blank)
		std::string key;
		if (c->OldSkinSets.count(skin)) key = skin; else if (c->OldSkinSets.count("model_" + skin)) key = "model_" + skin;
		StringPairVector_t pairs;
		if (key.empty())
		{
			pairs = MI_ParseSkin(files[i].second);
			bool bNew = false;
			for (size_t p = 0; p < pairs.size() && !bNew; p++)
			{
				std::string sh = MI_Low(pairs[p].second);
				size_t d = sh.find_last_of('.'); if (d != std::string::npos && d > sh.find_last_of('/')) sh.erase(d);
				for (int e = 0; e < 4 && !bNew; e++) bNew = have.count(sh + exts[e]) && !FileExists((base + sh + exts[e]).c_str());
			}
			if (pairs.empty() || bNew) { skipped += "  " + name + " (its textures are only in this pk3; take its picture once it is installed)\n"; continue; }
		}
		std::string jpg;
		if (!MI_RenderSkin(c, key, key.empty() ? &pairs : NULL, jpg)) { skipped += "  " + name + " (the picture could not be taken)\n"; continue; }
		files.push_back(std::make_pair(dir + "/icon_" + skin + ".jpg", jpg));
		have.insert(iconLow + ".jpg");
		added += "  icon_" + skin + ".jpg\n";
		nAdded++;
	}
	if (nAdded) s_menuIconsReport += "Menu pictures added (the character menu lists a skin only when it has one):\n" + added;
	if (!skipped.empty()) s_menuIconsReport += "No menu picture made for:\n" + skipped;
	return nAdded;
}
