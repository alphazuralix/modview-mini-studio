// Filename:-	settings_ui.cpp
//
// File > Settings... : a tabbed settings box. "Extra" holds things that change something outside the program (the .pk3
// right-click entry); "Skeleton" keeps a local copy of the game's player skeleton. Nothing happens unless a button is pressed.
//

#include "stdafx.h"
#include "ui_layout.h"
#include "includes.h"
#include "ModView.h"
#include "recolor_ui.h"
#include "regassoc.h"
#include "skeleton.h"
#include "pk3.h"
#include "generic_stuff.h"
#include "edit_common.h"
#include "studio.h"
#include <shlobj.h>
#include <vector>
#include <string>

namespace {

#define IDC_X_STATUS	3101
#define IDC_X_BACKUP	3102
#define IDC_X_ADD		3103
#define IDC_X_REMOVE	3104
#define IDC_X_RESTORE	3105
#define IDC_X_INFO		3106
#define IDC_X_FOLDER	3107
#define IDC_X_TAB		3108
#define IDC_S_INFO		3120
#define IDC_S_STATUS	3121
#define IDC_S_COPY		3122
#define IDC_S_DELETE	3123
#define IDC_S_OPEN		3124
#define IDC_S_FALLBACK	3125
#define IDC_S_ALWAYS	3126
#define IDC_V_INFO		3140
#define IDC_V_ICONS		3141
#define IDC_B_INFO		3160
#define IDC_B_ICONS		3161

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

void PutItemStrClass(std::vector<WORD> &v, DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t *cls, const wchar_t *text)
{
	Align4(v);
	PutWord(v, LOWORD(style)); PutWord(v, HIWORD(style));
	PutWord(v, 0); PutWord(v, 0);
	PutWord(v, x); PutWord(v, y); PutWord(v, cx); PutWord(v, cy);
	PutWord(v, id);
	PutStr(v, cls);
	PutStr(v, text);
	PutWord(v, 0);
}

CStringW ExePath(void)
{
	wchar_t p[MAX_PATH * 2];
	GetModuleFileNameW(NULL, p, MAX_PATH * 2);
	return p;
}

// where automatic backups go: a folder next to ModViewMiniStudio.exe, or (if that can't be written) in Documents
CStringW BackupFolder(void)
{
	CStringW exe = ExePath();
	int i = exe.ReverseFind(L'\\');
	CStringW dir = (i >= 0 ? exe.Left(i) : CStringW(L".")) + L"\\registry_backups";
	CreateDirectoryW(dir, NULL);
	// can we write there?
	CStringW test = dir + L"\\.w";
	HANDLE h = CreateFileW(test, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
	if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return dir; }

	wchar_t docs[MAX_PATH];
	if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, docs)))
	{
		dir = CStringW(docs) + L"\\ModView registry backups";
		CreateDirectoryW(dir, NULL);
		return dir;
	}
	return L".";
}

CStringW TimeStamp(void)
{
	SYSTEMTIME t;
	GetLocalTime(&t);
	CStringW s;
	s.Format(L"%04d-%02d-%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	return s;
}

class CSettingsDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::vector<WORD> m_tmpl;

	CSettingsDlg() : CDialog()
	{
		DWORD style = DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
		PutWord(m_tmpl, LOWORD(style)); PutWord(m_tmpl, HIWORD(style));
		PutWord(m_tmpl, 0); PutWord(m_tmpl, 0);
		PutWord(m_tmpl, 20);		// number of controls below
		PutWord(m_tmpl, 0); PutWord(m_tmpl, 0); PutWord(m_tmpl, 276); PutWord(m_tmpl, 214);
		PutWord(m_tmpl, 0); PutWord(m_tmpl, 0);
		PutStr(m_tmpl, L"ModView settings");
		PutWord(m_tmpl, 8); PutStr(m_tmpl, L"MS Shell Dlg");

		const DWORD C = WS_CHILD | WS_VISIBLE;
		PutItemStrClass(m_tmpl, C | WS_TABSTOP | WS_CLIPSIBLINGS, 4, 4, 268, 184, IDC_X_TAB, L"SysTabControl32", L"");
		PutItem(m_tmpl, C | SS_LEFT, 14, 28, 248, 50, IDC_X_INFO, 0x0082,
			L"Right-click entry for .pk3 files\r\n\r\n"
			L"Adds 'Open in ModView Mini-Studio' to the right-click menu of .pk3 files in Windows Explorer. This changes the Windows registry "
			L"(only your own user, no administrator rights, one key). It is optional and happens only when you press Add.");
		PutItem(m_tmpl, C | SS_LEFT, 14, 82, 248, 22, IDC_X_STATUS, 0x0082, L"");
		PutItem(m_tmpl, C | WS_TABSTOP | BS_PUSHBUTTON, 14, 110, 120, 14, IDC_X_ADD, 0x0080, L"Add right-click entry");
		PutItem(m_tmpl, C | WS_TABSTOP | BS_PUSHBUTTON, 140, 110, 120, 14, IDC_X_REMOVE, 0x0080, L"Remove it (revert)");
		PutItem(m_tmpl, C | WS_TABSTOP | BS_PUSHBUTTON, 14, 130, 120, 14, IDC_X_BACKUP, 0x0080, L"Back up registry key...");
		PutItem(m_tmpl, C | WS_TABSTOP | BS_PUSHBUTTON, 140, 130, 120, 14, IDC_X_RESTORE, 0x0080, L"Restore from backup...");
		PutItem(m_tmpl, C | SS_LEFT, 14, 152, 248, 32, IDC_X_FOLDER, 0x0082, L"");
		// "Skeleton" tab (hidden until its tab is picked)
		const DWORD H = WS_CHILD;
		PutItem(m_tmpl, H | SS_LEFT, 14, 28, 248, 50, IDC_S_INFO, 0x0082,
			L"Skeleton (_humanoid.gla)\r\n\r\n"
			L"Player models need the game's skeleton, models/players/_humanoid/_humanoid.gla. It is Raven's game file, so it can't "
			L"come with this program, but you can keep a copy from your own game here (it stays on this PC). You can also put "
			L"your own _humanoid.gla, animation.cfg and animevents.cfg in that folder.");
		PutItem(m_tmpl, H | SS_LEFT, 14, 80, 248, 28, IDC_S_STATUS, 0x0082, L"");
		PutItem(m_tmpl, H | WS_TABSTOP | BS_PUSHBUTTON, 14, 110, 120, 14, IDC_S_COPY, 0x0080, L"Copy from my game");
		PutItem(m_tmpl, H | WS_TABSTOP | BS_PUSHBUTTON, 140, 110, 120, 14, IDC_S_DELETE, 0x0080, L"Delete the copy");
		PutItem(m_tmpl, H | WS_TABSTOP | BS_PUSHBUTTON, 14, 130, 120, 14, IDC_S_OPEN, 0x0080, L"Open the folder");
		PutItem(m_tmpl, H | WS_TABSTOP | WS_GROUP | BS_AUTORADIOBUTTON, 14, 152, 248, 12, IDC_S_FALLBACK, 0x0080, L"Use the copy only when the game's skeleton can't be found");
		PutItem(m_tmpl, H | BS_AUTORADIOBUTTON, 14, 166, 248, 12, IDC_S_ALWAYS, 0x0080, L"Always use the copy instead of the game's (to try an edited skeleton)");
		// "Saving" tab
		PutItem(m_tmpl, H | SS_LEFT, 14, 28, 248, 58, IDC_V_INFO, 0x0082,
			L"Saving pk3s\r\n\r\n"
			L"The game's character menu lists a skin (model_<name>.skin) only when a menu picture (icon_<name>.jpg) sits next to it. "
			L"With this on, every pk3 Mini-Studio saves gets a picture for each skin in it that has none, taken from the model in that skin.");
		PutItem(m_tmpl, H | WS_TABSTOP | BS_AUTOCHECKBOX, 14, 92, 248, 12, IDC_V_ICONS, 0x0080, L"Add missing menu pictures when saving a pk3");
		// "Toolbar" tab
		PutItem(m_tmpl, H | SS_LEFT, 14, 28, 248, 66, IDC_B_INFO, 0x0082,
			L"The Studio toolbar\r\n\r\n"
			L"Icons take much less room than names; point at one to see its name. Drag the toolbar by the dots at its start to "
			L"another edge of the window, or let it float. The same choices are in Studio > Studio toolbar, and when you right-click it. "
			L"If not all buttons fit, use the arrows at its ends or the mouse wheel.");
		PutItem(m_tmpl, H | WS_TABSTOP | BS_AUTOCHECKBOX, 14, 100, 248, 12, IDC_B_ICONS, 0x0080, L"Icons instead of names on the Studio toolbar");
		PutItem(m_tmpl, C | WS_TABSTOP | WS_GROUP | BS_DEFPUSHBUTTON, 222, 194, 50, 14, IDOK, 0x0080, L"Close");
	}

	BOOL Run(CWnd *pParent)
	{
		if (!InitModalIndirect((LPCDLGTEMPLATE)&m_tmpl[0], pParent)) return FALSE;
		DoModal();
		return TRUE;
	}

	void Refresh()
	{
		std::wstring cmd;
		bool bOn = RegAssoc_IsRegistered(RegAssoc_DefaultKey(), cmd);
		CStringW s;
		if (bOn)
		{
			s = L"Status: ADDED.  " + CStringW(cmd.empty() ? L"" : (L"Runs: " + cmd).c_str());
			wchar_t self[MAX_PATH * 2] = { 0 };
			GetModuleFileNameW(NULL, self, MAX_PATH * 2);
			CStringW c(cmd.c_str()), me(self);
			c.MakeLower(); me.MakeLower();
			if (!cmd.empty() && c.Find(me) < 0)
				s = L"Status: ADDED, but it starts another copy of the program (an older or moved one). Press Add to point it at this one.  Runs: " + CStringW(cmd.c_str());
		}
		else     s = L"Status: not added (the right-click menu is untouched).";
		SetDlgItemTextW(m_hWnd, IDC_X_STATUS, s);
		GetDlgItem(IDC_X_ADD)->EnableWindow(TRUE);
		GetDlgItem(IDC_X_REMOVE)->EnableWindow(bOn);
		SetDlgItemTextW(m_hWnd, IDC_X_FOLDER, L"Automatic backups are saved as .reg files in:\r\n" + BackupFolder());
		if (Sys_IsWine())
		{
			// Wine has no Windows Explorer: the entry would do nothing, so don't offer it
			SetDlgItemTextW(m_hWnd, IDC_X_STATUS, L"Not available under Wine (Linux / macOS): this entry is for Windows Explorer only. "
												  L"To open a pk3 from your file manager, use: wine ModViewMiniStudio.exe \"$(winepath -w file.pk3)\"");
			static const UINT ids[] = { IDC_X_ADD, IDC_X_REMOVE, IDC_X_BACKUP, IDC_X_RESTORE };
			for (int i = 0; i < 4; i++) GetDlgItem(ids[i])->EnableWindow(FALSE);
		}
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		CTabCtrl *pTab = (CTabCtrl *)GetDlgItem(IDC_X_TAB);
		if (pTab) { pTab->InsertItem(0, "Extra"); pTab->InsertItem(1, "Skeleton"); pTab->InsertItem(2, "Saving"); pTab->InsertItem(3, "Toolbar"); }
		CheckDlgButton(IDC_B_ICONS, Studio_BarIcons() ? BST_CHECKED : BST_UNCHECKED);
		CheckDlgButton(IDC_V_ICONS, MenuIcons_Enabled() ? BST_CHECKED : BST_UNCHECKED);
		Refresh();
		RefreshSkeleton();
		CheckRadioButton(IDC_S_FALLBACK, IDC_S_ALWAYS, Skeleton_Mode() == SKELETON_ALWAYS ? IDC_S_ALWAYS : IDC_S_FALLBACK);
		ShowTab(0);
		{
			CAutoLayout::Growers_t g;
			g.push_back(std::make_pair((UINT)IDC_X_TAB, 1.0f));
			if (!m_lay.Finish(this, "Dlg_Settings", g)) CenterWindow(GetParent());
		}
		return TRUE;
	}

	void ShowTab(int iTab)
	{
		static const UINT extra[] = { IDC_X_INFO, IDC_X_STATUS, IDC_X_ADD, IDC_X_REMOVE, IDC_X_BACKUP, IDC_X_RESTORE, IDC_X_FOLDER };
		static const UINT skel[] = { IDC_S_INFO, IDC_S_STATUS, IDC_S_COPY, IDC_S_DELETE, IDC_S_OPEN, IDC_S_FALLBACK, IDC_S_ALWAYS };
		for (int i = 0; i < (int)(sizeof(extra) / sizeof(extra[0])); i++) if (GetDlgItem(extra[i])) GetDlgItem(extra[i])->ShowWindow(iTab == 0 ? SW_SHOW : SW_HIDE);
		for (int i = 0; i < (int)(sizeof(skel) / sizeof(skel[0])); i++) if (GetDlgItem(skel[i])) GetDlgItem(skel[i])->ShowWindow(iTab == 1 ? SW_SHOW : SW_HIDE);
		static const UINT saving[] = { IDC_V_INFO, IDC_V_ICONS };
		for (int i = 0; i < 2; i++) if (GetDlgItem(saving[i])) GetDlgItem(saving[i])->ShowWindow(iTab == 2 ? SW_SHOW : SW_HIDE);
		static const UINT bar[] = { IDC_B_INFO, IDC_B_ICONS };
		for (int i = 0; i < 2; i++) if (GetDlgItem(bar[i])) GetDlgItem(bar[i])->ShowWindow(iTab == 3 ? SW_SHOW : SW_HIDE);
	}

	afx_msg void OnTabChange(NMHDR *, LRESULT *pResult)
	{
		CTabCtrl *pTab = (CTabCtrl *)GetDlgItem(IDC_X_TAB);
		ShowTab(pTab ? pTab->GetCurSel() : 0);
		*pResult = 0;
	}

	void RefreshSkeleton()
	{
		Skeleton_Changed();
		CString s = Skeleton_HaveCopy() ? "Status: you have a copy, in " : "Status: no copy yet. It would go in ";
		s += Skeleton_Dir().c_str();
		SetDlgItemText(IDC_S_STATUS, s);
		GetDlgItem(IDC_S_DELETE)->EnableWindow(Skeleton_HaveCopy());
	}

	afx_msg void OnSkelCopy()
	{
		// from the game folder in use; if none is known, or it has no skeleton, ask for the game's base folder
		std::string report;
		bool ok = Pk3_MountedGamedir()[0] && Skeleton_CopyFromGame("", report);
		if (!ok)
		{
			BROWSEINFO bi = {0};
			bi.hwndOwner = m_hWnd;
			bi.lpszTitle = "Select your game's 'base' folder (for example ...\\Jedi Academy\\GameData\\base)";
			bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
			LPITEMIDLIST pidl = SHBrowseForFolder(&bi);
			if (!pidl) { RefreshSkeleton(); return; }
			char path[MAX_PATH] = { 0 };
			BOOL bPath = SHGetPathFromIDList(pidl, path);
			CoTaskMemFree(pidl);
			if (!bPath) return;
			ok = Skeleton_CopyFromGame(path, report);
		}
		Say(this, CStringW(report.c_str()), ok ? MB_ICONINFORMATION : MB_ICONWARNING);
		RefreshSkeleton();
	}

	afx_msg void OnSkelDelete()
	{
		if (::MessageBoxW(m_hWnd, L"Delete your skeleton copy (_humanoid.gla, animation.cfg, animevents.cfg) from the skeleton folder?",
				L"Skeleton", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
		std::string report;
		Skeleton_DeleteCopy(report);
		Say(this, CStringW(report.c_str()));
		RefreshSkeleton();
	}

	afx_msg void OnSkelOpen()
	{
		::ShellExecuteA(m_hWnd, "open", Skeleton_Dir().c_str(), NULL, NULL, SW_SHOWNORMAL);
		RefreshSkeleton();
	}

	afx_msg void OnMenuIcons() { MenuIcons_SetEnabled(IsDlgButtonChecked(IDC_V_ICONS) != 0); }

	afx_msg void OnBarIcons() { Studio_BarSetIcons(IsDlgButtonChecked(IDC_B_ICONS) != 0); }

	afx_msg void OnSkelMode()
	{
		Skeleton_SetMode(IsDlgButtonChecked(IDC_S_ALWAYS) ? SKELETON_ALWAYS : SKELETON_FALLBACK);
	}

	static void Say(CWnd *p, const CStringW &t, UINT icon = MB_ICONINFORMATION) { ::MessageBoxW(p->m_hWnd, t, L"ModView settings", MB_OK | icon); }

	afx_msg void OnAdd()
	{
		if (::MessageBoxW(m_hWnd,
				L"This will add one entry to the Windows registry:\n\n"
				L"HKEY_CURRENT_USER\\" + CStringW(RegAssoc_DefaultKey()) + L"\n\n"
				L"A backup of that key's current state is saved first, and you can undo this with 'Remove it' at any time.\n\nAdd it now?",
				L"Add right-click entry", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

		CStringW bk = BackupFolder() + L"\\before_add_" + TimeStamp() + L".reg";
		std::wstring err;
		if (!RegAssoc_WriteBackup(RegAssoc_DefaultKey(), bk, err))
		{
			Say(this, L"The backup could not be made, so nothing was changed.\n\n" + CStringW(err.c_str()), MB_ICONWARNING);
			return;
		}
		if (!RegAssoc_Register(RegAssoc_DefaultKey(), ExePath(), err))
		{
			Say(this, L"Could not add the entry.\n\n" + CStringW(err.c_str()), MB_ICONWARNING);
			return;
		}
		Say(this, L"Added. Right-click a .pk3 in Explorer (on Windows 11: 'Show more options') and choose 'Open in ModView Mini-Studio'.\n\n"
				  L"Backup of the previous state:\n" + bk);
		Refresh();
	}

	afx_msg void OnRemove()
	{
		if (::MessageBoxW(m_hWnd, L"Remove the 'Open in ModView Mini-Studio' entry from the .pk3 right-click menu?\nA backup of it is saved first.",
				L"Remove right-click entry", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

		CStringW bk = BackupFolder() + L"\\before_remove_" + TimeStamp() + L".reg";
		std::wstring err;
		if (!RegAssoc_WriteBackup(RegAssoc_DefaultKey(), bk, err))
		{
			Say(this, L"The backup could not be made, so nothing was changed.\n\n" + CStringW(err.c_str()), MB_ICONWARNING);
			return;
		}
		if (!RegAssoc_Unregister(RegAssoc_DefaultKey(), err))
		{
			Say(this, L"Could not remove the entry.\n\n" + CStringW(err.c_str()), MB_ICONWARNING);
			return;
		}
		Say(this, L"Removed. The right-click menu is back to how it was.\n\nBackup of what was removed:\n" + bk);
		Refresh();
	}

	afx_msg void OnBackup()
	{
		CString defName = CString(L"modview_pk3_entry_backup_" + TimeStamp() + L".reg");
		CFileDialog dlg(FALSE, "reg", defName, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, "Registry files (*.reg)|*.reg||", this);
		CStringW dir = BackupFolder();
		CString dirA(dir);
		dlg.m_ofn.lpstrInitialDir = (LPCTSTR)dirA;
		if (dlg.DoModal() != IDOK) return;
		std::wstring err;
		if (!RegAssoc_WriteBackup(RegAssoc_DefaultKey(), CStringW(dlg.GetPathName()), err))
			Say(this, L"The backup could not be written.\n\n" + CStringW(err.c_str()), MB_ICONWARNING);
		else
			Say(this, L"Saved. It records the entry as it is right now (or that it is absent), and can be restored here or by double-clicking the file in Explorer.");
	}

	afx_msg void OnRestore()
	{
		CFileDialog dlg(TRUE, "reg", NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, "Registry files (*.reg)|*.reg||", this);
		CStringW dir = BackupFolder();
		CString dirA(dir);
		dlg.m_ofn.lpstrInitialDir = (LPCTSTR)dirA;
		if (dlg.DoModal() != IDOK) return;
		std::wstring err;
		if (!RegAssoc_RestoreFromBackup(RegAssoc_DefaultKey(), CStringW(dlg.GetPathName()), err))
			Say(this, L"Nothing was changed.\n\n" + CStringW(err.c_str()), MB_ICONWARNING);
		else
			Say(this, L"Restored from the backup.");
		Refresh();
	}

	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CSettingsDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_BN_CLICKED(IDC_X_ADD, OnAdd)
	ON_BN_CLICKED(IDC_X_REMOVE, OnRemove)
	ON_BN_CLICKED(IDC_X_BACKUP, OnBackup)
	ON_BN_CLICKED(IDC_X_RESTORE, OnRestore)
	ON_NOTIFY(TCN_SELCHANGE, IDC_X_TAB, OnTabChange)
	ON_BN_CLICKED(IDC_S_COPY, OnSkelCopy)
	ON_BN_CLICKED(IDC_S_DELETE, OnSkelDelete)
	ON_BN_CLICKED(IDC_S_OPEN, OnSkelOpen)
	ON_BN_CLICKED(IDC_S_FALLBACK, OnSkelMode)
	ON_BN_CLICKED(IDC_S_ALWAYS, OnSkelMode)
	ON_BN_CLICKED(IDC_V_ICONS, OnMenuIcons)
	ON_BN_CLICKED(IDC_B_ICONS, OnBarIcons)
END_MESSAGE_MAP()

}	// anonymous namespace


void Settings_Open(CWnd *pParent)
{
	CSettingsDlg dlg;
	dlg.Run(pParent);
}
