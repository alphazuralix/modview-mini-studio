// Filename:-	regassoc.cpp
//
// See regassoc.h. Plain Win32, no MFC.
//

#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <stdio.h>
#include <wchar.h>
#include "regassoc.h"

static const wchar_t *HKCU_PREFIX = L"HKEY_CURRENT_USER\\";

const wchar_t *RegAssoc_DefaultKey(void)
{
	return L"Software\\Classes\\SystemFileAssociations\\.pk3\\shell\\OpenInModView";
}

static std::wstring LastErr(const wchar_t *psWhat, LONG r)
{
	wchar_t buf[64];
	swprintf(buf, 64, L" (error %ld)", (long)r);
	return std::wstring(psWhat) + buf;
}

bool RegAssoc_IsRegistered(const wchar_t *psKey, std::wstring &strCommandOut)
{
	strCommandOut.clear();
	HKEY hk = NULL;
	std::wstring sub = std::wstring(psKey) + L"\\command";
	if (RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_READ, &hk) != ERROR_SUCCESS)
	{
		// the key may exist without the command subkey
		if (RegOpenKeyExW(HKEY_CURRENT_USER, psKey, 0, KEY_READ, &hk) != ERROR_SUCCESS) return false;
		RegCloseKey(hk);
		return true;
	}
	wchar_t buf[2048];
	DWORD cb = sizeof(buf) - sizeof(wchar_t), type = 0;
	if (RegQueryValueExW(hk, NULL, NULL, &type, (BYTE *)buf, &cb) == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ))
	{
		buf[cb / sizeof(wchar_t)] = 0;
		strCommandOut = buf;
	}
	RegCloseKey(hk);
	return true;
}

// ---------------------------------------------------------------- .reg writing

static std::wstring RegEscape(const std::wstring &s)
{
	std::wstring r;
	for (size_t i = 0; i < s.size(); i++)
	{
		if (s[i] == L'\\' || s[i] == L'"') r += L'\\';
		r += s[i];
	}
	return r;
}

// dumps one key (and its subkeys) as .reg text. Only string values are supported: anything else aborts, so a backup
// is never silently incomplete.
static bool DumpKey(HKEY hRoot, const std::wstring &path, std::wstring &out, std::wstring &err)
{
	HKEY hk = NULL;
	LONG r = RegOpenKeyExW(hRoot, path.c_str(), 0, KEY_READ, &hk);
	if (r != ERROR_SUCCESS) { err = LastErr(L"Could not open the key for reading", r); return false; }

	out += L"[" + std::wstring(HKCU_PREFIX) + path + L"]\r\n";

	for (DWORD i = 0; ; i++)
	{
		wchar_t name[16384];
		DWORD cchName = 16384, type = 0, cb = 0;
		r = RegEnumValueW(hk, i, name, &cchName, NULL, &type, NULL, &cb);
		if (r == ERROR_NO_MORE_ITEMS) break;
		if (r != ERROR_SUCCESS) { err = LastErr(L"Could not read a value", r); RegCloseKey(hk); return false; }
		if (type != REG_SZ)
		{
			err = L"The key holds a value that is not plain text; a complete backup is not possible.";
			RegCloseKey(hk);
			return false;
		}
		std::vector<wchar_t> data(cb / sizeof(wchar_t) + 2, 0);
		DWORD cb2 = cb;
		if (RegQueryValueExW(hk, name, NULL, &type, (BYTE *)&data[0], &cb2) != ERROR_SUCCESS) { err = L"Could not read a value."; RegCloseKey(hk); return false; }
		std::wstring val(&data[0]);
		out += (name[0] ? L"\"" + RegEscape(name) + L"\"" : std::wstring(L"@")) + L"=\"" + RegEscape(val) + L"\"\r\n";
	}
	out += L"\r\n";

	std::vector<std::wstring> subs;
	for (DWORD i = 0; ; i++)
	{
		wchar_t name[512];
		DWORD cch = 512;
		r = RegEnumKeyExW(hk, i, name, &cch, NULL, NULL, NULL, NULL);
		if (r == ERROR_NO_MORE_ITEMS) break;
		if (r != ERROR_SUCCESS) { err = LastErr(L"Could not list sub keys", r); RegCloseKey(hk); return false; }
		subs.push_back(name);
	}
	RegCloseKey(hk);

	for (size_t i = 0; i < subs.size(); i++)
		if (!DumpKey(hRoot, path + L"\\" + subs[i], out, err)) return false;
	return true;
}

static bool WriteUtf16(const wchar_t *psFile, const std::wstring &text, std::wstring &err)
{
	FILE *f = _wfopen(psFile, L"wb");
	if (!f) { err = L"Could not create the backup file."; return false; }
	const unsigned char bom[2] = { 0xFF, 0xFE };
	bool ok = fwrite(bom, 1, 2, f) == 2 && fwrite(text.data(), sizeof(wchar_t), text.size(), f) == text.size();
	ok = (fclose(f) == 0) && ok;
	if (!ok) err = L"Writing the backup file failed.";
	return ok;
}

bool RegAssoc_WriteBackup(const wchar_t *psKey, const wchar_t *psFile, std::wstring &strError)
{
	std::wstring out = L"Windows Registry Editor Version 5.00\r\n\r\n";
	out += L"; Backup made by ModView before it changed the .pk3 right-click entry.\r\n";
	out += L"; Importing this file puts the key back exactly as it was (the first line clears it).\r\n\r\n";
	out += L"[-" + std::wstring(HKCU_PREFIX) + psKey + L"]\r\n\r\n";

	HKEY hk = NULL;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, psKey, 0, KEY_READ, &hk) == ERROR_SUCCESS)
	{
		RegCloseKey(hk);
		if (!DumpKey(HKEY_CURRENT_USER, psKey, out, strError)) return false;
	}
	return WriteUtf16(psFile, out, strError);
}

bool RegAssoc_Register(const wchar_t *psKey, const wchar_t *psExePath, std::wstring &strError)
{
	HKEY hk = NULL, hc = NULL;
	LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, psKey, 0, NULL, 0, KEY_WRITE, NULL, &hk, NULL);
	if (r != ERROR_SUCCESS) { strError = LastErr(L"Could not create the registry key", r); return false; }

	const wchar_t *label = L"Open in ModView Mini-Studio";
	RegSetValueExW(hk, NULL, 0, REG_SZ, (const BYTE *)label, (DWORD)((wcslen(label) + 1) * sizeof(wchar_t)));
	std::wstring icon = L"\"" + std::wstring(psExePath) + L"\",0";
	RegSetValueExW(hk, L"Icon", 0, REG_SZ, (const BYTE *)icon.c_str(), (DWORD)((icon.size() + 1) * sizeof(wchar_t)));

	r = RegCreateKeyExW(hk, L"command", 0, NULL, 0, KEY_WRITE, NULL, &hc, NULL);
	if (r != ERROR_SUCCESS) { RegCloseKey(hk); strError = LastErr(L"Could not create the command key", r); return false; }
	std::wstring cmd = L"\"" + std::wstring(psExePath) + L"\" \"%1\"";
	r = RegSetValueExW(hc, NULL, 0, REG_SZ, (const BYTE *)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
	RegCloseKey(hc);
	RegCloseKey(hk);
	if (r != ERROR_SUCCESS) { strError = LastErr(L"Could not write the command", r); return false; }

	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
	return true;
}

bool RegAssoc_Unregister(const wchar_t *psKey, std::wstring &strError)
{
	LONG r = RegDeleteTreeW(HKEY_CURRENT_USER, psKey);
	if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) { strError = LastErr(L"Could not remove the entry", r); return false; }
	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
	return true;
}

// ---------------------------------------------------------------- restoring

static bool ReadWholeFile(const wchar_t *psFile, std::wstring &out)
{
	FILE *f = _wfopen(psFile, L"rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	long lLen = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (lLen < 0 || lLen > (1 << 20)) { fclose(f); return false; }		// a backup of one small key is tiny: don't read a huge file
	std::vector<unsigned char> buf;
	unsigned char tmp[4096];
	size_t n;
	while ((n = fread(tmp, 1, sizeof(tmp), f)) > 0) buf.insert(buf.end(), tmp, tmp + n);
	fclose(f);
	if (buf.size() > 1 << 20) return false;			// a backup of one small key is tiny

	out.clear();
	if (buf.size() >= 2 && buf[0] == 0xFF && buf[1] == 0xFE)
	{
		for (size_t i = 2; i + 1 < buf.size(); i += 2) out += (wchar_t)(buf[i] | (buf[i + 1] << 8));
	}
	else
	{
		out.assign(buf.begin(), buf.end());			// plain ANSI/ASCII
	}
	return true;
}

static bool IEqualPrefix(const std::wstring &s, const std::wstring &prefix)
{
	return s.size() >= prefix.size() && _wcsnicmp(s.c_str(), prefix.c_str(), prefix.size()) == 0;
}

// parses a "..." string starting at s[i] == '"', handling \\ and \"; returns false on bad syntax
static bool ParseQuoted(const std::wstring &s, size_t &i, std::wstring &out)
{
	if (i >= s.size() || s[i] != L'"') return false;
	i++;
	out.clear();
	while (i < s.size())
	{
		wchar_t c = s[i];
		if (c == L'\\' && i + 1 < s.size()) { out += s[i + 1]; i += 2; continue; }
		if (c == L'"') { i++; return true; }
		out += c; i++;
	}
	return false;
}

bool RegAssoc_RestoreFromBackup(const wchar_t *psKey, const wchar_t *psFile, std::wstring &strError)
{
	std::wstring text;
	if (!ReadWholeFile(psFile, text)) { strError = L"Could not read that file."; return false; }

	// split into lines
	std::vector<std::wstring> lines;
	{
		std::wstring cur;
		for (size_t i = 0; i < text.size(); i++)
		{
			if (text[i] == L'\r') continue;
			if (text[i] == L'\n') { lines.push_back(cur); cur.clear(); } else cur += text[i];
		}
		if (!cur.empty()) lines.push_back(cur);
	}
	if (lines.empty() || lines[0].compare(0, 36, L"Windows Registry Editor Version 5.00") != 0)
	{
		strError = L"That is not a registry backup made by ModView.";
		return false;
	}

	// pass 1: check it only ever touches our key, and that every line is something we understand
	const std::wstring ours = std::wstring(HKCU_PREFIX) + psKey;
	for (size_t li = 1; li < lines.size(); li++)
	{
		const std::wstring &ln = lines[li];
		if (ln.empty() || ln[0] == L';') continue;
		if (ln[0] == L'[')
		{
			size_t close = ln.rfind(L']');
			if (close == std::wstring::npos) { strError = L"The file is damaged."; return false; }
			std::wstring k = ln.substr(1, close - 1);
			if (!k.empty() && k[0] == L'-') k = k.substr(1);
			// must be our key or something below it
			if (!IEqualPrefix(k, ours) || (k.size() > ours.size() && k[ours.size()] != L'\\'))
			{
				strError = L"The file refers to a registry key that is not ModView's entry, so it was not applied.";
				return false;
			}
			continue;
		}
		if (ln[0] == L'@' || ln[0] == L'"')
		{
			std::wstring name, val;
			size_t i = 0;
			bool ok = true;
			if (ln[0] == L'@') i = 1;
			else ok = ParseQuoted(ln, i, name);
			ok = ok && i < ln.size() && ln[i] == L'=';
			if (ok) { i++; ok = ParseQuoted(ln, i, val); }
			if (!ok)
			{
				strError = L"The file has a value ModView does not understand, so it was not applied.";
				return false;
			}
			continue;
		}
		strError = L"The file has lines ModView does not understand, so it was not applied.";
		return false;
	}

	// pass 2: apply
	HKEY hCur = NULL;
	std::wstring curPath;
	bool bDeletedAny = false;
	for (size_t li = 1; li < lines.size(); li++)
	{
		const std::wstring &ln = lines[li];
		if (ln.empty() || ln[0] == L';') continue;

		if (ln[0] == L'[')
		{
			if (hCur) { RegCloseKey(hCur); hCur = NULL; }
			size_t close = ln.rfind(L']');
			std::wstring k = ln.substr(1, close - 1);
			bool bDelete = !k.empty() && k[0] == L'-';
			if (bDelete) k = k.substr(1);
			std::wstring sub = k.substr(wcslen(HKCU_PREFIX));
			if (bDelete)
			{
				LONG r = RegDeleteTreeW(HKEY_CURRENT_USER, sub.c_str());
				if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) { strError = LastErr(L"Could not clear the key", r); return false; }
				bDeletedAny = true;
			}
			else
			{
				LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, NULL, 0, KEY_WRITE, NULL, &hCur, NULL);
				if (r != ERROR_SUCCESS) { strError = LastErr(L"Could not create the key", r); return false; }
			}
			continue;
		}

		// a value line: @="..." or "name"="..."
		if (!hCur) continue;
		std::wstring name, val;
		size_t i = 0;
		if (ln[0] == L'@') i = 1;
		else if (!ParseQuoted(ln, i, name)) { strError = L"The file is damaged."; RegCloseKey(hCur); return false; }
		if (i >= ln.size() || ln[i] != L'=') { strError = L"The file is damaged."; RegCloseKey(hCur); return false; }
		i++;
		if (!ParseQuoted(ln, i, val)) { strError = L"The file has a value ModView does not understand."; if (hCur) RegCloseKey(hCur); return false; }
		LONG r = RegSetValueExW(hCur, ln[0] == L'@' ? NULL : name.c_str(), 0, REG_SZ, (const BYTE *)val.c_str(), (DWORD)((val.size() + 1) * sizeof(wchar_t)));
		if (r != ERROR_SUCCESS) { strError = LastErr(L"Could not write a value", r); RegCloseKey(hCur); return false; }
	}
	if (hCur) RegCloseKey(hCur);
	(void)bDeletedAny;

	SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
	return true;
}
