// Splash.cpp : the start-up screen, shown while the program loads. Drawn here, so there is no picture to keep in step
//

#include "stdafx.h"
#include "resource.h"
#include "modview_version.h"
#include "Splash.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char BASED_CODE THIS_FILE[] = __FILE__;
#endif

BOOL CSplashWnd::c_bShowSplashWnd;
CSplashWnd* CSplashWnd::c_pSplashWnd;

enum { SPLASH_W = 560, SPLASH_H = 300 };
#define SPLASH_DEFAULT_TEXT "Loading..."

CSplashWnd::CSplashWnd() : m_link(0, 0, 0, 0)
{
}

CSplashWnd::~CSplashWnd()
{
	if (c_pSplashWnd == this) c_pSplashWnd = NULL;
}

BEGIN_MESSAGE_MAP(CSplashWnd, CWnd)
	ON_WM_CREATE()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_WM_TIMER()
	ON_WM_LBUTTONUP()
	ON_WM_SETCURSOR()
END_MESSAGE_MAP()

bool gbSplashScreenRunning = false;
bool gbSplashNotNeededByApp = false;
bool gbSplashScreenNotNeededByTimer = false;
CString strSplashText = SPLASH_DEFAULT_TEXT;

void CSplashWnd::StatusMessage(LPCSTR psMessage)	// can be NULL for "not bothered"
{
	strSplashText = psMessage ? psMessage : SPLASH_DEFAULT_TEXT;
	strSplashText.Trim();
	if (strSplashText.IsEmpty()) strSplashText = SPLASH_DEFAULT_TEXT;
	if (c_pSplashWnd && c_pSplashWnd->m_hWnd) c_pSplashWnd->RedrawWindow();
}

void CSplashWnd::EnableSplashScreen(BOOL bEnable /*= TRUE*/)
{
	c_bShowSplashWnd = bEnable;
}

void CSplashWnd::ShowSplashScreen(CWnd* pParentWnd /*= NULL*/)
{
	if (!c_bShowSplashWnd || c_pSplashWnd != NULL)
		return;

	c_pSplashWnd = new CSplashWnd;
	if (!c_pSplashWnd->Create(pParentWnd))
		delete c_pSplashWnd;
	else
		c_pSplashWnd->UpdateWindow();
}

BOOL CSplashWnd::PreTranslateAppMessage(MSG*)
{
	return FALSE;	// message not handled
}

BOOL CSplashWnd::Create(CWnd* pParentWnd /*= NULL*/)
{
	return CreateEx(0,
		AfxRegisterWndClass(0, AfxGetApp()->LoadStandardCursor(IDC_ARROW)),
		MODVIEW_PRODUCT_NAME, WS_POPUP | WS_VISIBLE, 0, 0, SPLASH_W, SPLASH_H, pParentWnd->GetSafeHwnd(), NULL);
}

void CSplashWnd::HideSplashScreen(bool bCalledFromApp)
{
	if (bCalledFromApp)
	{
		gbSplashNotNeededByApp = true;
		return;
	}

	if (gbSplashNotNeededByApp && gbSplashScreenNotNeededByTimer && c_pSplashWnd)
	{
		// Destroy the window, and update the mainframe.
		c_pSplashWnd->DestroyWindow();
		if (AfxGetMainWnd()) AfxGetMainWnd()->UpdateWindow();
	}
}

void CSplashWnd::PostNcDestroy()
{
	// Free the C++ class.
	delete this;

	gbSplashScreenRunning = false;
}

int CSplashWnd::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CWnd::OnCreate(lpCreateStruct) == -1)
		return -1;

	CenterWindow();

	// Set a timer to destroy the splash screen.
	SetTimer(1, 1000, NULL);

	gbSplashScreenRunning = true;
	return 0;
}

void CSplashWnd::OnPaint()
{
	CPaintDC paint(this);
	CDC dc; CBitmap bmp;
	if (!dc.CreateCompatibleDC(&paint) || !bmp.CreateCompatibleBitmap(&paint, SPLASH_W, SPLASH_H)) return;
	CBitmap *pOldBmp = dc.SelectObject(&bmp);
	int saved = dc.SaveDC();

	// dark blue, a little lighter at the top, with a thin frame and a line of the three axis colours under the name
	for (int y = 0; y < SPLASH_H; y++) dc.FillSolidRect(0, y, SPLASH_W, 1, RGB(44 - 24 * y / SPLASH_H, 54 - 29 * y / SPLASH_H, 78 - 40 * y / SPLASH_H));
	dc.Draw3dRect(0, 0, SPLASH_W, SPLASH_H, RGB(96, 112, 150), RGB(96, 112, 150));

	auto font = [](CFont &f, int px, int weight, bool bLine) {
		f.CreateFont(-px, 0, 0, 0, weight, 0, bLine, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"); };
	CFont big, mid, small_, link;
	font(big, 40, FW_SEMIBOLD, false); font(mid, 17, FW_NORMAL, false); font(small_, 13, FW_NORMAL, false); font(link, 15, FW_NORMAL, true);
	dc.SetBkMode(TRANSPARENT);
	auto line = [&](CFont &f, COLORREF c, int y, int h, const CString &s) {
		dc.SelectObject(&f); dc.SetTextColor(c);
		CRect r(20, y, SPLASH_W - 20, y + h); dc.DrawText(s, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS); };

	line(big, RGB(255, 255, 255), 34, 54, MODVIEW_PRODUCT_NAME);
	dc.FillSolidRect(SPLASH_W / 2 - 90, 96, 60, 3, RGB(226, 84, 76));
	dc.FillSolidRect(SPLASH_W / 2 - 30, 96, 60, 3, RGB(92, 190, 104));
	dc.FillSolidRect(SPLASH_W / 2 + 30, 96, 60, 3, RGB(88, 146, 240));
	dc.SetBkMode(TRANSPARENT);
	line(mid, RGB(176, 188, 214), 104, 26, CString("version ") + MODVIEW_VERSION_STRING + ", " MODVIEW_BITS);
	line(mid, RGB(255, 214, 122), 146, 28, strSplashText);
	line(mid, RGB(226, 232, 244), 192, 24, "Built upon ModView 3 by Milamber");
	CString url = MODVIEW3_URL; url.Replace("https://", "");
	line(link, RGB(126, 180, 255), 216, 22, url);
	CSize s = dc.GetTextExtent(url);
	m_link.SetRect((SPLASH_W - s.cx) / 2, 216, (SPLASH_W + s.cx) / 2, 238);
	line(small_, RGB(138, 150, 176), 264, 20, "This program is protected by copyright laws as described in the About box.");

	paint.BitBlt(0, 0, SPLASH_W, SPLASH_H, &dc, 0, 0, SRCCOPY);
	dc.RestoreDC(saved);
	dc.SelectObject(pOldBmp);
}

void CSplashWnd::OnTimer(UINT_PTR)
{
	gbSplashScreenNotNeededByTimer = true;
	HideSplashScreen(false);
}

void CSplashWnd::OnLButtonUp(UINT, CPoint point)
{
	if (m_link.PtInRect(point)) ::ShellExecuteA(m_hWnd, "open", MODVIEW3_URL, NULL, NULL, SW_SHOWNORMAL);
}

BOOL CSplashWnd::OnSetCursor(CWnd *pWnd, UINT nHitTest, UINT message)
{
	CPoint p; ::GetCursorPos(&p); ScreenToClient(&p);
	if (m_link.PtInRect(p)) { ::SetCursor(::LoadCursor(NULL, IDC_HAND)); return TRUE; }
	return CWnd::OnSetCursor(pWnd, nHitTest, message);
}
