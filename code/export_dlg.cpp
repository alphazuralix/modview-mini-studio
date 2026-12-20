// Filename:-	export_dlg.cpp
//
// Studio > Export recolor...: turns the recolor layers into files the game uses, four ways:
//   0. an extra skin of the same character      small pk3 next to the original, needs the original installed
//   1. a new separate character                 renamed copy (models/players/<new>/) with everything, works on its own
//   2. the original pk3 as a new version        <original>_v2.pk3 (v3 ...) with the new skin in it; the old one is moved
//                                               to GameData/ministudio_backups so only the new version is loaded
//   3. into the original pk3 itself             after a warning, with a backup copy in GameData/ministudio_backups
//
// The game rules this follows (from the JKHub skinning tutorials and the OpenJK source):
//  - a skin is models/players/<model>/model_<skin>.skin; the character menu lists it only with icon_<skin>.jpg/png/tga
//  - the menu finds a model folder only through a folder entry in a pk3, so every pk3 written here has them
//  - pk3s load in name order and the later one wins a file both have, so new files get new names instead of
//    replacing the original's
//

#include "stdafx.h"
#include <memory>
#include "includes.h"
#include "model.h"
#include "pk3.h"
#include "recolor.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "dlg_template.h"
#include <string>
#include <vector>
#include <set>
#include <algorithm>

void R_LoadImage2(const char *name, byte **pic, int *width, int *height);	// r_image.cpp: any image the game can see, malloc'd RGBA

namespace {

enum { MODE_EXTRA, MODE_NEWCHAR, MODE_VERSION, MODE_SAMEPK3, MODE_BAKE, MODE_COUNT };

#define IDE_MODE0		1100		// .. +3, radio buttons
#define IDE_SKIN		1110
#define IDE_NEWNAME		1111
#define IDE_ICON		1112
#define IDE_LAYERS		1113
#define IDE_PATH		1114
#define IDE_BROWSE		1115
#define IDE_HINT		1116
#define IDE_SOURCE		1117
#define IDE_NEWNAME_L	1118
#define IDE_METAL		1119
#define IDE_FX			1120
#define IDE_FXC1		1121
#define IDE_FXC2		1122
#define IDE_FX_L		1123

std::string Lower(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string Back(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '/') s[i] = '\\'; return s; }
std::string DirOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? "" : f.substr(0, i); }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? f : f.substr(i + 1); }
std::string NoExtOf(const std::string &p) { size_t s = p.find_last_of('/'), d = p.find_last_of('.'); return (d != std::string::npos && (s == std::string::npos || d > s)) ? p.substr(0, d) : p; }
std::string StemOf(const std::string &p) { std::string n = NameOf(p); size_t i = n.find_last_of('.'); return i == std::string::npos ? n : n.substr(0, i); }
bool Exists(const std::string &p) { return ::GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// replace every "models/players/<old>/" (any case) with "models/players/<new>/"
std::string ReplaceFolder(const std::string &text, const std::string &oldName, const std::string &newName)
{
	std::string from = "models/players/" + Lower(oldName) + "/", to = "models/players/" + newName + "/";
	std::string low = Lower(Fwd(text)), out;
	size_t i = 0;
	while (i < text.size())
	{
		if (low.compare(i, from.size(), from) == 0) { out += to; i += from.size(); }
		else out += text[i++];
	}
	return out;
}

// "mymodel_v3" -> "mymodel", 3 ("mymodel" -> "mymodel", 1)
std::string VersionStem(const std::string &stem, int &iVersion)
{
	iVersion = 1;
	std::string l = Lower(stem);
	size_t u = l.rfind("_v");
	if (u != std::string::npos && u + 2 < l.size() && l.find_first_not_of("0123456789", u + 2) == std::string::npos)
	{
		iVersion = atoi(l.c_str() + u + 2);
		return stem.substr(0, u);
	}
	return stem;
}

// GameData/ministudio_backups/<name> (with a time stamp if that name is taken); "" if the folder can't be made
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

// the files of the pk3 with the new ones added; files of the same name are replaced (listed in strReplaced)
void MergeInto(FileBundle_t &pk3Files, const FileBundle_t &add, std::string &strReplaced)
{
	for (size_t a = 0; a < add.size(); a++)
	{
		bool bFound = false;
		for (size_t i = 0; i < pk3Files.size() && !bFound; i++)
			if (Lower(Fwd(pk3Files[i].first)) == Lower(Fwd(add[a].first))) { pk3Files[i].second = add[a].second; bFound = true; strReplaced += "  " + add[a].first + "\n"; }
		if (!bFound) pk3Files.push_back(add[a]);
	}
}

class CExportDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)

	int			m_mode = MODE_EXTRA;
	std::string	m_model, m_folder;		// "kyle", "models/players/kyle"
	std::string	m_source;				// the pk3 the model comes from ("" = loose files or the game's own archives)
	std::string	m_base;					// the game folder being read, forward slashes, trailing slash
	bool		m_bPathEdited = false;
	std::string	m_report;
	bool		m_bOk = false;
	RecolorFx_t	m_fx;

	CString Text(int id) { CString s; GetDlgItemText(id, s); s.Trim(); return s; }

	std::string SkinName() { return Edit_CleanName(Text(IDE_SKIN)); }
	std::string NewName()  { return Edit_CleanName(Text(IDE_NEWNAME)); }

	std::string DefaultPath()
	{
		std::string dir = m_source.empty() ? m_base.substr(0, m_base.size() - 1) : DirOf(m_source);
		std::string skin = SkinName(); if (skin.empty()) skin = "recolor";
		std::string stem = m_source.empty() ? m_model : StemOf(m_source);
		switch (m_mode)
		{
			case MODE_EXTRA:	return Back(dir + "/" + stem + "_" + skin + ".pk3");
			case MODE_NEWCHAR:	{ std::string n = NewName(); if (n.empty()) n = m_model + "_" + skin; return Back(dir + "/" + n + ".pk3"); }
			case MODE_VERSION:
			case MODE_BAKE:
			{
				int v = 1;
				std::string root = VersionStem(StemOf(m_source), v);
				for (v = v + 1; Exists(dir + "/" + root + "_v" + std::to_string((long long)v) + ".pk3"); v++) {}
				return Back(dir + "/" + root + "_v" + std::to_string((long long)v) + ".pk3");
			}
			default:			return Back(m_source);
		}
	}

	void Refresh()
	{
		for (int i = 0; i < MODE_COUNT; i++) if (IsDlgButtonChecked(IDE_MODE0 + i)) m_mode = i;
		GetDlgItem(IDE_NEWNAME)->EnableWindow(m_mode == MODE_NEWCHAR);
		GetDlgItem(IDE_NEWNAME_L)->EnableWindow(m_mode == MODE_NEWCHAR);
		bool bPath = m_mode == MODE_EXTRA || m_mode == MODE_NEWCHAR || m_mode == MODE_BAKE;
		GetDlgItem(IDE_PATH)->EnableWindow(bPath);
		GetDlgItem(IDE_BROWSE)->EnableWindow(bPath);
		GetDlgItem(IDE_SKIN)->EnableWindow(m_mode != MODE_BAKE);
		if (!m_bPathEdited || !bPath) SetDlgItemText(IDE_PATH, DefaultPath().c_str());

		std::string skin = SkinName(); if (skin.empty()) skin = "<name>";
		std::string hint;
		switch (m_mode)
		{
			case MODE_EXTRA:
				hint = "In game: pick '" + skin + "' as a skin of " + m_model + " in the character menu, or type /model " + m_model + "/" + skin +
					   " in the console. The original pk3 must stay installed; players without this pk3 see the original.";
				break;
			case MODE_NEWCHAR:
				hint = "Makes a character of its own (models/players/" + (NewName().empty() ? m_model + "_" + skin : NewName()) +
					   "/) with the model, all its textures, shaders and sounds, so it works even without the original. Bigger file.";
				break;
			case MODE_VERSION:
				hint = "Writes " + NameOf(DefaultPath()) + ": everything of " + NameOf(m_source) + " plus the new skin '" + skin +
					   "'. The old pk3 is moved to GameData\\ministudio_backups so the game loads only the new version.";
				break;
			case MODE_BAKE:
				hint = "Writes a copy of " + NameOf(m_source) + " whose own textures carry the recolor (same file names), so every skin and part skin of " + m_model +
					   " gets the new colors. Only layers that aren't limited to surfaces are used. You are asked whether to move the old pk3 to GameData\\ministudio_backups.";
				break;
			default:
				hint = "Adds the new skin '" + skin + "' into " + NameOf(m_source) + " itself. A copy of the pk3 as it is now goes to "
					   "GameData\\ministudio_backups first. Files of the same name inside it get replaced.";
				break;
		}
		SetDlgItemText(IDE_HINT, hint.c_str());
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		m_model = Edit_ModelName();
		m_folder = Edit_ModelFolder();
		m_base = Edit_BaseFolder();
		std::string rel = Fwd(Model_GetFilename(Model_GetPrimaryHandle()));
		m_source = Fwd(Pk3_SourcePathOf((m_base + rel).c_str()));
		if (Lower(NameOf(m_source)).compare(0, 6, "assets") == 0) m_source.clear();	// the game's own archives are never rewritten

		SetDlgItemText(IDE_SOURCE, m_source.empty()
			? ("Model: " + m_model + "  (from loose files or the game's own archives: only the first two ways are possible)").c_str()
			: ("Model: " + m_model + "  from " + NameOf(m_source)).c_str());
		SetDlgItemText(IDE_SKIN, "recolor");
		CheckDlgButton(IDE_MODE0, BST_CHECKED);
		CheckDlgButton(IDE_ICON, BST_CHECKED);
		CheckDlgButton(IDE_LAYERS, BST_CHECKED);
		{
			CComboBox *pFx = (CComboBox *)GetDlgItem(IDE_FX);
			pFx->AddString("None");
			pFx->AddString("Burning: flames rise over the body");
			pFx->AddString("Electric aura: lightning and a glowing outline");
			pFx->SetCurSel(0);
			OnFxChange();
		}
		if (m_source.empty()) { GetDlgItem(IDE_MODE0 + MODE_VERSION)->EnableWindow(FALSE); GetDlgItem(IDE_MODE0 + MODE_SAMEPK3)->EnableWindow(FALSE); GetDlgItem(IDE_MODE0 + MODE_BAKE)->EnableWindow(FALSE); }
		Refresh();
		if (!m_lay.Finish(this, "Dlg_Export")) CenterWindow(GetParent());
		GetDlgItem(IDE_SKIN)->SetFocus();
		((CEdit *)GetDlgItem(IDE_SKIN))->SetSel(0, -1);
		return FALSE;
	}

	afx_msg void OnMode(UINT) { Refresh(); }
	afx_msg void OnNameChange() { if (m_hWnd) Refresh(); }
	afx_msg void OnFxChange()
	{
		int t = ((CComboBox *)GetDlgItem(IDE_FX))->GetCurSel(); if (t < 0) t = 0;
		RecolorFx_Defaults(t, m_fx);
		GetDlgItem(IDE_FXC1)->EnableWindow(t != RECOLOR_FX_NONE);
		GetDlgItem(IDE_FXC2)->EnableWindow(t != RECOLOR_FX_NONE);
		SetDlgItemText(IDE_FX_L, t == RECOLOR_FX_FIRE ? "flames, hot cores" : t == RECOLOR_FX_ELECTRIC ? "the two colours" : "");
		GetDlgItem(IDE_FXC1)->Invalidate(); GetDlgItem(IDE_FXC2)->Invalidate();
	}
	afx_msg void OnFxColour(UINT id)
	{
		unsigned char *c = id == IDE_FXC1 ? m_fx.c1 : m_fx.c2;
		CColorDialog dlg(RGB(c[0], c[1], c[2]), CC_FULLOPEN | CC_ANYCOLOR | CC_RGBINIT, this);
		if (dlg.DoModal() != IDOK) return;
		COLORREF r = dlg.GetColor(); c[0] = GetRValue(r); c[1] = GetGValue(r); c[2] = GetBValue(r);
		GetDlgItem(id)->Invalidate();
	}
	afx_msg void OnDrawItem(int id, LPDRAWITEMSTRUCT p)
	{
		if (id != IDE_FXC1 && id != IDE_FXC2) { CDialog::OnDrawItem(id, p); return; }
		const unsigned char *c = id == IDE_FXC1 ? m_fx.c1 : m_fx.c2;
		CDC *dc = CDC::FromHandle(p->hDC);
		CRect r(p->rcItem);
		dc->DrawFrameControl(&r, DFC_BUTTON, DFCS_BUTTONPUSH | ((p->itemState & ODS_SELECTED) ? DFCS_PUSHED : 0));
		r.DeflateRect(4, 4);
		if (p->itemState & ODS_DISABLED) dc->FillSolidRect(&r, ::GetSysColor(COLOR_BTNFACE));
		else { dc->FillSolidRect(&r, RGB(c[0], c[1], c[2])); dc->FrameRect(&r, CBrush::FromHandle((HBRUSH)::GetStockObject(BLACK_BRUSH))); }
		if (p->itemState & ODS_FOCUS) { CRect f(p->rcItem); f.DeflateRect(2, 2); dc->DrawFocusRect(&f); }
	}
	afx_msg void OnPathChange() { if (GetFocus() == GetDlgItem(IDE_PATH)) m_bPathEdited = true; }
	afx_msg void OnBrowse()
	{
		CString cur = Text(IDE_PATH);
		CFileDialog dlg(FALSE, "pk3", NameOf((LPCSTR)cur).c_str(), OFN_HIDEREADONLY, "pk3 files (*.pk3)|*.pk3||", this);
		std::string dir = Back(DirOf((LPCSTR)cur));
		dlg.m_ofn.lpstrInitialDir = dir.c_str();
		if (dlg.DoModal() == IDOK) { SetDlgItemText(IDE_PATH, dlg.GetPathName()); m_bPathEdited = true; }
	}

	bool Fail(const std::string &s) { AfxMessageBox(s.c_str(), MB_ICONWARNING); return false; }

	bool DoExport()
	{
		// "Menu picture" off: no pictures for this save at all, also not for other skins that lack one
		std::unique_ptr<MenuIconsOff> noIcons(IsDlgButtonChecked(IDE_ICON) ? NULL : new MenuIconsOff);
		if (m_mode == MODE_BAKE) return DoBake();
		std::string skin = SkinName();
		if (skin.empty()) return Fail("Type a name for the new skin (letters, digits, _).");
		std::string path = (LPCSTR)Text(IDE_PATH);
		if (m_mode >= MODE_VERSION) path = DefaultPath();
		if (path.empty()) return Fail("Pick where to save the pk3.");
		if (Lower(path).size() < 4 || Lower(path).substr(Lower(path).size() - 4) != ".pk3") path += ".pk3";

		std::string newName;
		if (m_mode == MODE_NEWCHAR)
		{
			newName = NewName();
			if (newName.empty()) newName = m_model + "_" + skin;
			if (newName == Lower(m_model)) return Fail("The new character needs a name of its own (not '" + m_model + "').");
			if (Pk3_Exists(("models/players/" + newName + "/model.glm").c_str()) || Exists(m_base + "models/players/" + newName))
				if (AfxMessageBox(("There already is a character called '" + newName + "'. The new pk3 would mix with it in the game. Go on anyway?").c_str(),
								  MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return false;
		}
		else
		{
			if (skin == "default" || skin == "red" || skin == "blue")
				return Fail("'" + skin + "' is a skin the game picks by itself (the normal look and the two team colors). Use another name, "
							"so your original stays as it is and the recolor is a skin of its own.");
			std::string existing = m_folder + "/model_" + skin + ".skin";
			if (Pk3_Exists(existing.c_str()) || Exists(m_base + existing))
				if (AfxMessageBox(("This model already has a skin called '" + skin + "'. The export would replace it in the game. Use that name anyway?").c_str(),
								  MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return false;
		}
		bool bAddTo = false;		// the pk3 is there already: a skin pack getting one more skin
		if (m_mode <= MODE_NEWCHAR)
		{
			std::string why;
			if (Exists(path) && m_mode == MODE_EXTRA && Lower(Fwd(path)) != Lower(m_source))
			{
				int a = AfxMessageBox((NameOf(path) + " is there already.\n\nYES = add the new skin to it (everything in it stays; files of the same name are replaced)\n"
									   "NO = replace the whole pk3 with just this skin").c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
				if (a == IDCANCEL) return false;
				bAddTo = a == IDYES;
			}
			if (!bAddTo && Exists(path) && Pk3_IsMountedFile(path.c_str()))
				return Fail("Mini-Studio is reading models from " + NameOf(path) + " right now; replacing it would throw away what else is in it. Pick another name, or add to it.");
			if (!bAddTo && !Pk3Target_IsAllowed(path.c_str(), why)) return Fail(why);
			if (bAddTo && Lower(NameOf(path)).compare(0, 6, "assets") == 0) return Fail("That is one of the game's own archives.");
		}

		// the menu picture is taken from the 3D view, so get this window out of the way first
		std::string icon;
		if (IsDlgButtonChecked(IDE_ICON))
		{
			ShowWindow(SW_HIDE);
			AfxGetMainWnd()->UpdateWindow();
			if (!Icon_RenderJPG(128, icon)) AfxMessageBox("Could not take the menu picture of the model; exporting without it.");
			ShowWindow(SW_SHOW);
		}

		CWaitCursor wait;
		FileBundle_t files;
		std::string strBuild;
		const char *psSkinBase = m_mode == MODE_NEWCHAR ? "model_default" : NULL;
		if (!Recolor_BuildFiles(skin.c_str(), psSkinBase, icon.empty() ? NULL : &icon, IsDlgButtonChecked(IDE_LAYERS) != 0, files, strBuild, IsDlgButtonChecked(IDE_METAL) != 0, &m_fx))
			return Fail(strBuild);

		std::string err, extra;
		switch (m_mode)
		{
			case MODE_EXTRA:
				if (bAddTo)
				{
					FileBundle_t merged;
					if (Pk3_ExtractAll(path.c_str(), merged) < 0) return Fail("Could not read " + Back(path) + ", so nothing was changed.");
					std::string replaced;
					MergeInto(merged, files, replaced);
					bool bMounted = Pk3_IsMountedFile(path.c_str());
					if (!Zip_WriteFiles(path.c_str(), merged, err)) return Fail(err + "\n\n" + NameOf(path) + " is unchanged.");
					if (bMounted) Pk3_RenameMounted(path.c_str(), path.c_str()); else Pk3Target_Written(path.c_str());
					strBuild += "\nAdded to the skin pack (" + std::to_string((long long)merged.size()) + " files in it now)" + (replaced.empty() ? "." : "; replaced:\n" + replaced);
				}
				else
				{
					if (!Zip_WriteFiles(path.c_str(), files, err)) return Fail(err);
					Pk3Target_Written(path.c_str());
				}
				m_report = "Saved " + Back(path) + "\n\n" + strBuild + "\n\nIn game: pick '" + skin + "' for " + m_model +
						   " in the character menu, or type /model " + m_model + "/" + skin + " in the console.\n"
						   "Keep the original pk3 installed: this one only adds the new skin.";
				break;

			case MODE_NEWCHAR:
			{
				std::string summary; size_t bytes = 0;
				Bundle_CompleteForSkins(files, summary, bytes);		// model, untouched textures, shader files, sounds
				FileBundle_t renamed;
				std::string fromDir = "models/players/" + Lower(m_model) + "/";
				for (size_t i = 0; i < files.size(); i++)
				{
					std::string n = files[i].first, l = Lower(Fwd(n)), data = files[i].second;
					if (l.compare(0, fromDir.size(), fromDir) == 0) n = "models/players/" + newName + "/" + n.substr(fromDir.size());
					if (l.compare(0, 8, "shaders/") == 0) n = "shaders/" + newName + "_" + StemOf(n) + ".shader";	// never clobber the original's shader files
					std::string ext = Lower(n.substr(n.find_last_of('.') == std::string::npos ? n.size() : n.find_last_of('.')));
					if (ext == ".skin" || ext == ".shader") data = ReplaceFolder(data, m_model, newName);
					renamed.push_back(std::make_pair(n, data));
				}
				// team games use model_red / model_blue (and the team menus their icons): same look, so the character works there too
				{
					std::string dir = "models/players/" + newName + "/";
					std::string skinText, iconData;
					for (size_t i = 0; i < renamed.size(); i++)
					{
						if (Lower(renamed[i].first) == dir + "model_default.skin") skinText = renamed[i].second;
						if (Lower(renamed[i].first) == dir + "icon_default.jpg") iconData = renamed[i].second;
					}
					const char *team[2] = { "red", "blue" };
					for (int k = 0; k < 2 && !skinText.empty(); k++)
					{
						renamed.push_back(std::make_pair(dir + "model_" + team[k] + ".skin", skinText));
						if (!iconData.empty()) renamed.push_back(std::make_pair(dir + "icon_" + team[k] + ".jpg", iconData));
					}
				}
				if (!Zip_WriteFiles(path.c_str(), renamed, err)) return Fail(err);
				Pk3Target_Written(path.c_str());
				char sNum[64]; sprintf(sNum, "%d files", (int)renamed.size());
				m_report = "Saved " + Back(path) + " (" + sNum + ")\n\nA new character: models/players/" + newName + "/\n" + strBuild +
						   (summary.empty() ? "" : "\n" + summary) + "\n\nIn game: pick '" + newName + "' in the character menu, or type /model " + newName + " in the console.";
				break;
			}

			case MODE_VERSION:
			case MODE_SAMEPK3:
			{
				FileBundle_t all;
				if (Pk3_ExtractAll(m_source.c_str(), all) < 0) return Fail("Could not read " + Back(m_source) + ".");
				std::string replaced;
				FileBundle_t merged = all;
				MergeInto(merged, files, replaced);
				if (m_mode == MODE_SAMEPK3)
				{
					std::string q = "Add the new skin '" + skin + "' into " + NameOf(m_source) + " itself?\n\n";
					q += replaced.empty() ? "Nothing in it gets replaced; " + std::to_string((long long)files.size()) + " files are added.\n"
										  : "These files in it get REPLACED:\n" + replaced;
					q += "\nA copy of the pk3 as it is now is saved in GameData\\ministudio_backups first.\n"
						 "Changing a released pk3 in place means players with the old one get a mismatch on servers that check files; "
						 "'new version' is the safer way.";
					if (AfxMessageBox(q.c_str(), MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return false;
				}
				std::string backup = BackupPathFor(m_source);
				if (backup.empty()) return Fail("Could not make the folder GameData\\ministudio_backups for the backup, so nothing was changed.");
				if (m_mode == MODE_SAMEPK3)
				{
					if (!::CopyFileA(Back(m_source).c_str(), Back(backup).c_str(), TRUE)) return Fail("Could not save the backup copy, so nothing was changed.");
					if (!Zip_WriteFiles(m_source.c_str(), merged, err)) return Fail(err + "\n\nThe original is unchanged (backup: " + Back(backup) + ").");
					Pk3_RenameMounted(m_source.c_str(), m_source.c_str());		// same name, new contents: read it again
					m_report = "Added the skin '" + skin + "' into " + Back(m_source) + ".\n" + strBuild +
							   (replaced.empty() ? "" : "\nReplaced:\n" + replaced) + "\n\nBackup of the old pk3: " + Back(backup);
				}
				else
				{
					if (!Zip_WriteFiles(path.c_str(), merged, err)) return Fail(err);
					if (!::MoveFileExA(Back(m_source).c_str(), Back(backup).c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH))
						extra = "\n\nCould not move the old " + NameOf(m_source) + " to GameData\\ministudio_backups. Remove it from the game folder yourself, "
								"so the game doesn't load both.";
					else extra = "\n\nThe old " + NameOf(m_source) + " was moved to " + Back(backup) + ".";
					Pk3_RenameMounted(m_source.c_str(), path.c_str());
					m_report = "Saved the new version " + Back(path) + "\n(" + std::to_string((long long)merged.size()) + " files: everything of " +
							   NameOf(m_source) + " plus the new skin '" + skin + "')\n" + strBuild + extra;
				}
				m_report += "\n\nIn game: pick '" + skin + "' for " + m_model + " in the character menu, or type /model " + m_model + "/" + skin + " in the console.";
				break;
			}
		}
		Recolor_MarkClean();
		return true;
	}

	// the recolor put into the pk3's own textures: every image in the model's folder, same name and format
	bool DoBake()
	{
		std::unique_ptr<MenuIconsOff> noIcons(IsDlgButtonChecked(IDE_ICON) ? NULL : new MenuIconsOff);
		std::string path = (LPCSTR)Text(IDE_PATH);
		if (path.empty()) return Fail("Pick where to save the new pk3.");
		if (Lower(path).size() < 4 || Lower(path).substr(Lower(path).size() - 4) != ".pk3") path += ".pk3";
		if (Lower(Fwd(path)) == Lower(m_source)) return Fail("Save it under a new name (the original is kept until you say so).");
		std::string why;
		if (Exists(path) && Pk3_IsMountedFile(path.c_str())) return Fail(NameOf(path) + " is being read right now; pick another name.");
		if (!Pk3Target_IsAllowed(path.c_str(), why)) return Fail(why);
		CWaitCursor wait;
		FileBundle_t files;
		if (Pk3_ExtractAll(m_source.c_str(), files) < 0) return Fail("Could not read " + Back(m_source) + ".");
		std::string dir = Lower(m_folder) + "/";
		int nDone = 0, nSkipped = 0;
		std::string skipped;
		for (size_t i = 0; i < files.size(); i++)
		{
			std::string rel = Fwd(files[i].first), low = Lower(rel);
			if (low.compare(0, dir.size(), dir) != 0) continue;
			std::string ext = low.substr(low.find_last_of('.') == std::string::npos ? low.size() : low.find_last_of('.'));
			if (ext != ".jpg" && ext != ".jpeg" && ext != ".tga" && ext != ".png") continue;
			if (low.find("/icon_") != std::string::npos) continue;		// menu pictures stay as they are
			byte *pic = NULL; int w = 0, h = 0;
			R_LoadImage2(rel.c_str(), &pic, &w, &h);
			if (!pic || w <= 0 || h <= 0) { nSkipped++; skipped += "  " + rel + "\n"; if (pic) free(pic); continue; }
			std::vector<unsigned char> px(pic, pic + (size_t)w * h * 4);
			free(pic);
			Recolor_ApplyToPixelsAll(NoExtOf(low).c_str(), &px[0], w, h);
			std::string data = ext == ".tga" ? Tga_FromRGBA(px, w, h) : ext == ".png" ? Png_FromRGBA(px, w, h) : Jpg_FromRGBA(px, w, h, 95);
			if (data.empty()) { nSkipped++; skipped += "  " + rel + " (could not encode)\n"; continue; }
			files[i].second = data;
			nDone++;
		}
		if (!nDone) return Fail("No texture of " + m_folder + " could be read from " + NameOf(m_source) + ".");
		if (IsDlgButtonChecked(IDE_LAYERS)) files.push_back(std::make_pair(m_folder + "/baked_recolor.mvrecolor", Recolor_LayersText()));
		std::string err;
		if (!Zip_WriteFiles(path.c_str(), files, err)) return Fail(err);
		Pk3Target_Written(path.c_str());
		m_report = "Saved " + Back(path) + "\n" + std::to_string((long long)nDone) + " texture(s) of " + m_model + " recolored in place; skins, part skins, shaders and sounds as they were." +
				   (skipped.empty() ? "" : "\nNot read:\n" + skipped);
		if (AfxMessageBox(("Move the old " + NameOf(m_source) + " to GameData\\ministudio_backups, so the game loads only " + NameOf(path) + "?\n\n"
						   "(Both use the same file names, so with both installed only one of them shows.)").c_str(), MB_YESNO | MB_ICONQUESTION) == IDYES)
		{
			std::string backup = BackupPathFor(m_source);
			if (!backup.empty() && ::MoveFileExA(Back(m_source).c_str(), Back(backup).c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH))
			{
				m_report += "\n\nThe old " + NameOf(m_source) + " was moved to " + Back(backup) + ".";
				Pk3_RenameMounted(m_source.c_str(), path.c_str());
			}
			else m_report += "\n\nCould not move the old pk3; remove it from the game folder yourself.";
		}
		Recolor_MarkClean();
		return true;
	}

	virtual void OnOK()
	{
		if (DoExport()) { m_bOk = true; CDialog::OnOK(); }
		else if (!IsWindowVisible()) ShowWindow(SW_SHOW);
	}
	DECLARE_MESSAGE_MAP()
};

BEGIN_MESSAGE_MAP(CExportDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_CONTROL_RANGE(BN_CLICKED, IDE_MODE0, IDE_MODE0 + MODE_COUNT - 1, OnMode)
	ON_EN_CHANGE(IDE_SKIN, OnNameChange)
	ON_EN_CHANGE(IDE_NEWNAME, OnNameChange)
	ON_EN_CHANGE(IDE_PATH, OnPathChange)
	ON_BN_CLICKED(IDE_BROWSE, OnBrowse)
	ON_CBN_SELCHANGE(IDE_FX, OnFxChange)
	ON_CONTROL_RANGE(BN_CLICKED, IDE_FXC1, IDE_FXC2, OnFxColour)
	ON_WM_DRAWITEM()
END_MESSAGE_MAP()

}	// anonymous namespace


// ---------------------------------------------------------------------------------------- saving changes to a pk3
// Shared by the shader tools: puts a set of new / changed files into the game the way the user picks.

namespace {

#define IDP_MODE0	1200		// .. +2
#define IDP_PATH	1210
#define IDP_BROWSE	1211
#define IDP_HINT	1212

class CPk3OutDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::string m_source, m_addon, m_what;
	int m_mode = PK3OUT_VERSION;

	void Refresh()
	{
		for (int i = 0; i < 3; i++) if (IsDlgButtonChecked(IDP_MODE0 + i)) m_mode = i;
		GetDlgItem(IDP_PATH)->EnableWindow(m_mode == PK3OUT_ADDON);
		GetDlgItem(IDP_BROWSE)->EnableWindow(m_mode == PK3OUT_ADDON);
		std::string h;
		if (m_mode == PK3OUT_VERSION)
		{
			int v = 1; std::string root = VersionStem(StemOf(m_source), v);
			for (v = v + 1; Exists(DirOf(m_source) + "/" + root + "_v" + std::to_string((long long)v) + ".pk3"); v++) {}
			h = "Writes " + root + "_v" + std::to_string((long long)v) + ".pk3 (everything of " + NameOf(m_source) + " with " + m_what +
				") and moves the old pk3 to GameData\\ministudio_backups, so the game loads only the new version.";
		}
		else if (m_mode == PK3OUT_SAMEPK3) h = "Writes " + m_what + " into " + NameOf(m_source) + " itself, after saving a copy of it in GameData\\ministudio_backups.";
		else h = "Writes only " + m_what + " into a separate small pk3. Its name sorts after the original's, so the game uses its files over the original's.";
		SetDlgItemText(IDP_HINT, h.c_str());
	}
	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		SetDlgItemText(IDP_PATH, Back(m_addon).c_str());
		if (m_source.empty())
		{
			m_mode = PK3OUT_ADDON;
			GetDlgItem(IDP_MODE0 + PK3OUT_VERSION)->EnableWindow(FALSE);
			GetDlgItem(IDP_MODE0 + PK3OUT_SAMEPK3)->EnableWindow(FALSE);
		}
		CheckDlgButton(IDP_MODE0 + m_mode, BST_CHECKED);
		Refresh();
		if (!m_lay.Finish(this, "Dlg_Pk3Out")) CenterWindow(GetParent());
		return TRUE;
	}
	afx_msg void OnMode(UINT) { Refresh(); }
	afx_msg void OnBrowse()
	{
		CString cur; GetDlgItemText(IDP_PATH, cur);
		CFileDialog dlg(FALSE, "pk3", NameOf((LPCSTR)cur).c_str(), OFN_HIDEREADONLY | OFN_OVERWRITEPROMPT, "pk3 files (*.pk3)|*.pk3||", this);
		std::string dir = Back(DirOf((LPCSTR)cur));
		dlg.m_ofn.lpstrInitialDir = dir.c_str();
		if (dlg.DoModal() == IDOK) SetDlgItemText(IDP_PATH, dlg.GetPathName());
	}
	virtual void OnOK() { CString p; GetDlgItemText(IDP_PATH, p); m_addon = Fwd((LPCSTR)p); CDialog::OnOK(); }
	DECLARE_MESSAGE_MAP()
};
BEGIN_MESSAGE_MAP(CPk3OutDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_CONTROL_RANGE(BN_CLICKED, IDP_MODE0, IDP_MODE0 + 2, OnMode)
	ON_BN_CLICKED(IDP_BROWSE, OnBrowse)
END_MESSAGE_MAP()

}	// anonymous namespace

bool Pk3Out_Choose(CWnd *pParent, const char *psTitle, const char *psWhat, const std::string &source, const std::string &defaultAddon, int &mode, std::string &addonPath)
{
	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	std::wstring title(psTitle, psTitle + strlen(psTitle));
	CDlgTemplate t(title.c_str(), 320, 140);
	t.Add(C | SS_LEFT | SS_ENDELLIPSIS, 8, 8, 304, 10, 0xFFFF, CDlgTemplate::STATIC, source.empty() ? L"The files go into a new pk3." : L"How should the changes go into the game?");
	t.Add(C | T | WS_GROUP | BS_AUTORADIOBUTTON, 12, 22, 300, 12, IDP_MODE0 + PK3OUT_VERSION, CDlgTemplate::BUTTON, L"A new version of the pk3 (_v2, _v3 ...), the old one goes to the backups");
	t.Add(C | BS_AUTORADIOBUTTON, 12, 36, 300, 12, IDP_MODE0 + PK3OUT_SAMEPK3, CDlgTemplate::BUTTON, L"Into the pk3 itself (a backup copy is kept)");
	t.Add(C | BS_AUTORADIOBUTTON, 12, 50, 300, 12, IDP_MODE0 + PK3OUT_ADDON, CDlgTemplate::BUTTON, L"A separate add-on pk3 with only these files:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 24, 64, 228, 13, IDP_PATH, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_PUSHBUTTON, 258, 63, 54, 14, IDP_BROWSE, CDlgTemplate::BUTTON, L"Browse...");
	t.Add(C | SS_LEFT | SS_SUNKEN, 8, 84, 304, 30, IDP_HINT, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_DEFPUSHBUTTON, 202, 120, 54, 14, IDOK, CDlgTemplate::BUTTON, L"Save");
	t.Add(C | T | BS_PUSHBUTTON, 260, 120, 52, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Cancel");
	CPk3OutDlg dlg;
	dlg.m_source = Fwd(source); dlg.m_addon = Fwd(defaultAddon); dlg.m_what = psWhat; dlg.m_mode = mode;
	if (!dlg.InitModalIndirect(t.Get(), pParent) || dlg.DoModal() != IDOK) return false;
	mode = dlg.m_mode; addonPath = dlg.m_addon;
	return true;
}

static bool Pk3Out_SaveInner(const std::string &sourceIn, const FileBundle_t &files, int mode, const std::string &addonPath, std::string &report);
bool Pk3Out_Save(const std::string &sourceIn, const FileBundle_t &files, int mode, const std::string &addonPath, std::string &report)
{
	bool ok = Pk3Out_SaveInner(sourceIn, files, mode, addonPath, report);
	std::string mi = MenuIcons_LastReport();
	if (ok && !mi.empty()) report += "\n\n" + mi;
	return ok;
}
static bool Pk3Out_SaveInner(const std::string &sourceIn, const FileBundle_t &files, int mode, const std::string &addonPath, std::string &report)
{
	std::string source = Fwd(sourceIn), err;
	CWaitCursor wait;
	if (mode == PK3OUT_ADDON || source.empty())
	{
		std::string why, path = addonPath;
		if (Lower(path).size() < 4 || Lower(path).substr(Lower(path).size() - 4) != ".pk3") path += ".pk3";
		if (!Pk3Target_IsAllowed(path.c_str(), why)) { report = why; return false; }
		if (!Zip_WriteFiles(path.c_str(), files, err)) { report = err; return false; }
		Pk3Target_Written(path.c_str());
		report = "Saved " + Back(path) + " (" + std::to_string((long long)files.size()) + " files).";
		return true;
	}
	FileBundle_t merged;
	if (Pk3_ExtractAll(source.c_str(), merged) < 0) { report = "Could not read " + Back(source) + "."; return false; }
	std::string replaced;
	MergeInto(merged, files, replaced);
	std::string backup = BackupPathFor(source);
	if (backup.empty()) { report = "Could not make the folder GameData\\ministudio_backups for the backup, so nothing was changed."; return false; }
	if (mode == PK3OUT_SAMEPK3)
	{
		if (!::CopyFileA(Back(source).c_str(), Back(backup).c_str(), TRUE)) { report = "Could not save the backup copy, so nothing was changed."; return false; }
		if (!Zip_WriteFiles(source.c_str(), merged, err)) { report = err + "\n\nThe pk3 is unchanged (backup: " + Back(backup) + ")."; return false; }
		Pk3_RenameMounted(source.c_str(), source.c_str());
		report = "Saved into " + Back(source) + ".\n" + (replaced.empty() ? "" : "Replaced:\n" + replaced) + "\nBackup of the old pk3: " + Back(backup);
		return true;
	}
	int v = 1; std::string root = VersionStem(StemOf(source), v);
	for (v = v + 1; Exists(DirOf(source) + "/" + root + "_v" + std::to_string((long long)v) + ".pk3"); v++) {}
	std::string path = DirOf(source) + "/" + root + "_v" + std::to_string((long long)v) + ".pk3";
	if (!Zip_WriteFiles(path.c_str(), merged, err)) { report = err; return false; }
	std::string moved = ::MoveFileExA(Back(source).c_str(), Back(backup).c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH)
		? "The old " + NameOf(source) + " was moved to " + Back(backup) + "."
		: "Could not move the old " + NameOf(source) + " to GameData\\ministudio_backups; remove it from the game folder yourself.";
	Pk3_RenameMounted(source.c_str(), path.c_str());
	report = "Saved the new version " + Back(path) + ".\n" + (replaced.empty() ? "" : "Changed:\n" + replaced) + "\n" + moved;
	return true;
}

std::string Pk3Out_ModelSource(void)
{
	std::string rel = Fwd(Model_GetFilename(Model_GetPrimaryHandle()));
	std::string src = Fwd(Pk3_SourcePathOf((Edit_BaseFolder() + rel).c_str()));
	if (Lower(NameOf(src)).compare(0, 6, "assets") == 0) src.clear();
	return src;
}

void ExportDlg_Show(CWnd *pParent)
{
	if (RecolorLayers_Count() == 0) { AfxMessageBox("Add at least one recolor layer first (Studio > Recolor layers)."); return; }
	if (!Model_GetPrimaryHandle()) { AfxMessageBox("Open a model first."); return; }

	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Export recolor", 340, 294);
	t.Add(C | SS_LEFT | SS_ENDELLIPSIS, 8, 8, 324, 10, IDE_SOURCE, CDlgTemplate::STATIC, L"");
	t.Add(C | SS_LEFT, 8, 24, 60, 10, 0xFFFF, CDlgTemplate::STATIC, L"New skin name:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 72, 22, 120, 13, IDE_SKIN, CDlgTemplate::EDIT, L"");
	t.Add(C | SS_LEFT, 198, 24, 134, 10, 0xFFFF, CDlgTemplate::STATIC, L"letters, digits, _");

	t.Add(C | BS_GROUPBOX, 8, 42, 324, 96, 0xFFFF, CDlgTemplate::BUTTON, L"What to make");
	t.Add(C | T | WS_GROUP | BS_AUTORADIOBUTTON, 16, 54, 310, 12, IDE_MODE0 + MODE_EXTRA, CDlgTemplate::BUTTON, L"An extra skin of this character (small pk3, keeps the original as it is)");
	t.Add(C | BS_AUTORADIOBUTTON, 16, 68, 310, 12, IDE_MODE0 + MODE_NEWCHAR, CDlgTemplate::BUTTON, L"A new separate character (renamed copy that works on its own)");
	t.Add(C | SS_LEFT, 28, 83, 90, 10, IDE_NEWNAME_L, CDlgTemplate::STATIC, L"New character's name:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 112, 81, 120, 12, IDE_NEWNAME, CDlgTemplate::EDIT, L"");
	t.Add(C | BS_AUTORADIOBUTTON, 16, 96, 310, 12, IDE_MODE0 + MODE_VERSION, CDlgTemplate::BUTTON, L"A new version of the original pk3 (_v2, _v3 ...) with the new skin in it");
	t.Add(C | BS_AUTORADIOBUTTON, 16, 110, 310, 12, IDE_MODE0 + MODE_SAMEPK3, CDlgTemplate::BUTTON, L"Into the original pk3 itself (backup kept)");
	t.Add(C | BS_AUTORADIOBUTTON, 16, 124, 310, 12, IDE_MODE0 + MODE_BAKE, CDlgTemplate::BUTTON, L"Bake it into the pk3's own textures (a new pk3: every skin and part skin gets it)");

	t.Add(C | T | BS_AUTOCHECKBOX, 8, 146, 324, 12, IDE_ICON, CDlgTemplate::BUTTON, L"Menu picture: the model as it looks in the 3D view now (turn it the way you want first)");
	t.Add(C | T | BS_AUTOCHECKBOX, 8, 160, 324, 12, IDE_LAYERS, CDlgTemplate::BUTTON, L"Keep the recolor layers in the pk3, to reopen and tweak them later");
	t.Add(C | T | BS_AUTOCHECKBOX, 8, 174, 324, 12, IDE_METAL, CDlgTemplate::BUTTON, L"Metallic, glossy look for the recolored parts (chrome reflection and a strong shine)");
	t.Add(C | SS_LEFT, 8, 190, 30, 10, 0xFFFF, CDlgTemplate::STATIC, L"Effect:");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 40, 188, 170, 80, IDE_FX, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | T | BS_OWNERDRAW, 216, 187, 22, 14, IDE_FXC1, CDlgTemplate::BUTTON, L"Colour 1");
	t.Add(C | T | BS_OWNERDRAW, 242, 187, 22, 14, IDE_FXC2, CDlgTemplate::BUTTON, L"Colour 2");
	t.Add(C | SS_LEFT, 268, 190, 64, 10, IDE_FX_L, CDlgTemplate::STATIC, L"");

	t.Add(C | SS_LEFT, 8, 208, 40, 10, 0xFFFF, CDlgTemplate::STATIC, L"Save as:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 50, 206, 222, 13, IDE_PATH, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_PUSHBUTTON, 278, 205, 54, 14, IDE_BROWSE, CDlgTemplate::BUTTON, L"Browse...");

	t.Add(C | SS_LEFT | SS_SUNKEN, 8, 226, 324, 40, IDE_HINT, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_DEFPUSHBUTTON, 222, 274, 54, 14, IDOK, CDlgTemplate::BUTTON, L"Export");
	t.Add(C | T | BS_PUSHBUTTON, 280, 274, 52, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Cancel");

	CExportDlg dlg;
	if (!dlg.InitModalIndirect(t.Get(), pParent)) return;
	if (dlg.DoModal() == IDOK && dlg.m_bOk)
	{
		std::string r = dlg.m_report, mi = MenuIcons_LastReport();
		if (!mi.empty()) r += "\n\n" + mi;
		AfxMessageBox(r.c_str(), MB_ICONINFORMATION);
	}
}
