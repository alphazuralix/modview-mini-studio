// Filename:-	changelog.cpp
//
// "What's new" panel, shown once after an update.

#include "stdafx.h"
#include "includes.h"
#include "resource.h"
//
#include "changelog.h"
#include "modview_version.h"


// Shares the updater's profile section - both are "things we remember about
// which build the user is on".
#define CHANGELOG_PROFILE_SECTION	"Updater"
#define CHANGELOG_PROFILE_LASTRUN	"LastRunVersion"


// =============================================================================
// Reading the embedded CHANGELOG.md
// =============================================================================

// Returns an empty string if anything at all goes wrong. A missing or malformed
// changelog must never stop ModView from starting.
static CString Changelog_LoadEmbedded(void)
{
	HINSTANCE hInst = AfxGetInstanceHandle();
	HRSRC hRes = FindResource(hInst, MAKEINTRESOURCE(IDR_CHANGELOG), RT_RCDATA);
	if (!hRes) return "";
	HGLOBAL hData = LoadResource(hInst, hRes);
	if (!hData) return "";
	const char *pBytes = (const char *)LockResource(hData);
	DWORD dwSize = SizeofResource(hInst, hRes);
	if (!pBytes || !dwSize) return "";

	// Skip a UTF-8 BOM if an editor left one behind.
	if (dwSize >= 3 && (unsigned char)pBytes[0] == 0xEF
					&& (unsigned char)pBytes[1] == 0xBB
					&& (unsigned char)pBytes[2] == 0xBF) {
		pBytes += 3;
		dwSize -= 3;
	}

	// CHANGELOG.md is kept to plain ASCII on purpose, but this is an ANSI MFC
	// build and the file is UTF-8, so one pasted curly quote or en dash would
	// otherwise show up as mojibake. Transcode instead of trusting the author.
	int wideLen = MultiByteToWideChar(CP_UTF8, 0, pBytes, (int)dwSize, NULL, 0);
	if (wideLen <= 0) {
		return CString(pBytes, (int)dwSize);	// not valid UTF-8, take the bytes as-is
	}

	CString sOut;
	wchar_t *pWide = new wchar_t[wideLen + 1];
	if (MultiByteToWideChar(CP_UTF8, 0, pBytes, (int)dwSize, pWide, wideLen) > 0) {
		pWide[wideLen] = 0;

		int ansiLen = WideCharToMultiByte(CP_ACP, 0, pWide, wideLen, NULL, 0, NULL, NULL);
		if (ansiLen > 0) {
			char *pAnsi = new char[ansiLen + 1];
			if (WideCharToMultiByte(CP_ACP, 0, pWide, wideLen, pAnsi, ansiLen, NULL, NULL) > 0) {
				pAnsi[ansiLen] = 0;
				sOut = pAnsi;
			}
			delete[] pAnsi;
		}
	}
	delete[] pWide;

	return sOut;
}


// A version heading looks like "## [3.1] - unreleased". Hands back the version
// from the brackets plus whatever trails the closing bracket.
static bool Changelog_ParseVersionHeading(const CString &sLine, CString &sVersionOut, CString &sTrailerOut)
{
	if (sLine.Left(3) != "## ") return false;

	int iOpen = sLine.Find('[');
	int iClose = sLine.Find(']');
	if (iOpen < 0 || iClose <= iOpen + 1) return false;

	sVersionOut = sLine.Mid(iOpen + 1, iClose - iOpen - 1);
	sVersionOut.TrimLeft();
	sVersionOut.TrimRight();

	sTrailerOut = sLine.Mid(iClose + 1);
	return true;
}


// The changelog is written to read the same as markdown or as plain text, so
// this only has to undo the few bits of syntax that would otherwise show
// literally in an edit control.
static CString Changelog_PlainTextLine(const CString &sIn)
{
	CString s = sIn;

	if (!s.IsEmpty() && s[0] == '#') {
		while (!s.IsEmpty() && s[0] == '#') {
			s = s.Mid(1);
		}
		s.TrimLeft();
	}

	s.Replace("**", "");
	s.Replace("`", "");

	return s;
}


// Collects every section newer than sSinceVersion, cleaned up for display.
//
// When sSinceVersion is empty or isn't in the file we take just the newest
// section. That covers a fresh install, and it covers anyone arriving from a
// build that predates this panel (3.0 never wrote LastRunVersion) - in both
// cases reeling off the whole history would be noise.
static CString Changelog_BuildNotes(const CString &sChangelog, const CString &sSinceVersion)
{
	CString sBody;
	bool	bInSection = false;
	int		iSectionsTaken = 0;
	int		pos = 0;

	while (pos >= 0) {
		int iNewline = sChangelog.Find('\n', pos);
		CString sLine = (iNewline < 0) ? sChangelog.Mid(pos) : sChangelog.Mid(pos, iNewline - pos);
		pos = (iNewline < 0) ? -1 : iNewline + 1;

		if (!sLine.IsEmpty() && sLine[sLine.GetLength() - 1] == '\r') {
			sLine = sLine.Left(sLine.GetLength() - 1);
		}

		CString sVersion, sTrailer;
		if (Changelog_ParseVersionHeading(sLine, sVersion, sTrailer)) {
			if (!sSinceVersion.IsEmpty() && sVersion.CompareNoCase(sSinceVersion) == 0) {
				break;		// reached the build they were on - everything below is old news
			}
			if (sSinceVersion.IsEmpty() && iSectionsTaken >= 1) {
				break;		// unknown starting point, so the newest section only
			}

			iSectionsTaken++;
			bInSection = true;

			// Reword the heading for a reader: "## [3.1] - 2026-09-13" reads
			// better as "ModView 3.1 - 2026-09-13". An "unreleased" marker is
			// dropped rather than shown - by the time a build is in someone's
			// hands it plainly isn't unreleased, and nobody remembers to edit
			// the heading before tagging.
			CString sTrailerLower = sTrailer;
			sTrailerLower.MakeLower();
			if (sTrailerLower.Find("unreleased") >= 0) sTrailer.Empty();

			if (iSectionsTaken > 1) sBody += "\r\n";
			// 3.x sections are ModView 3's; Mini-Studio numbers its own releases from 1.0.0
			sBody += CString(sVersion.Left(2) == "3." ? "ModView " : MODVIEW_PRODUCT_NAME " ") + sVersion + sTrailer + "\r\n";
			continue;
		}

		if (bInSection) {
			// Edit controls need CRLF; the resource bytes may be either.
			sBody += Changelog_PlainTextLine(sLine);
			sBody += "\r\n";
		}
	}

	sBody.TrimRight();
	return sBody;
}


// =============================================================================
// The dialog
// =============================================================================

class CWhatsNewDlg : public CDialog
{
public:
	CWhatsNewDlg(const CString &sText, CWnd *pParent)
		: CDialog(IDD_WHATSNEW, pParent)
		, m_sText(sText)
	{}

	CString	m_sText;

protected:
	virtual BOOL OnInitDialog();
};

BOOL CWhatsNewDlg::OnInitDialog()
{
	CDialog::OnInitDialog();

	SetWindowText(va("What's New in %s %s", MODVIEW_PRODUCT_NAME, MODVIEW_VERSION_STRING));
	SetDlgItemText(IDC_WHATSNEW_TEXT, m_sText);

	// SetDlgItemText leaves the caret at the end, which scrolls the control to
	// the bottom of a long list. Put it back at the top.
	CEdit *pEdit = (CEdit *)GetDlgItem(IDC_WHATSNEW_TEXT);
	if (pEdit) {
		pEdit->SetSel(0, 0);
		pEdit->LineScroll(-pEdit->GetLineCount());
	}

	GetDlgItem(IDOK)->SetFocus();
	return FALSE;	// focus set above
}


static void Changelog_ShowNotes(const CString &sSinceVersion, CWnd *pParent)
{
	CString sChangelog = Changelog_LoadEmbedded();
	if (sChangelog.IsEmpty()) return;

	CString sNotes = Changelog_BuildNotes(sChangelog, sSinceVersion);
	if (sNotes.IsEmpty()) return;

	CWhatsNewDlg dlg(sNotes, pParent);
	dlg.DoModal();
}


// =============================================================================
// Entry points
// =============================================================================

void Changelog_Show(CWnd *pParent)
{
	Changelog_ShowNotes("", pParent);
}


void Changelog_ShowIfUpdated(CWnd *pParent)
{
	CString sLastRun = AfxGetApp()->GetProfileString(CHANGELOG_PROFILE_SECTION,
													 CHANGELOG_PROFILE_LASTRUN, "");

	if (sLastRun.Compare(MODVIEW_VERSION_STRING) == 0) return;

	// Stamp the version before showing anything. If the panel fails to come up,
	// or the user kills the process while it's open, they still don't get asked
	// again on every single launch.
	AfxGetApp()->WriteProfileString(CHANGELOG_PROFILE_SECTION,
									CHANGELOG_PROFILE_LASTRUN, MODVIEW_VERSION_STRING);

	Changelog_ShowNotes(sLastRun, pParent);
}


///////////////// eof //////////////
