// Splash.h : the start-up screen, shown while the program loads
//

#ifndef _SPLASH_SCRN_
#define _SPLASH_SCRN_

class CSplashWnd : public CWnd
{
protected:
	CSplashWnd();

public:
	static void EnableSplashScreen(BOOL bEnable = TRUE);
	static void ShowSplashScreen(CWnd* pParentWnd = NULL);
	static BOOL PreTranslateAppMessage(MSG* pMsg);
	static void StatusMessage(LPCSTR psMessage);
	static void HideSplashScreen(bool bCalledFromApp);

	virtual ~CSplashWnd();
	virtual void PostNcDestroy();

protected:
	BOOL Create(CWnd* pParentWnd = NULL);

	CRect m_link;			// where the address of ModView 3 is

	static BOOL c_bShowSplashWnd;
	static CSplashWnd* c_pSplashWnd;

	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg BOOL OnEraseBkgnd(CDC *) { return TRUE; }
	afx_msg void OnPaint();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg BOOL OnSetCursor(CWnd *pWnd, UINT nHitTest, UINT message);
	DECLARE_MESSAGE_MAP()
};

#define MODVIEW3_URL "https://github.com/Milamber0/ModView"		// the program this one is built on

#endif
