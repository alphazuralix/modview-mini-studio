// Filename:-	skeleton.cpp
//
// See skeleton.h.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "pk3.h"
#include "skeleton.h"
#include <shlobj.h>
#include <vector>

#define SKELETON_FOLDER_IN_GAME		"models/players/_humanoid/"

static const char *s_psFiles[] = { "_humanoid.gla", "animation.cfg", "animevents.cfg" };

static std::string	s_strDir;
static int			s_iMode = -1;		// read from the app's settings on first use
static int			s_iHave = -1;		// cached Skeleton_HaveCopy

static bool Exists(const std::string &p)
{
	DWORD a = ::GetFileAttributesA(p.c_str());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static std::string Norm(const char *ps)		// lower case, forward slashes
{
	std::string s = ps ? ps : "";
	for (size_t i = 0; i < s.size(); i++) s[i] = (s[i] == '\\') ? '/' : (char)tolower((unsigned char)s[i]);
	return s;
}

static std::string NormDir(const char *ps)
{
	std::string s = Norm(ps);
	if (!s.empty() && s[s.size() - 1] != '/') s += '/';
	return s;
}

std::string Skeleton_Dir(void)
{
	if (!s_strDir.empty()) return s_strDir;

	char exe[MAX_PATH] = { 0 };
	::GetModuleFileNameA(NULL, exe, MAX_PATH);
	std::string dir = exe;
	size_t n = dir.find_last_of("\\/");
	dir = (n == std::string::npos) ? std::string() : dir.substr(0, n + 1);
	std::string p = dir + "skeletons\\";
	::CreateDirectoryA(p.c_str(), NULL);
	std::string t = p + "write_test.tmp";
	FILE *f = fopen(t.c_str(), "wb");
	if (f) { fclose(f); ::DeleteFileA(t.c_str()); s_strDir = p; return s_strDir; }

	char doc[MAX_PATH] = { 0 };
	if (SUCCEEDED(::SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, 0, doc)))
	{
		std::string d = std::string(doc) + "\\ModView Mini-Studio\\";
		::CreateDirectoryA(d.c_str(), NULL);
		s_strDir = d + "skeletons\\";
	}
	else s_strDir = "skeletons\\";
	::CreateDirectoryA(s_strDir.c_str(), NULL);
	return s_strDir;
}

bool Skeleton_HaveCopy(void)
{
	if (s_iHave < 0) s_iHave = Exists(Skeleton_Dir() + "_humanoid.gla") ? 1 : 0;
	return s_iHave == 1;
}

void Skeleton_Changed(void) { s_iHave = -1; }

int Skeleton_Mode(void)
{
	if (s_iMode < 0) s_iMode = AfxGetApp()->GetProfileInt("Skeleton", "Mode", SKELETON_FALLBACK) == SKELETON_ALWAYS ? SKELETON_ALWAYS : SKELETON_FALLBACK;
	return s_iMode;
}

void Skeleton_SetMode(int iMode)
{
	s_iMode = (iMode == SKELETON_ALWAYS) ? SKELETON_ALWAYS : SKELETON_FALLBACK;
	AfxGetApp()->WriteProfileInt("Skeleton", "Mode", s_iMode);
}

bool Skeleton_Redirect(const char *psPath, std::string &strOut)
{
	if (!psPath || !psPath[0]) return false;
	// cheap test first: this runs for every file the program looks at
	const char *pu = NULL;
	for (const char *c = psPath; *c; c++) if ((*c == '_') && _strnicmp(c, "_humanoid", 9) == 0) { pu = c; break; }
	if (!pu || !Skeleton_HaveCopy()) return false;

	std::string n = Norm(psPath);
	size_t at = n.find(SKELETON_FOLDER_IN_GAME);
	if (at == std::string::npos) return false;
	std::string file = n.substr(at + strlen(SKELETON_FOLDER_IN_GAME));
	if (file.empty() || file.find('/') != std::string::npos) return false;

	std::string local = Skeleton_Dir() + file;
	if (!Exists(local)) return false;

	if (Skeleton_Mode() != SKELETON_ALWAYS)
	{
		// only when the game's own can't be found
		FILE *h = fopen(psPath, "rb");
		if (h) { fclose(h); return false; }
		if (Pk3_Exists(psPath)) return false;
	}
	strOut = local;
	return true;
}

static bool WriteAll(const std::string &path, const void *p, size_t n)
{
	std::string tmp = path + ".tmp";
	FILE *f = fopen(tmp.c_str(), "wb");
	if (!f) return false;
	bool ok = fwrite(p, 1, n, f) == n;
	ok = (fclose(f) == 0) && ok;
	if (ok) ok = ::MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
	if (!ok) ::DeleteFileA(tmp.c_str());
	return ok;
}

// reads one file of the game as it is (loose file first, then the mounted pk3s), never the copy
static bool ReadGameRaw(const std::string &full, std::vector<char> &out)
{
	out.clear();
	FILE *f = fopen(full.c_str(), "rb");
	if (f)
	{
		char buf[65536];
		size_t r;
		while ((r = fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + r);
		fclose(f);
		return true;
	}
	void *p = NULL;
	int len = Pk3_Read(full.c_str(), &p);
	if (len < 0 || !p) return false;
	out.assign((char *)p, (char *)p + len);
	free(p);
	return true;
}

bool Skeleton_CopyFromGame(const char *psGameBase, std::string &strReport)
{
	std::string prevDir = Pk3_MountedGamedir();
	std::string base = (psGameBase && psGameBase[0]) ? NormDir(psGameBase) : NormDir(prevDir.c_str());
	if (base.empty()) { strReport = "No game folder is known yet."; return false; }

	// read through the game's pk3s: mount that base for a moment if something else is mounted, then put it back
	bool bSwitch = NormDir(prevDir.c_str()) != base;
	std::vector<std::string> prevExtras = Pk3_ExtraList();
	if (bSwitch) { Pk3_Unmount(); Pk3_Mount(base.c_str()); }

	std::string dir = Skeleton_Dir();
	int iCopied = 0;
	bool bGla = false, bFail = false;
	for (size_t i = 0; i < sizeof(s_psFiles) / sizeof(s_psFiles[0]); i++)
	{
		std::vector<char> data;
		if (!ReadGameRaw(base + SKELETON_FOLDER_IN_GAME + s_psFiles[i], data)) continue;
		if (!WriteAll(dir + s_psFiles[i], data.empty() ? "" : &data[0], data.size())) { bFail = true; continue; }
		iCopied++;
		if (i == 0) bGla = true;
	}

	if (bSwitch)
	{
		Pk3_Unmount();
		if (!prevDir.empty())
		{
			Pk3_Mount(prevDir.c_str());
			for (size_t i = 0; i < prevExtras.size(); i++) Pk3_MountSingle(prevDir.c_str(), prevExtras[i].c_str());
		}
	}
	Skeleton_Changed();

	if (!bGla)
	{
		strReport = bFail ? "Could not write into the skeleton folder:\n" + dir
						  : "This game folder has no models/players/_humanoid/_humanoid.gla (in its pk3s or as a loose file):\n" + base;
		return false;
	}
	char b[64];
	sprintf(b, "%d file(s)", iCopied);
	strReport = std::string("Copied ") + b + " from your game into:\n" + dir;
	return true;
}

bool Skeleton_DeleteCopy(std::string &strReport)
{
	std::string dir = Skeleton_Dir();
	int n = 0;
	for (size_t i = 0; i < sizeof(s_psFiles) / sizeof(s_psFiles[0]); i++)
		if (::DeleteFileA((dir + s_psFiles[i]).c_str())) n++;
	Skeleton_Changed();
	char b[64];
	sprintf(b, "%d file(s)", n);
	strReport = std::string("Deleted ") + b + " from:\n" + dir;
	return true;
}
