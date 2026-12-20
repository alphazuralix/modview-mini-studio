// Filename:-	pk3browser.cpp
//
// "Open from pk3" dialog, plus the Windows right-click entry for .pk3 files.
//

#include "stdafx.h"
#include "ui_layout.h"
#include "includes.h"
#include "ModView.h"
#include "MainFrm.h"
#include "pk3.h"
#include "recolor_ui.h"
#include "skeleton.h"
#include <shlobj.h>
#include <string>
#include <vector>
#include <algorithm>
#include <map>

void Filename_AddToMRU(LPCSTR psFilename);	// modview.cpp

static CString g_strPendingPk3;		// set when ModView is started on a .pk3 file, picked up once the window is up

void Pk3Browser_SetPending(const char *psPath) { g_strPendingPk3 = psPath; }
bool Pk3Browser_HasPending(void) { return !g_strPendingPk3.IsEmpty(); }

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

// the same, for a control named by its window class (e.g. the list view) instead of a predefined class number
void PutItemCls(std::vector<WORD> &v, DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t *cls)
{
	Align4(v);
	PutWord(v, LOWORD(style)); PutWord(v, HIWORD(style));
	PutWord(v, 0); PutWord(v, 0);
	PutWord(v, x); PutWord(v, y); PutWord(v, cx); PutWord(v, cy);
	PutWord(v, id);
	PutStr(v, cls);
	PutStr(v, L"");
	PutWord(v, 0);
}

CString NormalizeSlashes(CString s) { s.Replace('\\', '/'); return s; }

CString NoTrailingSlash(CString p)
{
	p = NormalizeSlashes(p);
	while (p.GetLength() && p[p.GetLength() - 1] == '/') p.Truncate(p.GetLength() - 1);
	return p;
}

bool IsBaseFolder(const CString &path)
{
	CString p = NoTrailingSlash(path);
	int i = p.ReverseFind('/');
	CString last = i >= 0 ? p.Mid(i + 1) : p;
	return last.CompareNoCase("base") == 0;
}

bool DirExists(const CString &p)
{
	DWORD a = ::GetFileAttributesA(p);
	return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// the pk3 files directly in a folder, sorted the way the game reads them (later ones win)
std::vector<CString> Pk3sIn(const CString &dir)
{
	std::vector<CString> v;
	WIN32_FIND_DATAA fd;
	HANDLE h = ::FindFirstFileA(dir + "/*.pk3", &fd);
	if (h == INVALID_HANDLE_VALUE) return v;
	do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.push_back(dir + "/" + fd.cFileName); } while (::FindNextFileA(h, &fd));
	::FindClose(h);
	std::sort(v.begin(), v.end(), [](const CString &a, const CString &b) { return a.CompareNoCase(b) < 0; });
	return v;
}

CString FileNameOf(const CString &p)
{
	CString s = NormalizeSlashes(p);
	int i = s.ReverseFind('/');
	return i >= 0 ? s.Mid(i + 1) : s;
}

// The game's real base folder for a folder that isn't one: models in a mod folder still need the skeleton, stock
// shaders and textures from base. Looks next to it and inside it, then at what was used before; else asks once.
CString FindGameBase(CWnd *pParent, const CString &folder, bool bAsk = true)
{
	CString f = NoTrailingSlash(folder);
	int i = f.ReverseFind('/');
	if (i > 0 && DirExists(f.Left(i) + "/base")) return f.Left(i) + "/base";		// GameData/mymods -> GameData/base
	if (DirExists(f + "/base")) return f + "/base";									// GameData itself
	CString remembered = NoTrailingSlash(AfxGetApp()->GetProfileString("Pk3", "GameBase", ""));
	if (!remembered.IsEmpty() && IsBaseFolder(remembered) && DirExists(remembered)) return remembered;
	CString mounted = NoTrailingSlash(Pk3_MountedGamedir());
	if (!mounted.IsEmpty() && IsBaseFolder(mounted) && DirExists(mounted)) return mounted;
	if (!bAsk) return "";

	AfxMessageBox("Models in this folder still need shared files (the skeleton, stock shaders and textures) from the game's "
				  "'base' folder.\n\nPlease pick the game's 'base' folder next (for example ...\\Jedi Academy\\GameData\\base).", MB_ICONINFORMATION);
	BROWSEINFO bi = {0};
	bi.hwndOwner = pParent ? pParent->m_hWnd : NULL;
	bi.lpszTitle = "Select the game's 'base' folder";
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	LPITEMIDLIST pidl = SHBrowseForFolder(&bi);
	if (!pidl) return "";
	char path[MAX_PATH] = { 0 };
	CString r;
	if (SHGetPathFromIDList(pidl, path)) r = NoTrailingSlash(path);
	CoTaskMemFree(pidl);
	if (!r.IsEmpty() && !IsBaseFolder(r)) { AfxMessageBox("That folder isn't called 'base'."); r.Empty(); }
	if (!r.IsEmpty()) AfxGetApp()->WriteProfileString("Pk3", "GameBase", r);
	return r;
}

#define ID_BASE		1002
#define ID_BROWSE	1003
#define ID_FILTER	1005
#define ID_LIST		1006
#define ID_COUNT	1007
#define ID_ADDPK3	1008

// what the Model column shows: "models/players/kyle/model.glm" -> "kyle", other names keep their file name
CString ModelLabel(const std::string &path)
{
	CString s = NormalizeSlashes(path.c_str());
	CString low = s; low.MakeLower();
	if (low.Find("models/players/") == 0) { s = s.Mid(15); low = low.Mid(15); }
	if (low.GetLength() > 10 && low.Right(10) == "/model.glm" && low.Left(low.GetLength() - 10).Find('/') < 0) s = s.Left(s.GetLength() - 10);
	return s;
}

enum { COL_MODEL, COL_PK3, COL_DATE };

// ---- opening a known pk3 straight away (right-click entry, Recent Files, a pk3 dropped on the window)

bool IsGamePk3(const CString &path)		// the game's own assets*.pk3: never put in Recent Files
{
	CString n = FileNameOf(path); n.MakeLower();
	return n.Find("assets") == 0;
}
CString Pk3Key(const CString &path) { CString k = NormalizeSlashes(path); k.MakeLower(); return k; }

// remembers which model of a pk3 was opened last, and puts the pk3 in Recent Files so it opens that model again
void RememberPk3Model(const CString &pk3Path, const std::string &modelRel)
{
	if (pk3Path.IsEmpty() || IsGamePk3(pk3Path) || ::GetFileAttributesA(pk3Path) == INVALID_FILE_ATTRIBUTES) return;
	AfxGetApp()->WriteProfileString("Pk3LastModel", Pk3Key(pk3Path), modelRel.c_str());
	CString p = pk3Path; p.Replace('/', '\\');
	Filename_AddToMRU(p);
}

// Reads the pk3's folder the way the browser does (the game's base, or that folder's pk3s on top of the game's base)
// and picks the model: the only one in the pk3, or the one opened from it last time. A pk3 with skins but no model
// (a recolor / new-skin pack) opens the model the skin is for, and strSkin says which skin to put on it.
// Returns 1 with the model to open, 0 if the user has to choose (several models, none remembered), -1 if cancelled.
int PickFromPk3(CWnd *pParent, const CString &pk3, CString &chosen, std::string &rel, std::string &strSkin, CString &base, CString &game, bool &bNoGame)
{
	strSkin.clear();
	CString p = NoTrailingSlash(pk3);
	int i = p.ReverseFind('/');
	if (i <= 0) return 0;
	base = p.Left(i);
	bNoGame = false;
	CWaitCursor wait;
	if (IsBaseFolder(base))
	{
		game = base;
		Pk3_Unmount();
		Pk3_Mount(game + "/");
	}
	else
	{
		game = FindGameBase(pParent, base, !Skeleton_HaveCopy());
		if (game.IsEmpty() && Skeleton_HaveCopy()) { game = base + "/base"; bNoGame = true; }
		if (game.IsEmpty()) return -1;
		Pk3_Unmount();
		Pk3_Mount(game + "/");
		std::vector<CString> pk3s = Pk3sIn(base);
		for (size_t k = 0; k < pk3s.size(); k++) Pk3_MountSingle(game + "/", pk3s[k]);
	}

	// what is inside this pk3 itself: another pk3 sorted after it may hold the same paths and win for reading,
	// but the pk3 still says which model / skin it is about
	std::vector<std::string> files, mine, skins;
	Pk3_FilesIn(p, files);
	for (size_t k = 0; k < files.size(); k++)
	{
		CString low = files[k].c_str(); low.MakeLower();
		if (low.Right(4) == ".glm") mine.push_back(files[k]);
		else if (low.Right(5) == ".skin") skins.push_back(files[k]);
	}
	std::sort(mine.begin(), mine.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
	std::sort(skins.begin(), skins.end(), [](const std::string &a, const std::string &b) { return _stricmp(a.c_str(), b.c_str()) < 0; });

	if (mine.empty())
	{
		// no model in it: a skin pack for a model that comes from another pk3 (models/players/<name>/model_<skin>.skin)
		for (size_t k = 0; k < skins.size(); k++)
		{
			CString c = NormalizeSlashes(skins[k].c_str()), low = c; low.MakeLower();
			int slash = low.ReverseFind('/');
			if (slash < 0 || low.Mid(slash + 1, 6) != "model_") continue;	// part skins (head_ ...) aren't a whole look
			CString glm = c.Left(slash) + "/model.glm";
			if (!Pk3_Exists(game + "/" + glm) && ::GetFileAttributesA(game + "/" + glm) == INVALID_FILE_ATTRIBUTES) continue;
			rel = (LPCSTR)glm;
			CString sk = low.Mid(slash + 7); sk = sk.Left(sk.GetLength() - 5);	// "model_reco.skin" -> "reco"
			strSkin = (LPCSTR)sk;
			chosen = game + "/" + glm;
			chosen.Replace('/', '\\');
			return 1;
		}
		return 0;
	}

	int pick = -1;
	if (mine.size() == 1) pick = 0;
	else
	{
		CString last = AfxGetApp()->GetProfileString("Pk3LastModel", Pk3Key(p), "");
		for (size_t k = 0; k < mine.size() && pick < 0; k++) if (NormalizeSlashes(last).CompareNoCase(NormalizeSlashes(mine[k].c_str())) == 0) pick = (int)k;
	}
	if (pick < 0) return 0;
	rel = mine[pick];
	{	// a pack made for one new skin (e.g. Mini-Studio's complete pack): its only model_ skin besides default goes on
		CString folder = NormalizeSlashes(rel.c_str()); folder.MakeLower(); folder = folder.Left(folder.ReverseFind('/') + 1);
		std::vector<CString> own;
		for (size_t k = 0; k < skins.size(); k++)
		{
			CString low = NormalizeSlashes(skins[k].c_str()); low.MakeLower();
			if (low.Find(folder) != 0 || low.Mid(folder.GetLength(), 6) != "model_" || low.Find('/', folder.GetLength()) >= 0) continue;
			own.push_back(low.Mid(folder.GetLength() + 6, low.GetLength() - folder.GetLength() - 11));
		}
		if (own.size() == 1 && own[0] != "default") strSkin = (LPCSTR)own[0];
	}
	chosen = game + "/" + rel.c_str();
	chosen.Replace('/', '\\');
	return 1;
}

class CPk3Dlg : public CDialog
{
public:
	// the layout helper, by hand rather than UI_LAYOUT_DECLARE, because resizing also widens the Model column
	CAutoLayout m_lay;
	afx_msg void OnSize(UINT n, int cx, int cy) { CDialog::OnSize(n, cx, cy); m_lay.OnSize(this, cx, cy); FitColumns(); }
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *p) { m_lay.OnGetMinMaxInfo(p); }
	afx_msg LRESULT OnExitSizeMove(WPARAM, LPARAM) { m_lay.SaveRect(this); return 0; }

	std::map<CString, ULONGLONG> m_dates;	// pk3 file name (lower case) -> last changed, for the Date column
	std::map<CString, CString> m_paths;		// pk3 file name (lower case) -> full path, for Recent Files
	CString m_chosenPk3;					// the pk3 the chosen model comes from (full path, "" if unknown)
	std::string m_chosenRel;				// the chosen model inside it
	int  m_sortCol = COL_MODEL;
	bool m_sortAsc = true;
	CString m_base;				// the folder typed / picked: the game's base, or any folder with pk3s in it
	CString m_game;				// the game's base folder the files are read against (m_base itself, or the one found for it)
	CString m_preselect;
	std::vector< std::pair<std::string,std::string> > m_all;
	std::vector<int> m_shown;	// indexes into m_all for what the list currently shows
	std::vector<CString> m_own;	// not a base folder: names of its pk3s (and added ones), the only ones listed
	bool m_bNoGame = false;		// no game base found: the folder is read on its own, the skeleton comes from the user's copy
	CString m_chosen;			// full path to open
	CString m_scanned;			// what the last scan was for, so leaving the field unchanged doesn't scan again

	bool IsOwnPk3(const std::string &name) const
	{
		for (size_t i = 0; i < m_own.size(); i++) if (m_own[i].CompareNoCase(name.c_str()) == 0) return true;
		return false;
	}

	void Scan(bool bForce = false)
	{
		GetDlgItemText(ID_BASE, m_base);
		m_base = NoTrailingSlash(m_base);
		if (m_base.IsEmpty()) return;
		if (!bForce && m_base.CompareNoCase(m_scanned) == 0) return;
		m_scanned = m_base;
		m_own.clear();
		m_dates.clear();
		m_paths.clear();
		m_bNoGame = false;
		CWaitCursor wait;
		if (IsBaseFolder(m_base))
		{
			m_game = m_base;
			if (Pk3_NumExtras() > 0) Pk3_Unmount();	// drop pk3s that were layered on top for another folder
			Pk3_Mount(m_game + "/");
			NoteDates(Pk3sIn(m_game));
		}
		else
		{
			// any other folder (a mods folder, a download folder ...): its pk3s go on top of the game's own base
			m_game = FindGameBase(this, m_base, !Skeleton_HaveCopy());
			if (m_game.IsEmpty() && Skeleton_HaveCopy())
			{
				// no game here, but the user keeps a skeleton copy (Settings > Skeleton): read the folder on its own,
				// through a "base" name under it (the model loader finds the game folder by that name; it needn't exist)
				m_game = m_base + "/base";
				m_bNoGame = true;
			}
			if (m_game.IsEmpty()) { m_all.clear(); Refill(); SetDlgItemText(ID_COUNT, "No 'base' folder picked"); return; }
			Pk3_Unmount();
			Pk3_Mount(m_game + "/");
			if (!m_bNoGame) NoteDates(Pk3sIn(m_game));
			std::vector<CString> pk3s = Pk3sIn(m_base);
			NoteDates(pk3s);
			for (size_t i = 0; i < pk3s.size(); i++)
				if (Pk3_MountSingle(m_game + "/", pk3s[i]) >= 0) m_own.push_back(FileNameOf(pk3s[i]));
			if (m_own.empty()) m_own.push_back("<none>");		// keep the list to this folder even when it has no pk3s
		}
		Pk3_ListEntries(".glm", m_all);
		Refill();
	}

	void NoteDates(const std::vector<CString> &paths)
	{
		for (size_t i = 0; i < paths.size(); i++)
		{
			WIN32_FILE_ATTRIBUTE_DATA fa;
			if (!::GetFileAttributesExA(paths[i], GetFileExInfoStandard, &fa)) continue;
			CString name = FileNameOf(paths[i]); name.MakeLower();
			m_dates[name] = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
			m_paths[name] = paths[i];
		}
	}
	ULONGLONG DateOf(const std::string &pk3) const
	{
		CString k = pk3.c_str(); k.MakeLower();
		std::map<CString, ULONGLONG>::const_iterator it = m_dates.find(k);
		return it == m_dates.end() ? 0 : it->second;
	}
	static CString DateText(ULONGLONG t)
	{
		if (!t) return "";
		FILETIME ft = { (DWORD)t, (DWORD)(t >> 32) }, lt; SYSTEMTIME st;
		if (!::FileTimeToLocalFileTime(&ft, &lt) || !::FileTimeToSystemTime(&lt, &st)) return "";
		CString s; s.Format("%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
		return s;
	}

	CListCtrl *List() { return (CListCtrl *)GetDlgItem(ID_LIST); }

	// the column titles say how the list is sorted (this build has the classic list header, which has no sort arrows)
	void UpdateHeaders()
	{
		static const char *names[] = { "Model", "pk3", "pk3 date" };
		for (int c = 0; c < 3; c++)
		{
			CString t = names[c];
			if (c == m_sortCol) t += (c == COL_DATE) ? (m_sortAsc ? "  (oldest first)" : "  (newest first)") : (m_sortAsc ? "  (A-Z)" : "  (Z-A)");
			LVCOLUMN col = { 0 }; col.mask = LVCF_TEXT; col.pszText = (LPSTR)(LPCSTR)t;
			List()->SetColumn(c, &col);
		}
	}

	// the Model column takes whatever width the pk3 and date columns leave
	void FitColumns()
	{
		CListCtrl *l = List();
		if (!l || !l->m_hWnd || l->GetHeaderCtrl() == NULL || l->GetHeaderCtrl()->GetItemCount() < 3) return;
		CRect rc; l->GetClientRect(&rc);
		int w = rc.Width() - l->GetColumnWidth(COL_PK3) - l->GetColumnWidth(COL_DATE);
		l->SetColumnWidth(COL_MODEL, (std::max)(120, w));
	}

	void SortShown()
	{
		const int col = m_sortCol; const bool asc = m_sortAsc;
		std::vector<CString> label(m_all.size());
		for (size_t k = 0; k < m_shown.size(); k++) label[m_shown[k]] = ModelLabel(m_all[m_shown[k]].first);
		std::sort(m_shown.begin(), m_shown.end(), [&](int a, int b)
		{
			const std::pair<std::string,std::string> &A = m_all[a], &B = m_all[b];
			int m = _stricmp(label[a], label[b]);
			if (m == 0) m = _stricmp(A.first.c_str(), B.first.c_str());
			if (col == COL_MODEL) return asc ? m < 0 : m > 0;
			int c;
			if (col == COL_PK3) c = _stricmp(A.second.c_str(), B.second.c_str());
			else
			{
				ULONGLONG da = DateOf(A.second), db = DateOf(B.second);
				c = da < db ? -1 : da > db ? 1 : _stricmp(A.second.c_str(), B.second.c_str());
			}
			if (c != 0) return asc ? c < 0 : c > 0;
			return m < 0;		// models of one pk3 stay A-Z whichever way the pk3s are sorted
		});
	}

	void Refill()
	{
		CString f; GetDlgItemText(ID_FILTER, f); f.MakeLower();
		CListCtrl *l = List();
		int keep = -1;		// keep the selected model selected across re-sorting / filtering
		int sel = l->GetNextItem(-1, LVNI_SELECTED);
		if (sel >= 0 && sel < (int)m_shown.size()) keep = m_shown[sel];

		m_shown.clear();
		for (size_t i = 0; i < m_all.size(); i++)
		{
			if (!m_own.empty() && !IsOwnPk3(m_all[i].second)) continue;	// a mods folder: only its own models, not all of base
			if (!f.IsEmpty())
			{
				CString low = (m_all[i].first + " " + m_all[i].second).c_str(); low.MakeLower();
				if (low.Find(f) < 0) continue;
			}
			m_shown.push_back((int)i);
		}
		SortShown();

		l->SetRedraw(FALSE);
		l->DeleteAllItems();
		int newSel = -1;
		for (size_t k = 0; k < m_shown.size(); k++)
		{
			const std::pair<std::string,std::string> &e = m_all[m_shown[k]];
			int row = l->InsertItem((int)k, ModelLabel(e.first));
			l->SetItemText(row, COL_PK3, e.second.c_str());
			l->SetItemText(row, COL_DATE, DateText(DateOf(e.second)));
			if (m_shown[k] == keep) newSel = row;
		}
		if (newSel >= 0) { l->SetItemState(newSel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); l->EnsureVisible(newSel, FALSE); }
		l->SetRedraw(TRUE);
		UpdateHeaders();
		CString c; c.Format(m_bNoGame ? "%d models (no game: your skeleton copy)" : m_own.empty() ? "%d models" : "%d models in this folder", (int)m_shown.size());
		SetDlgItemText(ID_COUNT, c);
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		SetWindowText("Open model from pk3");
		SetDlgItemText(1001, "Folder to search: the game's 'base', or any folder with pk3s in it:");
		SetDlgItemText(1004, "Filter:");

		CListCtrl *l = List();
		l->SetExtendedStyle(l->GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_HEADERDRAGDROP);
		l->InsertColumn(COL_MODEL, "Model", LVCFMT_LEFT, 260);
		l->InsertColumn(COL_PK3, "pk3", LVCFMT_LEFT, 220);
		l->InsertColumn(COL_DATE, "pk3 date", LVCFMT_LEFT, 130);
		m_sortCol = (std::min)(2, (std::max)(0, Ini_GetInt("Dlg_Pk3", "SortColumn", COL_MODEL)));
		m_sortAsc = Ini_GetInt("Dlg_Pk3", "SortAscending", 1) != 0;
		UpdateHeaders();

		CString base = AfxGetApp()->GetProfileString("Pk3", "Base", "");
		if (!m_preselect.IsEmpty())
		{
			CString dir = NormalizeSlashes(m_preselect);
			int i = dir.ReverseFind('/');
			if (i >= 0) dir = dir.Left(i);
			base = dir;		// the pk3's own folder (its other pk3s go on top of the game's base, as when picking that folder)
			// only this pk3's models: it has several and none was opened from it before
			SetDlgItemText(ID_FILTER, FileNameOf(m_preselect));
		}
		if (base.IsEmpty() && Pk3_MountedGamedir()[0]) base = Pk3_MountedGamedir();
		SetDlgItemText(ID_BASE, base);

		if (!base.IsEmpty())
		{
			Scan();
			if (!m_preselect.IsEmpty()) AddExtra(m_preselect);
		}
		{
			CAutoLayout::Growers_t g;
			g.push_back(std::make_pair((UINT)ID_LIST, 1.0f));
			if (!m_lay.Finish(this, "Dlg_Pk3", g)) CenterWindow(GetParent());
		}
		FitColumns();
		return TRUE;
	}

	void AddExtra(const CString &pk3)
	{
		if (m_game.IsEmpty()) { AfxMessageBox("Pick a folder first (the game's base, or a folder with pk3s), so the model's skeleton and shared files can be found."); return; }
		if (IsOwnPk3((LPCSTR)FileNameOf(pk3))) return;		// already read from the folder
		if (Pk3_MountSingle(m_game + "/", pk3) < 0) { AfxMessageBox("Could not read that pk3."); return; }
		if (!m_own.empty()) m_own.push_back(FileNameOf(pk3));
		std::vector<CString> one(1, pk3); NoteDates(one);
		Pk3_ListEntries(".glm", m_all);
		Refill();
	}

	afx_msg void OnBrowse()
	{
		BROWSEINFO bi = {0};
		bi.hwndOwner = m_hWnd;
		bi.lpszTitle = "Select the game's 'base' folder, or any folder with pk3s in it";
		bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
		LPITEMIDLIST pidl = SHBrowseForFolder(&bi);
		if (!pidl) return;
		char path[MAX_PATH];
		if (SHGetPathFromIDList(pidl, path))
		{
			SetDlgItemText(ID_BASE, path);
			Scan(true);
		}
		CoTaskMemFree(pidl);
	}
	afx_msg void OnBaseKillFocus() { Scan(); }
	afx_msg void OnFilter() { Refill(); }
	afx_msg void OnAddPk3()
	{
		CFileDialog dlg(TRUE, "pk3", NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST, "pk3 files (*.pk3)|*.pk3||", this);
		if (dlg.DoModal() == IDOK) { GetDlgItemText(ID_BASE, m_base); AddExtra(dlg.GetPathName()); }
	}
	afx_msg void OnDblClk(NMHDR *, LRESULT *pResult) { *pResult = 0; if (List()->GetNextItem(-1, LVNI_SELECTED) >= 0) OnOK(); }

	// click a column title: sort by it; click it again: the other way round
	afx_msg void OnColumnClick(NMHDR *pNMHDR, LRESULT *pResult)
	{
		int col = ((NMLISTVIEW *)pNMHDR)->iSubItem;
		if (col == m_sortCol) m_sortAsc = !m_sortAsc;
		else { m_sortCol = col; m_sortAsc = (col != COL_DATE); }		// dates start newest first
		Ini_SetInt("Dlg_Pk3", "SortColumn", m_sortCol);
		Ini_SetInt("Dlg_Pk3", "SortAscending", m_sortAsc ? 1 : 0);
		Refill();
		*pResult = 0;
	}

	virtual void OnOK()
	{
		if (GetFocus() == GetDlgItem(ID_BASE)) { Scan(); return; }		// Enter in the folder field: look at that folder
		int sel = List()->GetNextItem(-1, LVNI_SELECTED);
		if (sel < 0 || sel >= (int)m_shown.size()) { AfxMessageBox("Pick a model from the list."); return; }
		if (m_game.IsEmpty()) { AfxMessageBox("Pick the game's 'base' folder first."); return; }
		AfxGetApp()->WriteProfileString("Pk3", "Base", m_base);
		if (!m_bNoGame) AfxGetApp()->WriteProfileString("Pk3", "GameBase", m_game);
		// the model is opened through the game's base folder; a mods folder's pk3s stay mounted on top of it
		m_chosen = m_game + "/" + m_all[m_shown[sel]].first.c_str();
		m_chosen.Replace('/', '\\');
		m_chosenRel = m_all[m_shown[sel]].first;
		CString k = m_all[m_shown[sel]].second.c_str(); k.MakeLower();
		std::map<CString, CString>::const_iterator it = m_paths.find(k);
		m_chosenPk3 = it == m_paths.end() ? CString() : it->second;
		CDialog::OnOK();
	}
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CPk3Dlg, CDialog)
	UI_LAYOUT_MAP()
	ON_BN_CLICKED(ID_BROWSE, OnBrowse)
	ON_EN_KILLFOCUS(ID_BASE, OnBaseKillFocus)
	ON_EN_CHANGE(ID_FILTER, OnFilter)
	ON_BN_CLICKED(ID_ADDPK3, OnAddPk3)
	ON_NOTIFY(NM_DBLCLK, ID_LIST, OnDblClk)
	ON_NOTIFY(LVN_COLUMNCLICK, ID_LIST, OnColumnClick)
END_MESSAGE_MAP()

}	// anonymous namespace


void Pk3Browser_Open(CWnd *pParent, const char *psPk3Preselect)
{
	CString pre = psPk3Preselect ? psPk3Preselect : (LPCSTR)g_strPendingPk3;
	g_strPendingPk3.Empty();

	std::vector<WORD> t;
	DWORD style = DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
	PutWord(t, LOWORD(style)); PutWord(t, HIWORD(style));
	PutWord(t, 0); PutWord(t, 0);
	PutWord(t, 11);
	PutWord(t, 0); PutWord(t, 0); PutWord(t, 400); PutWord(t, 230);
	PutWord(t, 0); PutWord(t, 0);
	PutStr(t, L"");
	PutWord(t, 8); PutStr(t, L"MS Shell Dlg");

	const DWORD C = WS_CHILD | WS_VISIBLE;
	PutItem(t, C | SS_LEFT, 8, 8, 384, 10, 1001, 0x0082, L"");
	PutItem(t, C | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 8, 20, 324, 13, ID_BASE, 0x0081, L"");
	PutItem(t, C | WS_TABSTOP | BS_PUSHBUTTON, 338, 19, 54, 14, ID_BROWSE, 0x0080, L"Browse...");
	PutItem(t, C | SS_LEFT, 8, 42, 30, 10, 1004, 0x0082, L"");
	PutItem(t, C | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 40, 40, 292, 13, ID_FILTER, 0x0081, L"");
	PutItem(t, C | WS_TABSTOP | BS_PUSHBUTTON, 338, 39, 54, 14, ID_ADDPK3, 0x0080, L"Add pk3...");
	PutItemCls(t, C | WS_BORDER | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 8, 58, 384, 142, ID_LIST, L"SysListView32");
	PutItem(t, C | SS_LEFT, 8, 206, 120, 10, ID_COUNT, 0x0082, L"");
	PutItem(t, C | WS_TABSTOP | BS_DEFPUSHBUTTON, 282, 208, 54, 14, IDOK, 0x0080, L"Open");
	PutItem(t, C | WS_TABSTOP | BS_PUSHBUTTON, 340, 208, 52, 14, IDCANCEL, 0x0080, L"Cancel");
	PutItem(t, C | SS_LEFT, 130, 206, 80, 10, 1009, 0x0082, L"");

	// what was being read before the dialog; if it is cancelled after looking at another folder or adding a pk3,
	// the model that is still on screen must keep reading its files from where it did
	std::string prevDir = Pk3_MountedGamedir();
	int iPrevPk3s = Pk3_NumMounted();
	std::vector<std::string> prevExtras = Pk3_ExtraList();

	// a pk3 opened from Explorer / Recent Files: open its model straight away when it is clear which one
	if (!pre.IsEmpty())
	{
		CString chosen, base, game; std::string rel, skin; bool bNoGame = false;
		int r = PickFromPk3(pParent, pre, chosen, rel, skin, base, game, bNoGame);
		if (r == 1)
		{
			AfxGetApp()->WriteProfileString("Pk3", "Base", base);
			if (!bNoGame) AfxGetApp()->WriteProfileString("Pk3", "GameBase", game);
			AfxGetApp()->OpenDocumentFile(chosen);
			if (!skin.empty() && Model_GetPrimaryHandle()) Model_ApplyOldSkin(Model_GetPrimaryHandle(), skin.c_str());	// a skin pack: wear its skin
			RememberPk3Model(pre, rel);
			return;
		}
		if (r < 0)
		{
			if (!prevDir.empty())
			{
				CWaitCursor wait;
				Pk3_Unmount();
				Pk3_Mount(prevDir.c_str());
				for (size_t i = 0; i < prevExtras.size(); i++) Pk3_MountSingle(prevDir.c_str(), prevExtras[i].c_str());
			}
			return;
		}
	}

	CPk3Dlg dlg;
	dlg.m_preselect = pre;
	if (!dlg.InitModalIndirect((LPCDLGTEMPLATE)&t[0], pParent)) return;
	if (dlg.DoModal() != IDOK || dlg.m_chosen.IsEmpty())
	{
		if (!prevDir.empty() && (prevDir != Pk3_MountedGamedir() || iPrevPk3s != Pk3_NumMounted()))
		{
			CWaitCursor wait;
			Pk3_Unmount();
			Pk3_Mount(prevDir.c_str());
			for (size_t i = 0; i < prevExtras.size(); i++) Pk3_MountSingle(prevDir.c_str(), prevExtras[i].c_str());
		}
		return;
	}

	AfxGetApp()->OpenDocumentFile(dlg.m_chosen);
	RememberPk3Model(dlg.m_chosenPk3, dlg.m_chosenRel);
}
