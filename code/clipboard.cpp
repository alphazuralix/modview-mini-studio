// Filename:-	clipboard.cpp
//
#include "stdafx.h"
#include "includes.h"
//#include <windows.h>
//#include <stdio.h>
//#include <assert.h>
//#include "oddbits.h"
#include "text.h"
//
#include "clipboard.h"



#define APP_HWND AppVars.hWnd



BOOL ClipBoard_SendDIB(LPVOID pvData, int iBytes)
{
	HGLOBAL hXferBuffer = GlobalAlloc((UINT)GMEM_MOVEABLE|GMEM_DDESHARE,(DWORD)iBytes);	
	if (hXferBuffer)
	{
   		char *psLockedDest = (char*) GlobalLock(hXferBuffer);	
		memcpy(psLockedDest,pvData,iBytes);
		GlobalUnlock(psLockedDest);	
	
		if (OpenClipboard(APP_HWND))
		{
			EmptyClipboard();												// empty it (all handles to NULL);
			if((SetClipboardData((UINT)CF_DIB,hXferBuffer))==NULL)
			{
				CloseClipboard();												
				ErrorBox("ClipBoard_SendDIB(): Dammit, some sort of problem writing to the clipboard...");
				return FALSE;	// hmmmm... Oh well.
			}
			CloseClipboard();
			return TRUE;
		}
	}

	ErrorBox(va("ClipBoard_SendDIB(): Dammit, I can't allocate %d bytes for some strange reason (reboot, then try again, else tell me - Ste)",iBytes));
	return FALSE;			
}


BOOL Clipboard_SendString(LPCSTR psString)
{
	HGLOBAL hXferBuffer = GlobalAlloc((UINT)GMEM_MOVEABLE|GMEM_DDESHARE,(DWORD)strlen(psString)+1);	
	if (hXferBuffer)
	{
   		char *psLockedDest = (char*) GlobalLock(hXferBuffer);	
		memcpy(psLockedDest,psString,strlen(psString)+1);
		GlobalUnlock(psLockedDest);	
	
		if (OpenClipboard(APP_HWND))
		{
			EmptyClipboard();												// empty it (all handles to NULL);
			if((SetClipboardData((UINT)CF_TEXT,hXferBuffer))==NULL)
			{
				CloseClipboard();												
				ErrorBox("Clipboard_SendString(): Dammit, some sort of problem writing to the clipboard...");
				return FALSE;	// hmmmm... Oh well.
			}
			CloseClipboard();
			return TRUE;
		}
	}

	ErrorBox(va("Clipboard_SendString(): Dammit, I can't allocate %d bytes for some strange reason (reboot, then try again, else tell me - Ste)",strlen(psString)+1));
	return FALSE;			
}








////////////////////////////////////////////////////////////////////////
//
// from this point on is a bunch of crap that's not strictly clipboard stuff, 
//	but is used only in conjunction with it and therefore may as well go here.
//
//	This also includes another some more BMP code. This is here purely because
//	we need to be able to write BMPs, not just read them as the other code does...
//


#include <pshpack1.h>
typedef struct
{
	BYTE r,g,b;	// R&B different order to windoze's RGBTRIPLE struct
} GLRGBBYTES,*LPGLRGBBYTES;
#include <poppack.h>

typedef struct
{		
	BITMAPINFOHEADER BMPInfoHeader;
	RGBTRIPLE RGBData[1];	// a label just for addressing purposes, the actual array size depends on screen dims
} MEMORYBMP, *PMEMORYBMP;


static bool BMP_FlipTrueColour(LPCSTR psFilename);


static int iBMP_PixelWriteOffset;
static PMEMORYBMP pBMP = NULL;
static int iBMP_MallocSize;
//
static FILE *fhBMP = 0;


bool BMP_GetMemDIB(void *&pvAddress, int &iBytes)
{
	if (pBMP)
	{
		pvAddress = pBMP;
		iBytes = iBMP_MallocSize;
		return true;
	}

	return false;
}


void BMP_Free(void)
{
	if (pBMP)
	{
		free(pBMP);
		pBMP = NULL;
	}	
}



// open 24-bit RGB file either to disk or memory
//
// if psFileName == NULL, open memory file instead
//
static bool BMP_Open(LPCSTR psFilename, int iWidth, int iHeight)
{
	BITMAPFILEHEADER BMPFileHeader;
	BITMAPINFOHEADER BMPInfoHeader;

	int iPadBytes	= (4-((iWidth * sizeof(RGBTRIPLE))%4))&3;
	int iWidthBytes =     (iWidth * sizeof(RGBTRIPLE))+iPadBytes;
		
	BMP_Free();
	fhBMP = NULL;
	
	if (psFilename)
	{
		extern void CreatePath (const char *path);
		CreatePath(psFilename);

		fhBMP = fopen(psFilename,"wb");
		if (!(int)fhBMP)
			return false;
	}
	else
	{
		iBMP_MallocSize = sizeof(BITMAPINFOHEADER) + (iWidthBytes * iHeight);
		pBMP = (PMEMORYBMP) malloc ( iBMP_MallocSize );
		if (!pBMP)
			return false;
	}

	memset(&BMPFileHeader, 0, sizeof(BITMAPFILEHEADER));
	BMPFileHeader.bfType=(WORD)('B'+256*'M');
//	int iPad= ((sizeof(RGBTRIPLE)*iWidth)%3)*iHeight;	
//	BMPFileHeader.bfSize=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+(sizeof(RGBTRIPLE)*iWidth*iHeight);//+iPad;
	BMPFileHeader.bfSize=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+(iWidthBytes * iHeight);

	BMPFileHeader.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);	// No palette
	
	if (fhBMP)
	{
		fwrite	(&BMPFileHeader,sizeof(BMPFileHeader),1,fhBMP);
	}
	else
	{
		// memory version doesn't use the BITMAPFILEHEADER structure
	}

	memset(&BMPInfoHeader, 0, sizeof(BITMAPINFOHEADER));
	BMPInfoHeader.biSize=sizeof(BITMAPINFOHEADER);
	BMPInfoHeader.biWidth=iWidth;
	BMPInfoHeader.biHeight=iHeight;
	BMPInfoHeader.biPlanes=1;
	BMPInfoHeader.biBitCount=24;
	BMPInfoHeader.biCompression=BI_RGB; 
	BMPInfoHeader.biSizeImage=0;// BMPFileHeader.bfSize - (sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER));	// allowed for BI_RGB bitmaps
	BMPInfoHeader.biXPelsPerMeter=0;	// don't know about these
	BMPInfoHeader.biYPelsPerMeter=0;
	BMPInfoHeader.biClrUsed=0;
	BMPInfoHeader.biClrImportant=0;

	if (fhBMP)
	{
		fwrite	(&BMPInfoHeader,sizeof(BMPInfoHeader),1,fhBMP);
	}
	else
	{
		pBMP->BMPInfoHeader = BMPInfoHeader;	// struct copy
		iBMP_PixelWriteOffset = 0;
	}

	return true;
}

static bool BMP_WritePixel(byte Red, byte Green, byte Blue)
{
	RGBTRIPLE Trip = {0,0,0};

	Trip.rgbtRed	= Red;
	Trip.rgbtGreen	= Green;
	Trip.rgbtBlue	= Blue;

	if (fhBMP)
	{
		fwrite(&Trip, sizeof(RGBTRIPLE), 1, fhBMP);
	}
	else
	{
		RGBTRIPLE *pDest = (RGBTRIPLE *) ((byte *)pBMP->RGBData + iBMP_PixelWriteOffset);

		*pDest = Trip;

		iBMP_PixelWriteOffset += sizeof(RGBTRIPLE);
	}

	return true;
}

// BMP files need padding to 4-byte boundarys after writing each scan line... (which sucks, and messes up pixel indexing)
//
static bool BMP_WriteLinePadding(int iPixelsPerLine)
{
	static char cPad[4]={0};

	int iPadBytes = (4-((iPixelsPerLine * sizeof(RGBTRIPLE))%4))&3;

	if (iPadBytes)
	{
		if (fhBMP)
		{
			fwrite( &cPad, iPadBytes, 1, fhBMP);
		}
		else
		{
			iBMP_PixelWriteOffset += iPadBytes;	// <g>, can't be bothered padding with zeroes
		}
	}
	return true;
}

// BMP files are stored upside down, but if we're writing this out as a result of doing an OpenGL pixel read, then
//	the src buffer will be upside down anyway, so I added this flip-bool -Ste
//
// (psFilename can be NULL for mem files)
//
static bool BMP_Close(LPCSTR psFilename, bool bFlipFinal)
{
	if (fhBMP)
	{
		fclose (fhBMP);
		fhBMP = NULL;
	}
	else
	{
		#if 1

		int iPadBytes	= (4-((pBMP->BMPInfoHeader.biWidth * sizeof(RGBTRIPLE))%4))&3;
		int iWidthBytes =     (pBMP->BMPInfoHeader.biWidth * sizeof(RGBTRIPLE))+iPadBytes;

		assert(iBMP_PixelWriteOffset == iWidthBytes * pBMP->BMPInfoHeader.biHeight);
		assert((iBMP_PixelWriteOffset + (int)sizeof(BITMAPINFOHEADER)) == iBMP_MallocSize);

		#endif
	}

	if (bFlipFinal)
	{
		if (psFilename)
		{
			if (!BMP_FlipTrueColour(psFilename))
				return false;
		}
	}

	return true;
}


static bool BMP_FlipTrueColour(LPCSTR psFilename)
{
	BITMAPFILEHEADER BMPFileHeader;
	BITMAPINFOHEADER BMPInfoHeader;
	RGBTRIPLE *RGBTriples, *tTopLine, *tBottomLine;//, *AfterLastLine;
	BYTE  *byTopLine, *byBottomLine, *byAfterLastLine;
	RGBTRIPLE Trip;
	int x,y;
	int iPadBytes,iRealWidth;


// reopen it to flip it
	fhBMP=fopen(psFilename,"rb");	// checked fopen
	if (!(int)fhBMP)
		return false;

	fread	(&BMPFileHeader,sizeof(BMPFileHeader),1,fhBMP);
	fread	(&BMPInfoHeader,sizeof(BMPInfoHeader),1,fhBMP);
	iPadBytes = (4-((BMPInfoHeader.biWidth * sizeof(RGBTRIPLE))%4))&3;
	iRealWidth=(sizeof(RGBTRIPLE)*BMPInfoHeader.biWidth)+iPadBytes;

	RGBTriples=(RGBTRIPLE *)malloc(iRealWidth*BMPInfoHeader.biHeight);
	fread	(RGBTriples,iRealWidth*BMPInfoHeader.biHeight,1,fhBMP);

	fclose (fhBMP);

	byTopLine=(BYTE *)RGBTriples;
	byAfterLastLine=byTopLine+iRealWidth*BMPInfoHeader.biHeight;

// actually flip it
	for (y=0;	y<BMPInfoHeader.biHeight/2;	y++)
	{
		byBottomLine=byAfterLastLine-((y+1)*iRealWidth);

		tTopLine=(RGBTRIPLE *)byTopLine;
		tBottomLine=(RGBTRIPLE *)byBottomLine;

		for (x=0;	x<BMPInfoHeader.biWidth;	x++)
		{
			Trip=tTopLine[x];
			tTopLine[x]=tBottomLine[x];
			tBottomLine[x]=Trip;
		}

		byTopLine+=iRealWidth;
	}

	
// rewrite it flipped
	fhBMP=fopen(psFilename,"wb");	// checked fopen
	if (!(int)fhBMP)
		return false;
	fwrite	(&BMPFileHeader,sizeof(BMPFileHeader),1,fhBMP);
	fwrite	(&BMPInfoHeader,sizeof(BMPInfoHeader),1,fhBMP);
	fwrite	(RGBTriples,(iRealWidth)*BMPInfoHeader.biHeight,1,fhBMP);
	fclose (fhBMP);
	free(RGBTriples);

	return true;
}












// if psFilename == NULL, takes a memory screenshot in DIB format (for copying to clipboard)
//
bool ScreenShot(LPCSTR psFilename,			// else NULL = take memory snapshot (for clipboard)
				LPCSTR psCopyrightMessage,	// /* = NULL */
				int iWidth,					// /* = <screenwidth>  */
				int iHeight					// /* = <screenheight> */
				)
{
	bool bReturn = false;

	int iOldPack;	
	glGetIntegerv(GL_PACK_ALIGNMENT,&iOldPack);
	glPixelStorei(GL_PACK_ALIGNMENT,1);
	
	void *pvGLPixels = malloc (iWidth * iHeight * 3);	// 3 = R,G,B

	if (pvGLPixels)
	{
		if (psCopyrightMessage)
		{
			bool bOldInhibit = gbTextInhibit;
			gbTextInhibit = false;
			Text_DisplayFlat(psCopyrightMessage, 0, (iHeight-TEXT_DEPTH)-1,255,255,255);	// y-1 = aesthetic only
			gbTextInhibit = bOldInhibit;
		}

		glReadPixels(	0,					// x
						0,					// y (from bottom left)
						iWidth,				// width
						iHeight,			// height
						GL_RGB,				// format
						GL_UNSIGNED_BYTE,	// type
						pvGLPixels			// buffer ptr 			
						);

		// save area is valid size...
		//
		if (BMP_Open(psFilename, iWidth, iHeight))
		{
			for (int y=0; y<iHeight; y++)				
			{
				LPGLRGBBYTES 
				lpGLRGBBytes = (LPGLRGBBYTES) pvGLPixels;
				lpGLRGBBytes+= y * iWidth;

				for (int x=0; x<iWidth; x++, lpGLRGBBytes++)
				{
					BMP_WritePixel(lpGLRGBBytes->r,lpGLRGBBytes->g,lpGLRGBBytes->b);
				}

				BMP_WriteLinePadding(iWidth);	// arg is # pixels per row	
			}

			BMP_Close(psFilename,false);	// false = bFlipFinal			

			bReturn = true;
		}

		free(pvGLPixels);
		pvGLPixels = NULL;	// yeah...yeah
	}	

	glPixelStorei(GL_PACK_ALIGNMENT,iOldPack);

	return bReturn;
}


// =============================================================================
// PNG Writing (minimal encoder using zlib deflate)
// =============================================================================

#include "zlib/zlib.h"

static void PNG_WriteBE32(FILE *f, unsigned int v) {
	fputc((v>>24)&0xFF, f); fputc((v>>16)&0xFF, f); fputc((v>>8)&0xFF, f); fputc(v&0xFF, f);
}

static unsigned int PNG_CRC32(const unsigned char *data, int len) {
	unsigned int crc = 0xFFFFFFFF;
	static unsigned int table[256] = {0};
	if (!table[1]) {
		for (int i = 0; i < 256; i++) {
			unsigned int c = i;
			for (int j = 0; j < 8; j++) c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
			table[i] = c;
		}
	}
	for (int i = 0; i < len; i++) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
	return crc ^ 0xFFFFFFFF;
}

static void PNG_WriteChunk(FILE *f, const char *type, const unsigned char *data, int len) {
	PNG_WriteBE32(f, len);
	fwrite(type, 1, 4, f);
	if (data && len > 0) fwrite(data, 1, len, f);
	// CRC covers type + data
	unsigned char *buf = (unsigned char*)malloc(4 + len);
	memcpy(buf, type, 4);
	if (data && len > 0) memcpy(buf+4, data, len);
	PNG_WriteBE32(f, PNG_CRC32(buf, 4 + len));
	free(buf);
}

// Build the full PNG byte stream into a malloc'd buffer. Returns NULL on
// failure. *outSize gets the total size in bytes. Caller frees with free().
// Same wire-format as the file-output path; refactored so the same encoder
// can drive both file save and clipboard-paste.
static unsigned char *PNG_Encode(int width, int height, const unsigned char *rgba, int *outSize)
{
	if (outSize) *outSize = 0;

	// IHDR (13 bytes)
	unsigned char ihdr[13];
	ihdr[0]=(width>>24)&0xFF; ihdr[1]=(width>>16)&0xFF; ihdr[2]=(width>>8)&0xFF; ihdr[3]=width&0xFF;
	ihdr[4]=(height>>24)&0xFF; ihdr[5]=(height>>16)&0xFF; ihdr[6]=(height>>8)&0xFF; ihdr[7]=height&0xFF;
	ihdr[8] = 8;  // bit depth
	ihdr[9] = 6;  // color type: RGBA
	ihdr[10] = 0; // compression
	ihdr[11] = 0; // filter
	ihdr[12] = 0; // interlace

	// Raw scanlines: filter byte 0 + RGBA per pixel, flipped vertically for GL
	int rawLen = height * (1 + width * 4);
	unsigned char *raw = (unsigned char*)malloc(rawLen);
	if (!raw) return NULL;
	for (int y = 0; y < height; y++) {
		int srcY = height - 1 - y;
		raw[y * (1 + width*4)] = 0;
		memcpy(&raw[y * (1 + width*4) + 1], &rgba[srcY * width * 4], width * 4);
	}

	// Deflate
	uLong compBufLen = rawLen + rawLen/100 + 12 + 64;
	unsigned char *comp = (unsigned char*)malloc(compBufLen);
	if (!comp) { free(raw); return NULL; }
	uLong compLen = 0;
	{
		z_stream strm = {0};
		deflateInit(&strm, Z_DEFAULT_COMPRESSION);
		strm.next_in = raw;
		strm.avail_in = rawLen;
		strm.next_out = comp;
		strm.avail_out = compBufLen;
		deflate(&strm, Z_FINISH);
		compLen = strm.total_out;
		deflateEnd(&strm);
	}
	free(raw);
	if (compLen == 0) { free(comp); return NULL; }

	// Total size: 8 sig + 12 IHDR overhead + 13 IHDR data + 12 IDAT overhead +
	// compLen + 12 IEND overhead. Each chunk = 4 length + 4 type + data + 4 CRC.
	int totalSize = 8 + (12 + 13) + (12 + (int)compLen) + (12 + 0);
	unsigned char *out = (unsigned char*)malloc(totalSize);
	if (!out) { free(comp); return NULL; }
	int pos = 0;

	// Signature
	const unsigned char sig[] = {137,80,78,71,13,10,26,10};
	memcpy(out + pos, sig, 8); pos += 8;

	// Helper: write a chunk into out at pos, return new pos.
	#define WRITE_CHUNK(typ, data, len) do { \
		int _len = (len); \
		out[pos+0] = (_len>>24)&0xFF; out[pos+1] = (_len>>16)&0xFF; \
		out[pos+2] = (_len>>8)&0xFF;  out[pos+3] = _len&0xFF; \
		pos += 4; \
		out[pos+0] = (typ)[0]; out[pos+1] = (typ)[1]; out[pos+2] = (typ)[2]; out[pos+3] = (typ)[3]; \
		unsigned char *crcStart = out + pos; \
		pos += 4; \
		if (_len > 0 && (data) != NULL) { memcpy(out + pos, (data), _len); pos += _len; } \
		unsigned int crc = PNG_CRC32(crcStart, 4 + _len); \
		out[pos+0] = (crc>>24)&0xFF; out[pos+1] = (crc>>16)&0xFF; \
		out[pos+2] = (crc>>8)&0xFF;  out[pos+3] = crc&0xFF; \
		pos += 4; \
	} while (0)

	WRITE_CHUNK("IHDR", ihdr, 13);
	WRITE_CHUNK("IDAT", comp, (int)compLen);
	WRITE_CHUNK("IEND", NULL, 0);

	#undef WRITE_CHUNK

	free(comp);
	if (outSize) *outSize = pos;
	return out;
}

static bool PNG_Save(LPCSTR filename, int width, int height, const unsigned char *rgba)
{
	int pngSize = 0;
	unsigned char *pngData = PNG_Encode(width, height, rgba, &pngSize);
	if (!pngData) return false;

	FILE *f = fopen(filename, "wb");
	if (!f) { free(pngData); return false; }

	size_t written = fwrite(pngData, 1, pngSize, f);
	fclose(f);
	free(pngData);
	return (int)written == pngSize;
}


// =============================================================================
// Transparent PNG Screenshot
// Renders twice (black bg + white bg) to compute alpha, saves as RGBA PNG
// =============================================================================

extern void ModelList_Render(int iWindowWidth, int iWindowHeight);
extern bool gbTextInhibit;

// Dual-render the scene against black + white backgrounds and reconstruct
// premultiplied alpha. Returns a malloc'd RGBA buffer (caller frees) on
// success, NULL on failure. Shared by the file-save path and the clipboard
// path so we render only once per screenshot regardless of destination.
static unsigned char *ScreenShot_ComputeRGBA(int iWidth, int iHeight)
{
	int pixelCount = iWidth * iHeight;
	int rgbSize = pixelCount * 3;
	unsigned char *blackBG = (unsigned char*)malloc(rgbSize);
	unsigned char *whiteBG = (unsigned char*)malloc(rgbSize);
	unsigned char *rgba = (unsigned char*)malloc(pixelCount * 4);
	if (!blackBG || !whiteBG || !rgba) {
		free(blackBG); free(whiteBG); free(rgba);
		return NULL;
	}

	int iOldPack;
	glGetIntegerv(GL_PACK_ALIGNMENT, &iOldPack);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);

	byte origR = AppVars._R, origG = AppVars._G, origB = AppVars._B;

	AppVars._R = 0; AppVars._G = 0; AppVars._B = 0;
	gbTextInhibit = true;
	ModelList_Render(iWidth, iHeight);
	glReadPixels(0, 0, iWidth, iHeight, GL_RGB, GL_UNSIGNED_BYTE, blackBG);

	AppVars._R = 255; AppVars._G = 255; AppVars._B = 255;
	ModelList_Render(iWidth, iHeight);
	glReadPixels(0, 0, iWidth, iHeight, GL_RGB, GL_UNSIGNED_BYTE, whiteBG);

	gbTextInhibit = false;

	AppVars._R = origR; AppVars._G = origG; AppVars._B = origB;

	for (int i = 0; i < pixelCount; i++) {
		int bR = blackBG[i*3+0], bG = blackBG[i*3+1], bB = blackBG[i*3+2];
		int wR = whiteBG[i*3+0], wG = whiteBG[i*3+1], wB = whiteBG[i*3+2];

		int diffR = wR - bR; if (diffR < 0) diffR = 0;
		int diffG = wG - bG; if (diffG < 0) diffG = 0;
		int diffB = wB - bB; if (diffB < 0) diffB = 0;
		int maxDiff = diffR; if (diffG > maxDiff) maxDiff = diffG; if (diffB > maxDiff) maxDiff = diffB;
		int alphaFromDiff = 255 - maxDiff;

		int maxBlack = bR; if (bG > maxBlack) maxBlack = bG; if (bB > maxBlack) maxBlack = bB;
		int alpha = alphaFromDiff;
		if (maxBlack > alpha) alpha = maxBlack;
		if (alpha < 0) alpha = 0;
		if (alpha > 255) alpha = 255;

		int finalR, finalG, finalB;
		if (alpha > 0) {
			finalR = bR * 255 / alpha; if (finalR > 255) finalR = 255;
			finalG = bG * 255 / alpha; if (finalG > 255) finalG = 255;
			finalB = bB * 255 / alpha; if (finalB > 255) finalB = 255;
		} else {
			finalR = finalG = finalB = 0;
		}

		rgba[i*4+0] = (unsigned char)finalR;
		rgba[i*4+1] = (unsigned char)finalG;
		rgba[i*4+2] = (unsigned char)finalB;
		rgba[i*4+3] = (unsigned char)alpha;
	}

	glPixelStorei(GL_PACK_ALIGNMENT, iOldPack);
	free(blackBG);
	free(whiteBG);
	return rgba;
}

// RGBA of the scene as currently shown, transparent background, bottom row first. malloc'd, caller frees. Used for menu icons.
unsigned char *ScreenShot_GetRGBA(int iWidth, int iHeight)
{
	return ScreenShot_ComputeRGBA(iWidth, iHeight);
}

bool ScreenShotPNG_Transparent(LPCSTR psFilename, int iWidth, int iHeight)
{
	unsigned char *rgba = ScreenShot_ComputeRGBA(iWidth, iHeight);
	if (!rgba) return false;
	bool bResult = PNG_Save(psFilename, iWidth, iHeight, rgba);
	free(rgba);
	return bResult;
}

// Stamps the freshly-rendered transparent PNG onto the system clipboard
// alongside any existing CF_DIB the caller has already placed. The "PNG"
// registered clipboard format is what Photoshop / GIMP / Office /
// browsers consume when they want alpha-aware paste; CF_DIB stays for
// legacy apps that only do flat bitmaps. Returns true on success.
//
// We open the clipboard WITHOUT calling EmptyClipboard so any format the
// caller already deposited (typically CF_DIB via ClipBoard_SendDIB) is
// preserved.
bool ScreenShotPNG_Transparent_ToClipboard(int iWidth, int iHeight)
{
	unsigned char *rgba = ScreenShot_ComputeRGBA(iWidth, iHeight);
	if (!rgba) return false;

	int pngSize = 0;
	unsigned char *pngData = PNG_Encode(iWidth, iHeight, rgba, &pngSize);
	free(rgba);
	if (!pngData) return false;

	UINT cfPng = RegisterClipboardFormatA("PNG");
	if (!cfPng) { free(pngData); return false; }

	HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, pngSize);
	if (!hMem) { free(pngData); return false; }
	void *pDst = GlobalLock(hMem);
	if (!pDst) { GlobalFree(hMem); free(pngData); return false; }
	memcpy(pDst, pngData, pngSize);
	GlobalUnlock(hMem);
	free(pngData);

	if (!OpenClipboard(APP_HWND)) {
		GlobalFree(hMem);
		return false;
	}
	// SetClipboardData transfers ownership of hMem to the OS on success.
	if (!SetClipboardData(cfPng, hMem)) {
		CloseClipboard();
		GlobalFree(hMem);
		return false;
	}
	CloseClipboard();
	return true;
}

//////////////// eof ////////////////

