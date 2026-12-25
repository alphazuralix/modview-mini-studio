// Filename:-	session.cpp
//
// See session.h. Each running ModView auto-saves into its own sub folder of ModView_session ("<pid>-<start time>"),
// so two copies open side by side never overwrite or delete each other's work. A folder whose ModView is no longer
// running was left by a crash (or a Windows shutdown) and is offered back on the next start.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "model.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "skin_editor.h"
#include "shader_editor.h"
#include "animedit.h"
#include "edit_common.h"
#include "generic_stuff.h"
#include "session.h"
#include <shlobj.h>
#include <time.h>
#include <string>
#include <vector>

#define TIMER_SESSION_SAVE		0x5E56
#define TIMER_SESSION_OFFER		0x5E57
#define SESSION_SAVE_MS			(2 * 60 * 1000)

bool WingClip_IsDirty(void);		// wingclip_ui.cpp
bool WingClip_SaveNow(void);
bool WingClip_GetWork(std::string &text, std::string &model);
bool WingClip_RestoreWork(const std::string &text);

static HWND			s_hMain = NULL;
static std::string	s_strRoot;			// ...\ModView_session\ (with the slash)
static std::string	s_strOwn;			// this copy's folder name, "<pid>-<start time>"
static std::string	s_strLastWritten;	// what the last auto-save held, so an unchanged state isn't written again

// ============================================================================================ files

static bool CanWriteIn(const std::string &dir)
{
	::CreateDirectoryA(dir.c_str(), NULL);
	std::string t = dir + "write_test.tmp";
	FILE *f = fopen(t.c_str(), "wb");
	if (!f) return false;
	fclose(f);
	::DeleteFileA(t.c_str());
	return true;
}

static const std::string &Root(void)
{
	if (!s_strRoot.empty()) return s_strRoot;

	char exe[MAX_PATH] = { 0 };
	::GetModuleFileNameA(NULL, exe, MAX_PATH);
	std::string dir = exe;
	size_t n = dir.find_last_of("\\/");
	dir = (n == std::string::npos) ? std::string() : dir.substr(0, n + 1);
	if (CanWriteIn(dir + "ModView_session\\")) { s_strRoot = dir + "ModView_session\\"; return s_strRoot; }

	char doc[MAX_PATH] = { 0 };
	if (SUCCEEDED(::SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, 0, doc)))
		s_strRoot = std::string(doc) + "\\ModView_session\\";
	else
		s_strRoot = "ModView_session\\";
	::CreateDirectoryA(s_strRoot.c_str(), NULL);
	return s_strRoot;
}

static bool WriteText(const std::string &path, const std::string &text)
{
	std::string tmp = path + ".tmp";
	FILE *f = fopen(tmp.c_str(), "wb");
	if (!f) return false;
	bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
	ok = (fclose(f) == 0) && ok;
	if (ok) ok = ::MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
	if (!ok) ::DeleteFileA(tmp.c_str());
	return ok;
}

static bool ReadText(const std::string &path, std::string &out)
{
	out.clear();
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	char buf[8192];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
	fclose(f);
	return true;
}

static void DeleteFolder(const std::string &dir)	// dir ends with a slash; only the files the auto-save writes
{
	static const char *names[] = { "info.ini", "layers.mvrecolor", "skin.txt", "shader.txt", "anim.msanim", "wings.txt",
								   "info.ini.tmp", "layers.mvrecolor.tmp", "skin.txt.tmp", "shader.txt.tmp", "anim.msanim.tmp", "wings.txt.tmp" };
	for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) ::DeleteFileA((dir + names[i]).c_str());
	::RemoveDirectoryA(dir.c_str());
}

static std::string OwnDir(void) { return Root() + s_strOwn + "\\"; }

static void ClearOwn(void)
{
	if (s_strOwn.empty()) return;
	DeleteFolder(OwnDir());
	s_strLastWritten.clear();
}

// ============================================================================================ what is open

static std::string ModelPath(void)
{
	if (!Model_GetPrimaryHandle()) return "";
	CFrameWnd *pFrame = (CFrameWnd *)AfxGetMainWnd();
	CDocument *pDoc = pFrame ? pFrame->GetActiveDocument() : NULL;
	if (pDoc && !pDoc->GetPathName().IsEmpty()) return (LPCSTR)pDoc->GetPathName();
	return va("%s%s", gamedir, Model_GetFilename(Model_GetPrimaryHandle()));
}

static bool SamePath(const std::string &a, const std::string &b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); i++)
	{
		char x = (char)tolower((unsigned char)a[i]), y = (char)tolower((unsigned char)b[i]);
		if (x == '/') x = '\\';
		if (y == '/') y = '\\';
		if (x != y) return false;
	}
	return true;
}

// ============================================================================================ auto-save

void Session_WriteNow(void)
{
	if (s_strOwn.empty()) return;

	bool bLayers = Recolor_IsDirty();
	std::string skinFile, skinText;
	bool bSkin = SkinEditor_GetWork(skinFile, skinText);
	bool bShader = ShaderEditor_IsDirty();
	std::string anim, animModel;
	bool bAnim = AnimEdit_GetWork(anim, animModel);
	std::string wings, wingModel;
	bool bWings = WingClip_GetWork(wings, wingModel);
	if (!bLayers && !bSkin && !bShader && !bAnim && !bWings) { ClearOwn(); return; }

	std::string layers = bLayers ? Recolor_LayersText() : std::string();
	std::string shader = bShader ? ShaderEditor_Text() : std::string();
	std::string model = bAnim && !bLayers && !bSkin ? animModel : ModelPath();		// the keys belong to the model the editor was opened for
	if (bWings && !bLayers && !bSkin && !bAnim) model = wingModel;

	std::string all = model + "\x01" + layers + "\x01" + skinFile + "\x01" + skinText + "\x01" + shader + "\x01" + anim + "\x01" + wings;
	if (all == s_strLastWritten) return;

	std::string dir = OwnDir();
	::CreateDirectoryA(Root().c_str(), NULL);
	::CreateDirectoryA(dir.c_str(), NULL);

	bool ok = true;
	if (bLayers) ok = WriteText(dir + "layers.mvrecolor", layers) && ok; else ::DeleteFileA((dir + "layers.mvrecolor").c_str());
	if (bSkin)   ok = WriteText(dir + "skin.txt", skinText) && ok;       else ::DeleteFileA((dir + "skin.txt").c_str());
	if (bShader) ok = WriteText(dir + "shader.txt", shader) && ok;       else ::DeleteFileA((dir + "shader.txt").c_str());
	if (bAnim)   ok = WriteText(dir + "anim.msanim", anim) && ok;        else ::DeleteFileA((dir + "anim.msanim").c_str());
	if (bWings)  ok = WriteText(dir + "wings.txt", wings) && ok;         else ::DeleteFileA((dir + "wings.txt").c_str());

	char when[64];
	time_t now = time(NULL);
	strftime(when, sizeof(when), "%Y-%m-%d %H:%M", localtime(&now));
	std::string info = "[Session]\r\n";
	info += "model=" + model + "\r\n";
	info += "when=" + std::string(when) + "\r\n";
	info += "stamp=" + std::to_string((long long)now) + "\r\n";
	info += "layers=" + std::to_string((long long)(bLayers ? RecolorLayers_Count() : 0)) + "\r\n";
	info += "skinfile=" + (bSkin ? skinFile : std::string()) + "\r\n";
	info += std::string("shader=") + (bShader ? "1" : "0") + "\r\n";
	info += std::string("anim=") + (bAnim ? "1" : "0") + "\r\n";
	info += std::string("wings=") + (bWings ? "1" : "0") + "\r\n";
	ok = WriteText(dir + "info.ini", info) && ok;		// written last: a folder without it is never offered

	if (ok) s_strLastWritten = all;
}

// ============================================================================================ close

bool Session_ConfirmClose(CWnd *pMainWnd)
{
	bool bLayers = Recolor_IsDirty();
	bool bSkin = SkinEditor_IsDirty();
	bool bShader = ShaderEditor_IsDirty();
	bool bAnim = AnimEdit_IsDirty(), bWings = WingClip_IsDirty();
	if (!bLayers && !bSkin && !bShader && !bAnim && !bWings) { ClearOwn(); return true; }

	std::string list;
	if (bLayers) list += "  - recolor layers (" + std::to_string((long long)RecolorLayers_Count()) + "), saved as a layers file\n";
	if (bSkin)
	{
		std::string f, t;
		SkinEditor_GetWork(f, t);
		list += "  - skin editor changes to " + f + "\n";
	}
	if (bShader) list += "  - shader editor text\n";
	if (bAnim) list += "  - animation editor keys, saved as a .msanim file\n";
	if (bWings) list += "  - the wings in the Wing Clipper, saved as a new character\n";

	std::string q = "Some of your work is not saved yet:\n\n" + list +
					"\nYES = save it now (you pick where, one item at a time)\n"
					"NO = close without saving (the changes are thrown away)\n"
					"CANCEL = keep working";
	int a = ::MessageBox(pMainWnd ? pMainWnd->GetSafeHwnd() : NULL, q.c_str(), "ModView - unsaved work", MB_YESNOCANCEL | MB_ICONWARNING);
	if (a == IDCANCEL) return false;
	if (a == IDYES)
	{
		const char *psStopped = NULL;
		if (bShader && !ShaderEditor_SaveNow()) psStopped = "the shader text";
		else if (bSkin && !SkinEditor_SaveNow()) psStopped = "the skin changes";
		else if (bLayers && !RecolorUI_SaveLayersNow()) psStopped = "the recolor layers";
		else if (bAnim && !AnimEdit_SaveNow()) psStopped = "the animation keys";
		else if (bWings && !WingClip_SaveNow()) psStopped = "the wings";
		if (psStopped)
		{
			::MessageBox(pMainWnd ? pMainWnd->GetSafeHwnd() : NULL,
						 va("ModView stays open because %s were not saved.", psStopped), "ModView", MB_OK | MB_ICONINFORMATION);
			Session_WriteNow();
			return false;
		}
	}
	ClearOwn();
	return true;
}

// ============================================================================================ resume

static bool IsLiveModView(DWORD pid)
{
	if (pid == ::GetCurrentProcessId()) return false;	// our own folder has another start time: an old copy's
	HANDLE h = ::OpenProcess(0x1000 /*PROCESS_QUERY_LIMITED_INFORMATION*/, FALSE, pid);
	if (!h) return false;
	char name[MAX_PATH] = { 0 };
	DWORD len = MAX_PATH;
	typedef BOOL (WINAPI *QFPIN)(HANDLE, DWORD, LPSTR, PDWORD);
	static QFPIN pQuery = (QFPIN)::GetProcAddress(::GetModuleHandleA("kernel32.dll"), "QueryFullProcessImageNameA");
	bool bModView = false;
	DWORD code = 0;
	if (::GetExitCodeProcess(h, &code) && code == STILL_ACTIVE)
	{
		if (pQuery && pQuery(h, 0, name, &len))
		{
			// the same program file as this copy (a renamed or older copy keeps its own auto-save)
			char own[MAX_PATH] = { 0 };
			::GetModuleFileNameA(NULL, own, MAX_PATH);
			const char *p = strrchr(name, '\\'), *o = strrchr(own, '\\');
			bModView = _stricmp(p ? p + 1 : name, o ? o + 1 : own) == 0;
		}
		else bModView = true;		// can't tell: assume it's a running copy and leave its work alone
	}
	::CloseHandle(h);
	return bModView;
}

struct KeptWork_t
{
	std::string dir, model, when, skinFile;
	long long	stamp;
	int			layers;
	bool		shader, anim, wings;
};

static bool FindKeptWork(KeptWork_t &out)
{
	bool bFound = false;
	WIN32_FIND_DATAA fd;
	HANDLE h = ::FindFirstFileA((Root() + "*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return false;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
		if (s_strOwn == fd.cFileName) continue;
		DWORD pid = (DWORD)strtoul(fd.cFileName, NULL, 10);
		if (pid && IsLiveModView(pid)) continue;

		std::string dir = Root() + fd.cFileName + "\\";
		std::string ini = dir + "info.ini";
		if (::GetFileAttributesA(ini.c_str()) == INVALID_FILE_ATTRIBUTES) { DeleteFolder(dir); continue; }	// half-written: nothing usable

		char b[1024];
		KeptWork_t k;
		k.dir = dir;
		::GetPrivateProfileStringA("Session", "model", "", b, sizeof(b), ini.c_str());		k.model = b;
		::GetPrivateProfileStringA("Session", "when", "", b, sizeof(b), ini.c_str());		k.when = b;
		::GetPrivateProfileStringA("Session", "skinfile", "", b, sizeof(b), ini.c_str());	k.skinFile = b;
		::GetPrivateProfileStringA("Session", "stamp", "0", b, sizeof(b), ini.c_str());		k.stamp = _atoi64(b);
		k.layers = ::GetPrivateProfileIntA("Session", "layers", 0, ini.c_str());
		k.shader = ::GetPrivateProfileIntA("Session", "shader", 0, ini.c_str()) != 0;
		k.anim = ::GetPrivateProfileIntA("Session", "anim", 0, ini.c_str()) != 0;
		k.wings = ::GetPrivateProfileIntA("Session", "wings", 0, ini.c_str()) != 0;
		if (!bFound || k.stamp > out.stamp) { out = k; bFound = true; }
	}
	while (::FindNextFileA(h, &fd));
	::FindClose(h);
	return bFound;
}

static void OfferKeptWork(void)
{
	KeptWork_t k;
	if (!FindKeptWork(k)) return;

	std::string list;
	if (k.layers > 0) list += "  - recolor layers (" + std::to_string((long long)k.layers) + ")\n";
	if (!k.skinFile.empty()) list += "  - skin editor changes to " + k.skinFile + "\n";
	if (k.shader) list += "  - shader editor text\n";
	if (k.anim) list += "  - animation editor keys\n";
	if (k.wings) list += "  - the wings in the Wing Clipper\n";
	if (list.empty()) { DeleteFolder(k.dir); return; }

	std::string q = "ModView did not close normally last time (" + k.when + "). It may have crashed, been ended, or Windows shut down.\n\n"
					"The auto-save kept this unsaved work" + (k.model.empty() ? std::string(":") : " for\n" + k.model + ":") + "\n\n" + list +
					"\nYES = open that model and bring the work back\n"
					"NO = throw this work away\n"
					"CANCEL = decide later (you'll be asked again next start)";
	int a = ::MessageBox(s_hMain, q.c_str(), "ModView - unsaved work from last time", MB_YESNOCANCEL | MB_ICONQUESTION);
	if (a == IDCANCEL) return;
	if (a == IDNO) { DeleteFolder(k.dir); return; }

	// the model first: the skin lines and the surface lists belong to it
	if (!k.model.empty() && !(Model_GetPrimaryHandle() && SamePath(ModelPath(), k.model)))
	{
		AfxGetApp()->OpenDocumentFile(k.model.c_str());
		if (!Model_GetPrimaryHandle() || !SamePath(ModelPath(), k.model))
		{
			::MessageBox(s_hMain, ("Could not open the model:\n" + k.model + "\n\nThe kept work stays and is offered again next start. "
								   "(If it came from a pk3 you added by hand, add that pk3 again first.)").c_str(),
						 "ModView", MB_OK | MB_ICONWARNING);
			return;
		}
	}

	std::string failed;
	if (k.layers > 0 && !RecolorUI_RestoreLayers((k.dir + "layers.mvrecolor").c_str())) failed += "  - the recolor layers\n";
	if (!k.skinFile.empty())
	{
		std::string t;
		if (!ReadText(k.dir + "skin.txt", t) || !SkinEditor_RestoreWork(k.skinFile, t)) failed += "  - the skin changes\n";
	}
	if (k.shader)
	{
		std::string t;
		if (!ReadText(k.dir + "shader.txt", t) || !ShaderEditor_RestoreText(t)) failed += "  - the shader text\n";
	}
	if (k.anim)
	{
		std::string t;
		if (!ReadText(k.dir + "anim.msanim", t) || !AnimEdit_RestoreWork(t)) failed += "  - the animation keys\n";
	}
	if (k.wings)		// last: from here on the model on screen is the one with wings
	{
		std::string t;
		if (!ReadText(k.dir + "wings.txt", t) || !WingClip_RestoreWork(t)) failed += "  - the wings\n";
	}
	if (!failed.empty())
	{
		::MessageBox(s_hMain, ("Some of the kept work could not be brought back:\n\n" + failed +
							   "\nIt stays in the auto-save and is offered again next start.").c_str(), "ModView", MB_OK | MB_ICONWARNING);
		return;
	}
	DeleteFolder(k.dir);	// it lives in this copy now, which auto-saves it under its own folder
	Session_WriteNow();
}

static void CALLBACK SessionTimerProc(HWND hWnd, UINT, UINT_PTR id, DWORD)
{
	static bool s_bBusy = false;
	if (s_bBusy) return;		// a message box of ours is up and its loop fired the timer again
	if (id == TIMER_SESSION_SAVE) { s_bBusy = true; Session_WriteNow(); s_bBusy = false; return; }
	if (id == TIMER_SESSION_OFFER)
	{
		// wait until no dialog (pk3 browser, release notes, ...) holds the main window
		if (!::IsWindowEnabled(hWnd) || !::IsWindowVisible(hWnd)) return;
		::KillTimer(hWnd, TIMER_SESSION_OFFER);
		s_bBusy = true;
		OfferKeptWork();
		s_bBusy = false;
	}
}

void Session_Start(CWnd *pMainWnd)
{
	if (!pMainWnd || !pMainWnd->GetSafeHwnd()) return;
	s_hMain = pMainWnd->GetSafeHwnd();
	s_strOwn = std::to_string((long long)::GetCurrentProcessId()) + "-" + std::to_string((long long)time(NULL));
	Root();
	::SetTimer(s_hMain, TIMER_SESSION_SAVE, SESSION_SAVE_MS, SessionTimerProc);
	::SetTimer(s_hMain, TIMER_SESSION_OFFER, 1000, SessionTimerProc);
}
