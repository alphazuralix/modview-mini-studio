// Filename:-	recolor.cpp
//
// Non-destructive recolor layers. See recolor.h.
//

#include "stdafx.h"
#include "includes.h"
#include "R_Common.h"
#include "R_Model.h"
#include "shader.h"
#include "textures.h"
#include "skins.h"
#include "oldskins.h"
#include "model.h"
#include "special_defines.h"
#include "generic_stuff.h"
#include "pk3.h"
#include "recolor.h"
#include <math.h>
#include <map>
#include <string>
#include <vector>
#include <set>
#include <algorithm>
#include <stdio.h>

void (*g_pfnRecolorUIRefresh)(void) = NULL;
bool g_bRecolorPickMode = false;
void (*g_pfnRecolorPickResult)(const RecolorPick_t &pick) = NULL;

extern bool ModView_MakeGLCurrent(void);	// modviewview.cpp

namespace {

std::vector<RecolorLayer_t>		g_Layers;
int								g_iNextLayerId = 1;

std::vector<RecolorSurface_t>	g_Surfaces;
bool							g_bMappingValid = false;
int								g_iMapVersion = 1;
std::string						g_strMapSig;
std::set<std::string>			g_LastAffected;		// textures touched at the last refresh, so un-doing an edit restores them

struct CachedMask_t
{
	int							iMapVersion;
	int							iMaskGen;
	int							w, h;
	std::vector<unsigned char>	data;
};
std::map<std::string, CachedMask_t>	g_Masks;	// key = "<layerId>|<texture>"

std::string Lower(const char *ps)
{
	std::string s(ps ? ps : "");
	for (size_t i = 0; i < s.size(); i++)
	{
		if (s[i] == '\\') s[i] = '/';
		s[i] = (char)tolower((unsigned char)s[i]);
	}
	return s;
}

bool IsGfxTexture(const std::string &s)
{
	return s.compare(0, 4, "gfx/") == 0;
}

// ---------------------------------------------------------------- colors

void RGB2HSV(float r, float g, float b, float &h, float &s, float &v)
{
	float mx = max(r, max(g, b)), mn = min(r, min(g, b));
	float d = mx - mn;
	v = mx;
	s = mx > 0.0f ? d / mx : 0.0f;
	if (d <= 0.00001f) { h = 0.0f; return; }
	if (mx == r)		h = (g - b) / d + (g < b ? 6.0f : 0.0f);
	else if (mx == g)	h = (b - r) / d + 2.0f;
	else				h = (r - g) / d + 4.0f;
	h /= 6.0f;
}

void HSV2RGB(float h, float s, float v, float &r, float &g, float &b)
{
	h -= floorf(h);
	float hh = h * 6.0f;
	int i = (int)hh;
	float f = hh - i;
	float p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
	switch (i % 6)
	{
		case 0: r = v; g = t; b = p; break;
		case 1: r = q; g = v; b = p; break;
		case 2: r = p; g = v; b = t; break;
		case 3: r = p; g = q; b = v; break;
		case 4: r = t; g = p; b = v; break;
		default: r = v; g = p; b = q; break;
	}
}

float Clamp01(float f) { return f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f); }

void ColorrefToHSV(unsigned c, float &h, float &s, float &v)
{
	RGB2HSV((c & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, ((c >> 16) & 0xFF) / 255.0f, h, s, v);
}

// how close (0..1) a pixel is to the selected color: 1 = inside the core, falling to 0 at the tolerance edge
struct SelRT_t
{
	float h, s, v;
	float thr, inner;
};

void SelSetup(SelRT_t &S, unsigned colorref, int iTolerance, int iFeather)
{
	ColorrefToHSV(colorref, S.h, S.s, S.v);
	S.thr   = 0.03f + (iTolerance / 100.0f) * 0.9f;
	S.inner = S.thr * (1.0f - (iFeather / 100.0f));
}

float SelWeight(const SelRT_t &S, float h, float s, float v)
{
	float dh = fabsf(h - S.h);
	if (dh > 0.5f) dh = 1.0f - dh;
	float sw = min(s, S.s);									// hue means little for grey-ish pixels
	float a = 2.0f * dh * sw, b = 0.6f * (s - S.s), c = 0.35f * (v - S.v);
	float d = sqrtf(a * a + b * b + c * c);
	if (d <= S.inner) return 1.0f;
	if (d >= S.thr)   return 0.0f;
	return (S.thr - d) / (S.thr - S.inner);
}

// ---------------------------------------------------------------- model <-> texture mapping

model_t *CurrentModel(mdxmHeader_t **ppHdr)
{
	ModelHandle_t h = Model_GetPrimaryHandle();
	model_t *mod = R_GetModelByHandle(h);
	if (!mod || !mod->mdxm) return NULL;
	*ppHdr = mod->mdxm;
	return mod;
}

mdxmSurfHierarchy_t *SurfInfo(mdxmHeader_t *hdr, int i)
{
	mdxmHierarchyOffsets_t *offs = (mdxmHierarchyOffsets_t *)((byte *)hdr + sizeof(mdxmHeader_t));
	return (mdxmSurfHierarchy_t *)((byte *)offs + offs->offsets[i]);
}

void AddTexture(std::vector<std::string> &v, const char *psName)
{
	if (!psName || !psName[0]) return;
	std::string s = Lower(psName);
	if (IsGfxTexture(s)) return;
	if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
}

// builds the surface list + the textures each one uses, with the current skin applied. Returns a signature string.
std::string BuildMapping(std::vector<RecolorSurface_t> &out)
{
	out.clear();
	std::string sig;

	mdxmHeader_t *hdr = NULL;
	model_t *mod = CurrentModel(&hdr);
	if (!mod) return sig;

	ModelHandle_t h = Model_GetPrimaryHandle();

	for (int i = 0; i < hdr->numSurfaces; i++)
	{
		mdxmSurfHierarchy_t *si = SurfInfo(hdr, i);
		if (si->flags & G2SURFACEFLAG_ISBOLT) continue;		// tag surfaces have nothing to color

		RecolorSurface_t rs;
		rs.index = i;
		rs.name  = Lower(si->name);

		GLuint skinBind = AnySkin_GetGLBind(h, si->shader, si->name);
		LPCSTR psShader = AnySkin_GetShaderName(h, si->shader, si->name);

		if (skinBind == (GLuint)-1 || (psShader && !strcmp(psShader, "*off")))
		{
			rs.shader = "*off";
		}
		else
		{
			if (!psShader || !psShader[0]) psShader = si->shader;
			rs.shader = Lower(psShader);

			if (skinBind)
			{
				AddTexture(rs.textures, Texture_GetNameByBind(skinBind));
			}
			else if (psShader && psShader[0])
			{
				shader_t *sh = R_FindShader(psShader);
				if (sh)
				{
					for (int st = 0; st < sh->numStages; st++)
					{
						if (!sh->stages[st].active) continue;
						AddTexture(rs.textures, Texture_GetNameByBind(sh->stages[st].bundle[0].textures[0]));
					}
				}
			}
		}

		sig += rs.name; sig += '='; sig += rs.shader; sig += '#';
		char sBind[16]; sprintf(sBind, "%u;", skinBind);
		sig += sBind;
		for (size_t t = 0; t < rs.textures.size(); t++) { sig += rs.textures[t]; sig += ','; }
		sig += '\n';

		out.push_back(rs);
	}
	return sig;
}

void MapChanged(void)
{
	g_iMapVersion++;
	g_Masks.clear();		// every cached mask belongs to the old mapping; they are rebuilt on demand
}

void EnsureMapping(void)
{
	if (g_bMappingValid) return;
	g_strMapSig = BuildMapping(g_Surfaces);
	g_bMappingValid = true;
	MapChanged();
}

void DropMasksOf(int iLayerId)
{
	char sKey[32];
	sprintf(sKey, "%d|", iLayerId);
	const size_t n = strlen(sKey);
	for (std::map<std::string, CachedMask_t>::iterator it = g_Masks.begin(); it != g_Masks.end();)
	{
		if (it->first.compare(0, n, sKey) == 0) it = g_Masks.erase(it);
		else ++it;
	}
}

// a layer that would leave every pixel as it is (sliders at zero): no need to touch the pixels at all
bool LayerIsNoOp(const RecolorLayer_t &L)
{
	switch (L.type)
	{
		case RC_HSV:		return L.hue == 0 && L.sat == 0 && L.val == 0;
		case RC_COLORIZE:	return L.amount <= 0;
		case RC_BRIGHTCON:	return L.bright == 0 && L.contrast == 0;
	}
	return false;
}

bool SurfaceUsesTexture(const RecolorSurface_t &rs, const std::string &tex)
{
	return std::find(rs.textures.begin(), rs.textures.end(), tex) != rs.textures.end();
}

// ---------------------------------------------------------------- masks from surface UVs

mdxmSurface_t *SurfaceData(model_t *mod, int iSurface)
{
	return mod->mdxmsurf[0][iSurface];
}

void RasterTri(std::vector<unsigned char> &m, int w, int h, const float *u0, const float *u1, const float *u2)
{
	// translate so the triangle's minimum corner sits in 0..1, then fill with wrap-around so tiled UVs still work
	float minu = min(u0[0], min(u1[0], u2[0])), minv = min(u0[1], min(u1[1], u2[1]));
	float ou = floorf(minu), ov = floorf(minv);
	float x0 = (u0[0] - ou) * w, y0 = (u0[1] - ov) * h;
	float x1 = (u1[0] - ou) * w, y1 = (u1[1] - ov) * h;
	float x2 = (u2[0] - ou) * w, y2 = (u2[1] - ov) * h;

	int xmin = (int)floorf(min(x0, min(x1, x2))) - 1, xmax = (int)ceilf(max(x0, max(x1, x2))) + 1;
	int ymin = (int)floorf(min(y0, min(y1, y2))) - 1, ymax = (int)ceilf(max(y0, max(y1, y2))) + 1;
	if (xmax - xmin > w * 3 || ymax - ymin > h * 3) return;		// garbage coordinates

	float den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
	if (fabsf(den) < 1e-9f) return;

	for (int y = ymin; y <= ymax; y++)
	{
		for (int x = xmin; x <= xmax; x++)
		{
			float px = x + 0.5f, py = y + 0.5f;
			float a = ((y1 - y2) * (px - x2) + (x2 - x1) * (py - y2)) / den;
			float b = ((y2 - y0) * (px - x2) + (x0 - x2) * (py - y2)) / den;
			float c = 1.0f - a - b;
			const float e = -0.02f;		// a little slack so shared edges leave no gaps
			if (a >= e && b >= e && c >= e)
			{
				int wx = ((x % w) + w) % w, wy = ((y % h) + h) % h;
				m[wy * w + wx] = 255;
			}
		}
	}
}

void Dilate(std::vector<unsigned char> &m, int w, int h)
{
	std::vector<unsigned char> src(m);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			if (src[y * w + x]) continue;
			bool bAny = false;
			for (int dy = -1; dy <= 1 && !bAny; dy++)
				for (int dx = -1; dx <= 1; dx++)
				{
					int nx = x + dx, ny = y + dy;
					if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
					if (src[ny * w + nx]) { bAny = true; break; }
				}
			if (bAny) m[y * w + x] = 255;
		}
}

// ---------------------------------------------------------------- applying one layer

bool LayerWorksOn(const RecolorLayer_t &L, const std::string &tex)
{
	if (IsGfxTexture(tex)) return false;

	if (L.surfaces.empty())
	{
		if (!g_bMappingValid || g_Surfaces.empty()) return true;	// not mapped yet: treat every model texture as fair game
		for (size_t i = 0; i < g_Surfaces.size(); i++)
			if (SurfaceUsesTexture(g_Surfaces[i], tex)) return true;
		return false;
	}

	for (size_t i = 0; i < g_Surfaces.size(); i++)
		if (L.surfaces.count(g_Surfaces[i].name) && SurfaceUsesTexture(g_Surfaces[i], tex)) return true;
	return false;
}

const unsigned char *GetMaskCached(const RecolorLayer_t &L, const std::string &tex, int w, int h)
{
	if (L.surfaces.empty()) return NULL;

	char sKey[32];
	sprintf(sKey, "%d|", L.id);
	std::string key = std::string(sKey) + tex;

	CachedMask_t &cm = g_Masks[key];
	if (cm.data.empty() || cm.iMapVersion != g_iMapVersion || cm.iMaskGen != L.maskGen || cm.w != w || cm.h != h)
	{
		cm.iMapVersion = g_iMapVersion;
		cm.iMaskGen = L.maskGen;
		cm.w = w; cm.h = h;
		Recolor_BuildLayerMask(L, tex, w, h, cm.data);
	}
	return &cm.data[0];
}

// per-channel median over a (2r+1) square (clamped at the borders), sliding histograms (Huang): out = w*h*3 bytes
static void MedianRGB(const unsigned char *rgba, int w, int h, int r, std::vector<unsigned char> &out)
{
	out.resize((size_t)w * h * 3);
	for (int c = 0; c < 3; c++)
		for (int y = 0; y < h; y++)
		{
			const int y0 = max(0, y - r), y1 = min(h - 1, y + r);
			int hist[256] = { 0 }, cnt = 0;
			auto addCol = [&](int x, int d) { for (int yy = y0; yy <= y1; yy++) hist[rgba[((size_t)yy * w + x) * 4 + c]] += d; cnt += d * (y1 - y0 + 1); };
			for (int x = 0; x <= min(w - 1, r); x++) addCol(x, 1);
			for (int x = 0; x < w; x++)
			{
				if (x > 0)
				{
					if (x - r - 1 >= 0) addCol(x - r - 1, -1);
					if (x + r < w) addCol(x + r, 1);
				}
				int half = (cnt + 1) / 2, acc = 0, v = 0;
				for (; v < 255; v++) { acc += hist[v]; if (acc >= half) break; }
				out[((size_t)y * w + x) * 3 + c] = (unsigned char)v;
			}
		}
}

void ApplyLayer(const RecolorLayer_t &L, const std::string &tex, unsigned char *p, int w, int h)
{
	const unsigned char *pMask = GetMaskCached(L, tex, w, h);

	const bool bSel = L.useColorSel || L.type == RC_REPLACE;
	SelRT_t sel;
	if (bSel) SelSetup(sel, L.selColor, L.tolerance, L.feather);

	float toH = 0, toS = 0, toV = 0;
	ColorrefToHSV(L.color, toH, toS, toV);
	float fromH = 0, fromS = 0, fromV = 0;
	ColorrefToHSV(L.selColor, fromH, fromS, fromV);

	const float opacity = L.opacity / 100.0f;
	const float hueShift = L.hue / 360.0f;
	const float satMul = 1.0f + L.sat / 100.0f;
	const float valAmt = L.val / 100.0f;
	const float amount = L.amount / 100.0f;
	const float bright = L.bright / 100.0f * 0.5f;
	const float cf = (L.contrast >= 0) ? 1.0f / (1.0f - (L.contrast / 100.0f) * 0.99f) : 1.0f + L.contrast / 100.0f;

	// REPLACE: how far the picked "from" color is moved to reach the "to" color
	const float rHue = toH - fromH;
	const float rSat = Clamp01(fromS) < 0.05f ? 1.0f : min(3.0f, toS / max(fromS, 0.05f));
	const float rVal = min(3.0f, toV / max(fromV, 0.05f));

	// only pixels within a brightness range (soft edges 0.04 wide), whatever their color: "the near-black ones", say
	const bool bRange = L.rangeLo > 0 || L.rangeHi < 100;
	const float rLo = L.rangeLo / 100.0f, rHi = L.rangeHi / 100.0f, rEdge = 0.04f;

	// brightness/contrast works on RGB directly; the HSV values are only needed for the other types, a color selection or a range
	const bool bNeedHSV = bSel || bRange || L.type != RC_BRIGHTCON;

	const int n = w * h;

	// "smooth": judge the match on a median-filtered copy: a speck takes the value most of its neighbourhood has, so
	// JPEG noise can't flip pixels in or out of the layer, and unlike a blur no colours are mixed across an edge
	// (a blur turns the border between two colours grey, and a "greys" layer then outlines every edge)
	std::vector<unsigned char> blurred;
	const int rad = (L.smooth > 0 && (bSel || bRange)) ? min(8, L.smooth) : 0;
	if (rad > 0) MedianRGB(p, w, h, rad, blurred);

	for (int i = 0; i < n; i++, p += 4)
	{
		float m = pMask ? pMask[i] / 255.0f : 1.0f;
		if (m <= 0.0f) continue;

		float r = p[0] / 255.0f, g = p[1] / 255.0f, b = p[2] / 255.0f;
		float hh = 0, ss = 0, vv = 0;
		if (bNeedHSV) RGB2HSV(r, g, b, hh, ss, vv);
		float mh = hh, ms = ss, mv = vv;		// what the match is judged on
		if (rad > 0) RGB2HSV(blurred[i * 3] / 255.0f, blurred[i * 3 + 1] / 255.0f, blurred[i * 3 + 2] / 255.0f, mh, ms, mv);

		if (bSel)
		{
			m *= SelWeight(sel, mh, ms, mv);
			if (m <= 0.0f) continue;
		}
		if (bRange)
		{
			if (L.rangeLo > 0 && mv < rLo) m *= Clamp01((mv - (rLo - rEdge)) / rEdge);
			if (L.rangeHi < 100 && mv > rHi) m *= Clamp01(((rHi + rEdge) - mv) / rEdge);
			if (m <= 0.0f) continue;
		}
		m *= opacity;
		if (m <= 0.0f) continue;

		float nr = r, ng = g, nb = b;
		switch (L.type)
		{
			case RC_HSV:
			{
				float nh = hh + hueShift;
				float ns = Clamp01(ss * satMul);
				float nv = valAmt >= 0.0f ? vv + (1.0f - vv) * valAmt : vv * (1.0f + valAmt);
				HSV2RGB(nh, ns, Clamp01(nv), nr, ng, nb);
				break;
			}
			case RC_COLORIZE:
			{
				float nr2, ng2, nb2;
				HSV2RGB(toH, toS, vv, nr2, ng2, nb2);
				nr = r + (nr2 - r) * amount; ng = g + (ng2 - g) * amount; nb = b + (nb2 - b) * amount;
				break;
			}
			case RC_REPLACE:
			{
				float nh = hh + rHue;
				float ns = Clamp01(ss * rSat);
				float nv = Clamp01(vv * rVal);
				HSV2RGB(nh, ns, nv, nr, ng, nb);
				break;
			}
			case RC_BRIGHTCON:
			{
				nr = Clamp01((r - 0.5f) * cf + 0.5f + bright);
				ng = Clamp01((g - 0.5f) * cf + 0.5f + bright);
				nb = Clamp01((b - 0.5f) * cf + 0.5f + bright);
				break;
			}
		}

		p[0] = (unsigned char)(Clamp01(r + (nr - r) * m) * 255.0f + 0.5f);
		p[1] = (unsigned char)(Clamp01(g + (ng - g) * m) * 255.0f + 0.5f);
		p[2] = (unsigned char)(Clamp01(b + (nb - b) * m) * 255.0f + 0.5f);
	}
}

// ---------------------------------------------------------------- picking state

struct PickState_t
{
	bool	armed;
	int		mx, my;
	bool	hit;
	double	bestT;
	int		surfIndex;
	float	u, v;
} g_Pick = { false, 0, 0, false, 0, -1, 0, 0 };

}	// anonymous namespace


// ====================================================================== layer list

int RecolorLayers_Count(void) { return (int)g_Layers.size(); }

RecolorLayer_t *RecolorLayers_Get(int i)
{
	return (i >= 0 && i < (int)g_Layers.size()) ? &g_Layers[i] : NULL;
}

const char *RecolorType_Name(int t)
{
	static const char *names[] = { "Hue / Saturation", "Colorize", "Replace color", "Brightness / Contrast" };
	return (t >= 0 && t < RC_NUMTYPES) ? names[t] : "?";
}

static void InitLayer(RecolorLayer_t &L, int iType)
{
	L.id = g_iNextLayerId++;
	L.visible = true;
	L.type = iType;
	L.opacity = 100;
	L.hue = 0; L.sat = 0; L.val = 0;
	L.color = RGB(200, 40, 40);
	L.amount = 100;
	L.bright = 0; L.contrast = 0;
	L.useColorSel = (iType == RC_REPLACE);
	L.selColor = RGB(128, 128, 128);
	L.tolerance = 35;
	L.feather = 40;
	L.rangeLo = 0; L.rangeHi = 100;
	L.smooth = 0;
	L.maskGen = 1;
}

int RecolorLayers_Add(int iType)
{
	RecolorLayer_t L;
	InitLayer(L, iType);
	char s[64];
	sprintf(s, "%s %d", RecolorType_Name(iType), L.id);
	L.name = s;
	g_Layers.push_back(L);
	return (int)g_Layers.size() - 1;
}

void RecolorLayers_Delete(int i)
{
	if (i < 0 || i >= (int)g_Layers.size()) return;
	DropMasksOf(g_Layers[i].id);
	g_Layers.erase(g_Layers.begin() + i);
}

int RecolorLayers_Move(int i, int d)
{
	int j = i + d;
	if (i < 0 || i >= (int)g_Layers.size() || j < 0 || j >= (int)g_Layers.size()) return i;
	std::swap(g_Layers[i], g_Layers[j]);
	return j;
}

int RecolorLayers_Duplicate(int i)
{
	if (i < 0 || i >= (int)g_Layers.size()) return -1;
	RecolorLayer_t L = g_Layers[i];
	L.id = g_iNextLayerId++;
	L.name += " copy";
	L.maskGen++;
	g_Layers.insert(g_Layers.begin() + i + 1, L);
	return i + 1;
}

void RecolorLayers_Clear(void)
{
	g_Layers.clear();
	g_Masks.clear();
}


// ====================================================================== applying

static bool g_bRecolorSuspended = false;

void Recolor_ApplyToPixels(const char *psTexName, unsigned char *pRGBA, int w, int h)
{
	if (g_bRecolorSuspended || g_Layers.empty() || !psTexName || w <= 0 || h <= 0) return;

	std::string tex = Lower(psTexName);
	for (size_t i = 0; i < g_Layers.size(); i++)
	{
		const RecolorLayer_t &L = g_Layers[i];
		if (!L.visible || L.opacity <= 0 || LayerIsNoOp(L)) continue;
		if (!LayerWorksOn(L, tex)) continue;
		ApplyLayer(L, tex, pRGBA, w, h);
	}
}

// for baking into a pk3's own textures: layers that cover the whole model work on every texture of it, also the ones
// only other skins and part skins use (the live view limits them to what the current skin shows)
void Recolor_ApplyToPixelsAll(const char *psTexName, unsigned char *pRGBA, int w, int h)
{
	if (g_Layers.empty() || !psTexName || w <= 0 || h <= 0) return;
	std::string tex = Lower(psTexName);
	if (IsGfxTexture(tex)) return;
	EnsureMapping();
	for (size_t i = 0; i < g_Layers.size(); i++)
	{
		const RecolorLayer_t &L = g_Layers[i];
		if (!L.visible || L.opacity <= 0 || LayerIsNoOp(L)) continue;
		if (!L.surfaces.empty() && !LayerWorksOn(L, tex)) continue;
		ApplyLayer(L, tex, pRGBA, w, h);
	}
}

const std::vector<RecolorSurface_t> &Recolor_Surfaces(void)
{
	EnsureMapping();
	return g_Surfaces;
}

void Recolor_InvalidateMapping(void)
{
	g_bMappingValid = false;
	g_strMapSig.clear();
}

std::vector<std::string> Recolor_ModelTextures(void)
{
	EnsureMapping();
	std::vector<std::string> v;
	for (size_t i = 0; i < g_Surfaces.size(); i++)
		for (size_t t = 0; t < g_Surfaces[i].textures.size(); t++)
			if (std::find(v.begin(), v.end(), g_Surfaces[i].textures[t]) == v.end())
				v.push_back(g_Surfaces[i].textures[t]);
	return v;
}

bool Recolor_LayerAffects(const RecolorLayer_t &L, const std::string &sTexture)
{
	EnsureMapping();
	return LayerWorksOn(L, Lower(sTexture.c_str()));
}

static std::set<std::string> CurrentlyAffected(void)
{
	std::set<std::string> s;
	std::vector<std::string> tex = Recolor_ModelTextures();
	for (size_t i = 0; i < g_Layers.size(); i++)
	{
		if (!g_Layers[i].visible) continue;
		for (size_t t = 0; t < tex.size(); t++)
			if (LayerWorksOn(g_Layers[i], tex[t])) s.insert(tex[t]);
	}
	return s;
}

void Recolor_Changed(void)
{
	EnsureMapping();

	std::set<std::string> now = CurrentlyAffected();
	std::set<std::string> toUpload(now);
	toUpload.insert(g_LastAffected.begin(), g_LastAffected.end());
	g_LastAffected = now;

	if (ModView_MakeGLCurrent())
	{
		for (std::set<std::string>::iterator it = toUpload.begin(); it != toUpload.end(); ++it)
			Texture_ReuploadByName(it->c_str());
	}

	ModelList_ForceRedraw();
	if (g_pfnRecolorUIRefresh) g_pfnRecolorUIRefresh();
}

// the model drawn with its own textures for a moment (menu pictures of other skins), layers kept as they are
void Recolor_Suspend(bool bSuspend)
{
	if (g_bRecolorSuspended == bSuspend) return;
	g_bRecolorSuspended = bSuspend;
	if (g_LastAffected.empty()) return;
	if (ModView_MakeGLCurrent())
		for (std::set<std::string>::iterator it = g_LastAffected.begin(); it != g_LastAffected.end(); ++it) Texture_ReuploadByName(it->c_str());
	ModelList_ForceRedraw();
}

void Recolor_FrameTick(void)
{
	static int iCounter = 0;
	if ((++iCounter % 15) != 0) return;		// a few times a second is plenty

	if (g_Layers.empty() && !g_bMappingValid) return;

	std::vector<RecolorSurface_t> tmp;
	std::string sig = BuildMapping(tmp);
	if (!g_bMappingValid)
	{
		g_Surfaces = tmp; g_strMapSig = sig; g_bMappingValid = true; MapChanged();
		return;
	}
	if (sig != g_strMapSig)
	{
		// new model, skin change, or textures that finished loading: refresh the layered look
		g_Surfaces = tmp; g_strMapSig = sig; MapChanged();
		if (!g_Layers.empty() || g_pfnRecolorUIRefresh) Recolor_Changed();
	}
}

bool Recolor_GetTexturePixels(const std::string &sTexture, bool bApplyLayers, std::vector<unsigned char> &out, int &iW, int &iH)
{
	byte *pPix = NULL;
	if (!Texture_GetOriginalPixels(sTexture.c_str(), &pPix, &iW, &iH) || !pPix) return false;
	out.assign(pPix, pPix + (size_t)iW * iH * 4);
	if (bApplyLayers) Recolor_ApplyToPixels(sTexture.c_str(), &out[0], iW, iH);
	return true;
}

bool Recolor_GetSurfaceUVs(const std::string &sName, std::vector<float> &uvs)
{
	uvs.clear();
	mdxmHeader_t *hdr = NULL;
	model_t *mod = CurrentModel(&hdr);
	if (!mod) return false;

	std::string want = Lower(sName.c_str());
	for (int i = 0; i < hdr->numSurfaces; i++)
	{
		if (Lower(SurfInfo(hdr, i)->name) != want) continue;
		mdxmSurface_t *s = SurfaceData(mod, i);
		if (!s) return false;
		int *tris = (int *)((byte *)s + s->ofsTriangles);
		mdxmVertex_t *v = (mdxmVertex_t *)((byte *)s + s->ofsVerts);
		mdxmVertexTexCoord_t *tc = (mdxmVertexTexCoord_t *)&v[s->numVerts];
		for (int t = 0; t < s->numTriangles * 3; t++)
		{
			uvs.push_back(tc[tris[t]].texCoords[0]);
			uvs.push_back(tc[tris[t]].texCoords[1]);
		}
		return true;
	}
	return false;
}

bool Recolor_BuildLayerMask(const RecolorLayer_t &L, const std::string &tex, int w, int h, std::vector<unsigned char> &mask)
{
	mask.assign((size_t)w * h, 0);

	mdxmHeader_t *hdr = NULL;
	model_t *mod = CurrentModel(&hdr);
	if (!mod) return false;

	for (size_t k = 0; k < g_Surfaces.size(); k++)
	{
		const RecolorSurface_t &rs = g_Surfaces[k];
		if (!L.surfaces.count(rs.name) || !SurfaceUsesTexture(rs, tex)) continue;

		mdxmSurface_t *s = SurfaceData(mod, rs.index);
		if (!s) continue;
		int *tris = (int *)((byte *)s + s->ofsTriangles);
		mdxmVertex_t *v = (mdxmVertex_t *)((byte *)s + s->ofsVerts);
		mdxmVertexTexCoord_t *tc = (mdxmVertexTexCoord_t *)&v[s->numVerts];
		for (int t = 0; t < s->numTriangles; t++)
			RasterTri(mask, w, h, tc[tris[t*3+0]].texCoords, tc[tris[t*3+1]].texCoords, tc[tris[t*3+2]].texCoords);
	}
	Dilate(mask, w, h);
	return true;
}


// ====================================================================== picking

void Recolor_PickRequest(int x, int y)
{
	g_Pick.armed = true;
	g_Pick.mx = x; g_Pick.my = y;
	g_Pick.hit = false;
	g_Pick.bestT = 1e30;
	g_Pick.surfIndex = -1;
}

bool Recolor_PickIsArmed(void) { return g_Pick.armed; }

void Recolor_PickTestSurface(int iSurface, int iBaseVertex, int iNumVerts, int iBaseIndex, int iNumIndexes)
{
	if (!g_Pick.armed) return;

	double mv[16], pr[16];
	int vp[4];
	glGetDoublev(GL_MODELVIEW_MATRIX, mv);
	glGetDoublev(GL_PROJECTION_MATRIX, pr);
	glGetIntegerv(GL_VIEWPORT, vp);

	double wy = (double)(vp[3] - 1 - g_Pick.my);
	double ox, oy, oz, fx, fy, fz;
	if (gluUnProject((double)g_Pick.mx, wy, 0.0, mv, pr, vp, &ox, &oy, &oz) != GL_TRUE) return;
	if (gluUnProject((double)g_Pick.mx, wy, 1.0, mv, pr, vp, &fx, &fy, &fz) != GL_TRUE) return;

	double dx = fx - ox, dy = fy - oy, dz = fz - oz;

	for (int t = 0; t + 2 < iNumIndexes; t += 3)
	{
		int i0 = tess.indexes[iBaseIndex + t], i1 = tess.indexes[iBaseIndex + t + 1], i2 = tess.indexes[iBaseIndex + t + 2];
		const float *a = tess.xyz[i0], *b = tess.xyz[i1], *c = tess.xyz[i2];

		double e1x = b[0]-a[0], e1y = b[1]-a[1], e1z = b[2]-a[2];
		double e2x = c[0]-a[0], e2y = c[1]-a[1], e2z = c[2]-a[2];
		double px = dy*e2z - dz*e2y, py = dz*e2x - dx*e2z, pz = dx*e2y - dy*e2x;
		double det = e1x*px + e1y*py + e1z*pz;
		if (fabs(det) < 1e-12) continue;
		double inv = 1.0 / det;
		double tx = ox - a[0], ty = oy - a[1], tz = oz - a[2];
		double bu = (tx*px + ty*py + tz*pz) * inv;
		if (bu < 0.0 || bu > 1.0) continue;
		double qx = ty*e1z - tz*e1y, qy = tz*e1x - tx*e1z, qz = tx*e1y - ty*e1x;
		double bv = (dx*qx + dy*qy + dz*qz) * inv;
		if (bv < 0.0 || bu + bv > 1.0) continue;
		double tt = (e2x*qx + e2y*qy + e2z*qz) * inv;
		if (tt < 0.0 || tt >= g_Pick.bestT) continue;

		g_Pick.bestT = tt;
		g_Pick.hit = true;
		g_Pick.surfIndex = iSurface;
		double w0 = 1.0 - bu - bv;
		g_Pick.u = (float)(w0 * tess.texCoords[i0][0][0] + bu * tess.texCoords[i1][0][0] + bv * tess.texCoords[i2][0][0]);
		g_Pick.v = (float)(w0 * tess.texCoords[i0][0][1] + bu * tess.texCoords[i1][0][1] + bv * tess.texCoords[i2][0][1]);
	}
}

bool Recolor_PickTake(RecolorPick_t &out)
{
	g_Pick.armed = false;
	out.hit = g_Pick.hit;
	if (!g_Pick.hit) return false;

	EnsureMapping();
	out.surfIndex = g_Pick.surfIndex;
	out.u = g_Pick.u; out.v = g_Pick.v;
	out.surfName.clear(); out.texture.clear();
	out.color = 0;

	for (size_t i = 0; i < g_Surfaces.size(); i++)
	{
		if (g_Surfaces[i].index != g_Pick.surfIndex) continue;
		out.surfName = g_Surfaces[i].name;
		if (!g_Surfaces[i].textures.empty()) out.texture = g_Surfaces[i].textures[0];
		break;
	}

	if (!out.texture.empty())
	{
		byte *pPix; int w, h;
		if (Texture_GetOriginalPixels(out.texture.c_str(), &pPix, &w, &h))
		{
			float fu = out.u - floorf(out.u), fv = out.v - floorf(out.v);
			int x = min(w - 1, (int)(fu * w)), y = min(h - 1, (int)(fv * h));
			const byte *p = pPix + ((size_t)y * w + x) * 4;
			out.color = RGB(p[0], p[1], p[2]);
		}
	}
	return true;
}


void Recolor_PickDone(void)
{
	RecolorPick_t p;
	p.hit = false;
	Recolor_PickTake(p);
	if (g_pfnRecolorPickResult) g_pfnRecolorPickResult(p);
}


// ====================================================================== save / load

std::string Recolor_LayersText(void)
{
	std::string o = "MVRECOLOR 1\n";
	for (size_t i = 0; i < g_Layers.size(); i++)
	{
		const RecolorLayer_t &L = g_Layers[i];
		std::string name = L.name;
		for (size_t k = 0; k < name.size(); k++) if (name[k] == '\r' || name[k] == '\n') name[k] = ' ';	// one line per value
		char b[512];
		sprintf(b, " visible=%d\n type=%d\n opacity=%d\n hue=%d\n sat=%d\n val=%d\n color=%u\n amount=%d\n"
				   " bright=%d\n contrast=%d\n usecolorsel=%d\n selcolor=%u\n tolerance=%d\n feather=%d\n",
				L.visible ? 1 : 0, L.type, L.opacity, L.hue, L.sat, L.val, L.color, L.amount,
				L.bright, L.contrast, L.useColorSel ? 1 : 0, L.selColor, L.tolerance, L.feather);
		o += "layer\n name=" + name + "\n" + b;
		if (L.rangeLo > 0 || L.rangeHi < 100) { sprintf(b, " rangelo=%d\n rangehi=%d\n", L.rangeLo, L.rangeHi); o += b; }	// only when used: older files stay the same
		if (L.smooth > 0) { sprintf(b, " smooth=%d\n", L.smooth); o += b; }
		o += " surfaces=";
		bool bFirst = true;
		for (std::set<std::string>::const_iterator it = L.surfaces.begin(); it != L.surfaces.end(); ++it)
		{
			if (!bFirst) o += ",";
			o += *it;
			bFirst = false;
		}
		o += "\nend\n";
	}
	return o;
}

// the layers as they were last saved / loaded / exported, to tell whether there is unsaved work
static std::string g_strCleanLayers;

void Recolor_MarkClean(void)
{
	g_strCleanLayers = Recolor_LayersText();
}

bool Recolor_IsDirty(void)
{
	if (g_Layers.empty()) return false;		// nothing that could be lost
	return Recolor_LayersText() != g_strCleanLayers;
}

bool Recolor_SaveLayers(const char *psPath)
{
	std::string t = Recolor_LayersText(), o;
	for (size_t i = 0; i < t.size(); i++) { if (t[i] == '\n') o += '\r'; o += t[i]; }
	return File_WriteSafe(psPath, o.data(), o.size());
}

int Recolor_MapVersion(void)
{
	return g_iMapVersion;
}

// a whole line, however long it is (the list of surfaces of a layer can be thousands of characters)
static bool ReadLine(FILE *f, std::string &line)
{
	char b[1024];
	line.clear();
	while (fgets(b, sizeof(b), f)) { line += b; if (line[line.size() - 1] == '\n') break; }
	return !line.empty();
}

bool Recolor_LoadLayers(const char *psPath)
{
	FILE *f = fopen(psPath, "rt");
	if (!f) return false;

	std::string text;
	if (!ReadLine(f, text) || text.compare(0, 9, "MVRECOLOR")) { fclose(f); return false; }

	std::vector<RecolorLayer_t> loaded;
	RecolorLayer_t L;
	bool bIn = false;
	while (ReadLine(f, text))
	{
		char *line = &text[0];
		size_t n = strlen(line);
		while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
		char *s = line;
		while (*s == ' ') s++;

		if (!strcmp(s, "layer")) { InitLayer(L, RC_HSV); L.surfaces.clear(); bIn = true; continue; }
		if (!strcmp(s, "end"))
		{
			if (bIn)
			{
				// values from a hand-edited or damaged file stay inside what the sliders allow (contrast > 100 would divide by zero)
				L.opacity = max(0, min(100, L.opacity));		L.hue = max(-180, min(180, L.hue));
				L.sat = max(-100, min(100, L.sat));				L.val = max(-100, min(100, L.val));
				L.amount = max(0, min(100, L.amount));			L.bright = max(-100, min(100, L.bright));
				L.contrast = max(-100, min(100, L.contrast));	L.tolerance = max(0, min(100, L.tolerance));
				L.feather = max(0, min(100, L.feather));
				L.rangeLo = max(0, min(100, L.rangeLo));		L.rangeHi = max(L.rangeLo, min(100, L.rangeHi));
				L.smooth = max(0, min(8, L.smooth));
				loaded.push_back(L);
			}
			bIn = false; continue;
		}
		if (!bIn) continue;

		char *eq = strchr(s, '=');
		if (!eq) continue;
		*eq = 0; const char *k = s, *v = eq + 1;
		if (!strcmp(k, "name")) L.name = v;
		else if (!strcmp(k, "visible")) L.visible = atoi(v) != 0;
		else if (!strcmp(k, "type")) L.type = max(0, min(RC_NUMTYPES - 1, atoi(v)));
		else if (!strcmp(k, "opacity")) L.opacity = atoi(v);
		else if (!strcmp(k, "hue")) L.hue = atoi(v);
		else if (!strcmp(k, "sat")) L.sat = atoi(v);
		else if (!strcmp(k, "val")) L.val = atoi(v);
		else if (!strcmp(k, "color")) L.color = (unsigned)strtoul(v, NULL, 10);
		else if (!strcmp(k, "amount")) L.amount = atoi(v);
		else if (!strcmp(k, "bright")) L.bright = atoi(v);
		else if (!strcmp(k, "contrast")) L.contrast = atoi(v);
		else if (!strcmp(k, "usecolorsel")) L.useColorSel = atoi(v) != 0;
		else if (!strcmp(k, "selcolor")) L.selColor = (unsigned)strtoul(v, NULL, 10);
		else if (!strcmp(k, "tolerance")) L.tolerance = atoi(v);
		else if (!strcmp(k, "feather")) L.feather = atoi(v);
		else if (!strcmp(k, "rangelo")) L.rangeLo = atoi(v);
		else if (!strcmp(k, "rangehi")) L.rangeHi = atoi(v);
		else if (!strcmp(k, "smooth")) L.smooth = atoi(v);
		else if (!strcmp(k, "surfaces"))
		{
			std::string all(v), cur;
			for (size_t i = 0; i <= all.size(); i++)
			{
				if (i == all.size() || all[i] == ',') { if (!cur.empty()) L.surfaces.insert(Lower(cur.c_str())); cur.clear(); }
				else cur += all[i];
			}
		}
	}
	fclose(f);

	RecolorLayers_Clear();
	g_Layers = loaded;
	return true;
}
