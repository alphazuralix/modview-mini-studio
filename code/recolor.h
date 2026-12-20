// Filename:-	recolor.h
//
// Non-destructive texture recoloring for the loaded model: a stack of adjustment layers (hue/saturation,
// colorize, replace-color, brightness/contrast), each limited to chosen surfaces and/or a color range.
// The original texture pixels are never touched; the layers are applied on the way into OpenGL, so
// ticking a layer on or off changes the model on screen immediately.
//

#ifndef RECOLOR_H
#define RECOLOR_H

#include <string>
#include <vector>
#include <set>

enum
{
	RC_HSV = 0,		// hue / saturation / brightness shift
	RC_COLORIZE,	// flat tint, keeps the original shading
	RC_REPLACE,		// swap one color (with tolerance) for another
	RC_BRIGHTCON,	// brightness / contrast
	RC_NUMTYPES
};

struct RecolorLayer_t
{
	int			id;
	std::string	name;
	bool		visible;
	int			type;			// RC_xxx
	int			opacity;		// 0..100

	int			hue;			// -180..180	(RC_HSV)
	int			sat;			// -100..100	(RC_HSV)
	int			val;			// -100..100	(RC_HSV)

	unsigned	color;			// RGB as 0x00BBGGRR (COLORREF): tint for RC_COLORIZE, "to" color for RC_REPLACE
	int			amount;			// 0..100, strength of RC_COLORIZE

	int			bright;			// -100..100	(RC_BRIGHTCON)
	int			contrast;		// -100..100	(RC_BRIGHTCON)

	bool		useColorSel;	// limit to pixels near selColor (always on for RC_REPLACE)
	unsigned	selColor;		// COLORREF
	int			tolerance;		// 0..100
	int			feather;		// 0..100
	int			rangeLo, rangeHi;	// 0..100: only pixels whose brightness is in this range (soft edges); 0..100 = all
	int			smooth;			// 0..8: the color/brightness match is judged on a copy blurred by this many pixels (no speckles from noise)

	std::set<std::string>	surfaces;	// lowercase surface names; empty = the whole model
	int			maskGen;		// bumped whenever surfaces change so cached masks get rebuilt
};

struct RecolorSurface_t
{
	int							index;
	std::string					name;		// lowercase
	std::string					shader;		// effective shader / skin entry for the current skin
	std::vector<std::string>	textures;	// texture names (lowercase, no extension) this surface samples
};

struct RecolorPick_t
{
	bool		hit;
	int			surfIndex;
	std::string	surfName;
	std::string	texture;
	float		u, v;
	unsigned	color;		// original texel under the click, COLORREF
};

// ---- layer list
int					RecolorLayers_Count(void);
RecolorLayer_t*		RecolorLayers_Get(int iIndex);
int					RecolorLayers_Add(int iType);
void				RecolorLayers_Delete(int iIndex);
int					RecolorLayers_Move(int iIndex, int iDelta);		// returns the new index
int					RecolorLayers_Duplicate(int iIndex);
void				RecolorLayers_Clear(void);
const char*			RecolorType_Name(int iType);

// ---- telling the model about edits
// Call after changing anything about a layer (or the layer list). Re-uploads the textures involved and redraws.
void				Recolor_Changed(void);
// Called once per frame from the renderer: notices skin / model changes and refreshes. Cheap when idle.
void				Recolor_FrameTick(void);
void				Recolor_Suspend(bool bSuspend);	// true: draw the original textures (layers kept), false: back to the recolor
// the UI hooks this so the panel and flat view can refresh after a change
extern void			(*g_pfnRecolorUIRefresh)(void);

// ---- used by the texture uploader
void				Recolor_ApplyToPixels(const char *psTexName, unsigned char *pRGBA, int iWidth, int iHeight);

// ---- model information
const std::vector<RecolorSurface_t>&	Recolor_Surfaces(void);
void				Recolor_InvalidateMapping(void);
std::vector<std::string>				Recolor_ModelTextures(void);	// every texture the current model uses
bool				Recolor_LayerAffects(const RecolorLayer_t &L, const std::string &sTexture);
// pixels of a texture after the layers (bApplyLayers) or the untouched original
void				Recolor_ApplyToPixelsAll(const char *psTexName, unsigned char *pRGBA, int w, int h);	// baking: whole-model layers on any texture
bool				Recolor_GetTexturePixels(const std::string &sTexture, bool bApplyLayers, std::vector<unsigned char> &out, int &iW, int &iH);
// UV triangle corners (u,v pairs, 3 per triangle) for one surface, for drawing outlines in the flat view
bool				Recolor_GetSurfaceUVs(const std::string &sSurfaceName, std::vector<float> &uvs);
// white = this texel is part of the layer's surface selection
bool				Recolor_BuildLayerMask(const RecolorLayer_t &L, const std::string &sTexture, int iW, int iH, std::vector<unsigned char> &mask);

// ---- clicking on the model
void				Recolor_PickRequest(int iClientX, int iClientY);
bool				Recolor_PickIsArmed(void);
void				Recolor_PickTestSurface(int iSurfaceIndex, int iBaseVertex, int iNumVerts, int iBaseIndex, int iNumIndexes);
bool				Recolor_PickTake(RecolorPick_t &out);
extern bool			g_bRecolorPickMode;
extern void			(*g_pfnRecolorPickResult)(const RecolorPick_t &pick);	// UI hook
void				Recolor_PickDone(void);		// view calls this after the redraw that did the picking		// when true, a left click on the model picks instead of rotating

// ---- files
bool				Recolor_SaveLayers(const char *psPath);
std::string			Recolor_LayersText(void);			// what Recolor_SaveLayers writes
int					Recolor_MapVersion(void);			// changes whenever the model / skin mapping does
bool				Recolor_LoadLayers(const char *psPath);
#include "edit_common.h"
// the files of a recolor as a new skin (see recolor_export.cpp); psSkinBase "model_<x>" (default: model_<suffix>)
// an effect the export adds over the recolored parts (in game only): fire rising over the body, or an electric aura
enum { RECOLOR_FX_NONE = 0, RECOLOR_FX_FIRE, RECOLOR_FX_ELECTRIC, RECOLOR_FX_COUNT };
struct RecolorFx_t
{
	int				type = RECOLOR_FX_NONE;
	unsigned char	c1[3] = { 255, 100, 15 };	// fire: the flames and the outline; electric: outline and one set of bolts
	unsigned char	c2[3] = { 255, 215, 90 };	// fire: the hot cores; electric: the second outline and bolts
};
void				RecolorFx_Defaults(int type, RecolorFx_t &fx);	// the colours each effect starts with
bool				Recolor_BuildFiles(const char *psSuffix, const char *psSkinBase, const std::string *pIconJpg, bool bLayers, FileBundle_t &files, std::string &strReport, bool bMetallic = false, const RecolorFx_t *pFx = NULL);	// bMetallic: chrome + shine shaders on the recolored parts
std::string			Recolor_ModelFolder(void);		// eg "models/players/kyle"

// ---- unsaved work: the layers differ from what was last saved, loaded or exported
bool				Recolor_IsDirty(void);
void				Recolor_MarkClean(void);

#endif	// #ifndef RECOLOR_H
