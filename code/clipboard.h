// Filename:-	clipboard.h
//

#ifndef CLIPBOARD_H
#define CLIPBOARD_H


BOOL Clipboard_SendString(LPCSTR psString);
BOOL ClipBoard_SendDIB(LPVOID pvData, int iBytes);

// other stuff that's not actually clipboard, but is called only in conjunction with it anyway...
//
bool ScreenShot(LPCSTR psFilename = NULL, LPCSTR psCopyrightMessage = NULL, int iWidth = g_iScreenWidth, int iHeight = g_iScreenHeight);
bool ScreenShotPNG_Transparent(LPCSTR psFilename, int iWidth = g_iScreenWidth, int iHeight = g_iScreenHeight);

// Same dual-render alpha extraction as ScreenShotPNG_Transparent, but writes
// the resulting PNG bytes to the system clipboard via the registered "PNG"
// format that Photoshop / GIMP / Office / browsers consume. Caller must
// have already opened the clipboard - this just adds the format alongside
// any existing CF_DIB the caller stamped for legacy apps.
bool ScreenShotPNG_Transparent_ToClipboard(int iWidth = g_iScreenWidth, int iHeight = g_iScreenHeight);

bool BMP_GetMemDIB(void *&pvAddress, int &iBytes);
void BMP_Free(void);

#endif

/////////////////// eof //////////////////

