// Filename:-	ui_layout.cpp
//
// See ui_layout.h
//

#include "stdafx.h"
#include "ui_layout.h"
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <algorithm>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

// ============================================================================================ settings file

static std::string s_strIni;

std::string Ini_Path(void)
{
	if (!s_strIni.empty()) return s_strIni;

	char exe[MAX_PATH] = { 0 };
	::GetModuleFileNameA(NULL, exe, MAX_PATH);
	std::string dir = exe;
	size_t n = dir.find_last_of("\\/");
	dir = (n == std::string::npos) ? std::string() : dir.substr(0, n + 1);

	std::string p = dir + "ModView_layout.ini";
	FILE *f = fopen(p.c_str(), "ab");		// can we write next to the exe?
	if (f) { fclose(f); s_strIni = p; return s_strIni; }

	char doc[MAX_PATH] = { 0 };
	if (SUCCEEDED(::SHGetFolderPathA(NULL, CSIDL_PERSONAL, NULL, 0, doc)))
		s_strIni = std::string(doc) + "\\ModView_layout.ini";
	else
		s_strIni = "ModView_layout.ini";
	return s_strIni;
}

std::string Ini_GetString(const char *psSection, const char *psKey, const char *psDefault)
{
	char buf[1024] = { 0 };
	::GetPrivateProfileStringA(psSection, psKey, psDefault, buf, sizeof(buf), Ini_Path().c_str());
	return buf;
}

void Ini_SetString(const char *psSection, const char *psKey, const char *psValue)
{
	::WritePrivateProfileStringA(psSection, psKey, psValue, Ini_Path().c_str());
}

int Ini_GetInt(const char *psSection, const char *psKey, int iDefault)
{
	std::string s = Ini_GetString(psSection, psKey, "");
	if (s.empty()) return iDefault;
	return atoi(s.c_str());
}

void Ini_SetInt(const char *psSection, const char *psKey, int iValue)
{
	char b[32];
	sprintf(b, "%d", iValue);
	Ini_SetString(psSection, psKey, b);
}

// ============================================================================================ layout

namespace
{
	bool ClassIs(HWND h, const char *ps)
	{
		char cls[64] = { 0 };
		::GetClassNameA(h, cls, 63);
		return _stricmp(cls, ps) == 0;
	}
	bool IsPushButton(HWND h)
	{
		if (!ClassIs(h, "Button")) return false;
		LONG st = ::GetWindowLong(h, GWL_STYLE) & BS_TYPEMASK;
		return st == BS_PUSHBUTTON || st == BS_DEFPUSHBUTTON;
	}
}

bool CAutoLayout::Finish(CWnd *pWnd, const char *psKey, const Growers_t &growers)
{
	m_key = psKey;
	m_items.clear();

	// 1. every child, where it is now (combo boxes count with the height of their closed field only)
	for (CWnd *c = pWnd->GetWindow(GW_CHILD); c; c = c->GetWindow(GW_HWNDNEXT))
	{
		Item_t it;
		it.h = c->m_hWnd; it.fl = it.fr = it.ft = it.fb = 0; it.dropH = 0;
		CRect r; c->GetWindowRect(&r); pWnd->ScreenToClient(&r);
		if (ClassIs(it.h, "ComboBox"))
		{
			int nominal = (int)::SendMessage(it.h, CB_GETITEMHEIGHT, (WPARAM)-1, 0) + 8;
			if (nominal < 20) nominal = 22;
			// GetWindowRect only gives the closed field of a combo box; the height it was created with (which sets how
			// tall the open list is) comes from CB_GETDROPPEDCONTROLRECT. Without this the open list shrank to nothing.
			CRect rDrop; int dropped = 0;
			if (::SendMessage(it.h, CB_GETDROPPEDCONTROLRECT, 0, (LPARAM)&rDrop)) dropped = rDrop.Height();
			dropped = std::max(dropped, (int)r.Height());
			it.dropH = std::max(dropped - nominal, 200);		// room for about 10 items at least
			r.bottom = r.top + nominal;
		}
		it.r0 = r;
		m_items.push_back(it);
	}
	if (m_items.empty()) return false;

	// 2. give the content a margin on every side
	int minL = INT_MAX, minT = INT_MAX;
	for (size_t i = 0; i < m_items.size(); i++) { minL = std::min(minL, (int)m_items[i].r0.left); minT = std::min(minT, (int)m_items[i].r0.top); }
	int dx = UI_MARGIN - minL, dy = UI_MARGIN - minT;
	int maxR = 0, maxB = 0;
	for (size_t i = 0; i < m_items.size(); i++)
	{
		m_items[i].r0.OffsetRect(dx, dy);
		maxR = std::max(maxR, (int)m_items[i].r0.right);
		maxB = std::max(maxB, (int)m_items[i].r0.bottom);
	}
	m_cx0 = maxR + UI_MARGIN;
	m_cy0 = maxB + UI_MARGIN;

	// 3. horizontal anchors: what touches the right edge follows it (buttons and small labels move, everything else stretches)
	std::vector<char> moveRight(m_items.size(), 0);
	for (size_t i = 0; i < m_items.size(); i++)
	{
		Item_t &it = m_items[i];
		bool flush = it.r0.right >= maxR - 1;
		if (ClassIs(it.h, "msctls_trackbar32")) { it.fl = 0; it.fr = 1; continue; }
		if (!flush) continue;
		if (IsPushButton(it.h) || (ClassIs(it.h, "Static") && it.r0.Width() <= 60)) { it.fl = 1; it.fr = 1; moveRight[i] = 1; }
		else { it.fl = 0; it.fr = 1; }
	}
	// push buttons in a row with one that moves stay together with it (so "Open  Cancel" moves as a pair)
	for (bool changed = true; changed; )
	{
		changed = false;
		for (size_t i = 0; i < m_items.size(); i++)
		{
			if (moveRight[i] || !IsPushButton(m_items[i].h)) continue;
			for (size_t j = 0; j < m_items.size(); j++)
			{
				if (!moveRight[j] || !IsPushButton(m_items[j].h)) continue;
				const CRect &a = m_items[i].r0, &o = m_items[j].r0;
				bool sameRow = std::min(a.bottom, o.bottom) - std::max(a.top, o.top) > 4;
				if (sameRow && o.left - a.right >= 0 && o.left - a.right <= 10)
				{
					m_items[i].fl = 1; m_items[i].fr = 1; moveRight[i] = 1; changed = true; break;
				}
			}
		}
	}
	// a field right next to a button/label that moves has to stretch to keep the gap (e.g. an edit box followed by "Browse...")
	for (size_t i = 0; i < m_items.size(); i++)
	{
		Item_t &it = m_items[i];
		if (it.fr != 0 || !(ClassIs(it.h, "Edit") || ClassIs(it.h, "ComboBox"))) continue;
		for (size_t j = 0; j < m_items.size(); j++)
		{
			if (!moveRight[j]) continue;
			const CRect &o = m_items[j].r0;
			bool sameRow = std::min(it.r0.bottom, o.bottom) - std::max(it.r0.top, o.top) > 4;
			if (sameRow && o.left - it.r0.right >= 0 && o.left - it.r0.right <= 10) { it.fr = 1; break; }
		}
	}

	// 4. vertical anchors: the growers take the extra height in proportion to their weight, what is below them moves down
	float total = 0;
	for (size_t g = 0; g < growers.size(); g++) total += growers[g].second;
	if (total > 0)
	{
		for (size_t i = 0; i < m_items.size(); i++)
		{
			Item_t &it = m_items[i];
			int myId = ::GetDlgCtrlID(it.h);
			float above = 0, mine = 0;
			for (size_t g = 0; g < growers.size(); g++)
			{
				if ((int)growers[g].first == myId) { mine = growers[g].second; continue; }
				for (size_t k = 0; k < m_items.size(); k++)
					if (::GetDlgCtrlID(m_items[k].h) == (int)growers[g].first && m_items[k].r0.bottom <= it.r0.top + 2) { above += growers[g].second; break; }
			}
			it.ft = above / total;
			it.fb = (above + mine) / total;
		}
	}

	// 5. apply the margin, size the window to fit, restore what was saved last time
	for (size_t i = 0; i < m_items.size(); i++)
		::SetWindowPos(m_items[i].h, NULL, m_items[i].r0.left, m_items[i].r0.top, m_items[i].r0.Width(), m_items[i].r0.Height() + m_items[i].dropH, SWP_NOZORDER | SWP_NOACTIVATE);

	CRect outer(0, 0, m_cx0, m_cy0);
	::AdjustWindowRectEx(&outer, pWnd->GetStyle(), FALSE, pWnd->GetExStyle());
	m_minOuter = CSize(outer.Width(), outer.Height());

	CRect cur; pWnd->GetWindowRect(&cur);
	int x = cur.left, y = cur.top, w = m_minOuter.cx, h = m_minOuter.cy;

	int sx = Ini_GetInt(m_key.c_str(), "x", INT_MIN), sy = Ini_GetInt(m_key.c_str(), "y", INT_MIN);
	int sw = Ini_GetInt(m_key.c_str(), "w", 0), sh = Ini_GetInt(m_key.c_str(), "h", 0);
	if (sw > 0 && sh > 0)
	{
		w = std::max(sw, (int)m_minOuter.cx);
		h = std::max(sh, (int)m_minOuter.cy);
	}
	if (sx != INT_MIN && sy != INT_MIN)
	{
		POINT pt = { sx + 40, sy + 10 };
		if (::MonitorFromPoint(pt, MONITOR_DEFAULTTONULL)) { x = sx; y = sy; }	// only if it would still be on a screen
	}
	// never bigger than the screen it is on
	MONITORINFO mi = { sizeof(mi) };
	if (::GetMonitorInfo(::MonitorFromPoint(CPoint(x + 40, y + 10), MONITOR_DEFAULTTONEAREST), &mi))
	{
		w = std::min(w, (int)(mi.rcWork.right - mi.rcWork.left));
		h = std::min(h, (int)(mi.rcWork.bottom - mi.rcWork.top));
		w = std::max(w, (int)m_minOuter.cx);
		if (x + w > mi.rcWork.right) x = std::max((int)mi.rcWork.left, (int)mi.rcWork.right - w);
		if (y + h > mi.rcWork.bottom) y = std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
	}
	pWnd->SetWindowPos(NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
	return sx != INT_MIN && sy != INT_MIN && x == sx && y == sy;
}

void CAutoLayout::OnSize(CWnd *pWnd, int cx, int cy)
{
	if (m_cx0 <= 0 || cx <= 0 || cy <= 0) return;		// not set up yet, or minimised
	float dx = (float)std::max(0, cx - m_cx0), dy = (float)std::max(0, cy - m_cy0);

	HDWP hdwp = ::BeginDeferWindowPos((int)m_items.size());
	for (size_t i = 0; i < m_items.size() && hdwp; i++)
	{
		const Item_t &it = m_items[i];
		int l = it.r0.left   + (int)(dx * it.fl + 0.5f);
		int r = it.r0.right  + (int)(dx * it.fr + 0.5f);
		int t = it.r0.top    + (int)(dy * it.ft + 0.5f);
		int b = it.r0.bottom + (int)(dy * it.fb + 0.5f);
		hdwp = ::DeferWindowPos(hdwp, it.h, NULL, l, t, std::max(1, r - l), std::max(1, b - t) + it.dropH, SWP_NOZORDER | SWP_NOACTIVATE);
	}
	if (hdwp) ::EndDeferWindowPos(hdwp);
	pWnd->RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void CAutoLayout::OnGetMinMaxInfo(MINMAXINFO *p) const
{
	if (m_minOuter.cx > 0) { p->ptMinTrackSize.x = m_minOuter.cx; p->ptMinTrackSize.y = m_minOuter.cy; }
}

void CAutoLayout::SaveRect(CWnd *pWnd) const
{
	if (m_key.empty() || !pWnd->m_hWnd || !pWnd->IsWindowVisible() || pWnd->IsIconic()) return;
	CRect r; pWnd->GetWindowRect(&r);
	Ini_SetInt(m_key.c_str(), "x", r.left);
	Ini_SetInt(m_key.c_str(), "y", r.top);
	Ini_SetInt(m_key.c_str(), "w", r.Width());
	Ini_SetInt(m_key.c_str(), "h", r.Height());
}
