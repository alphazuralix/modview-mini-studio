// Filename:-	edit_common.h
//
// Small helpers shared by the skin editor and the shader editor: a pick-from-a-list box, saving a set of files into a new
// pk3 or as loose files, and rendering a menu icon of the model that is on screen.
//

#ifndef EDIT_COMMON_H
#define EDIT_COMMON_H

#include <string>
#include <vector>
#include <utility>

// (game-relative path, file contents)
typedef std::vector< std::pair<std::string, std::string> > FileBundle_t;

// "Pick one" box with a filter field. psFilter pre-fills the filter. Returns false on Cancel.
bool PickFromList(CWnd *pParent, const char *psTitle, const std::vector<std::string> &items, const char *psFilter, std::string &out);

// Writes the files, after asking whether they go into a new pk3 (a save box, default name psDefaultPk3Name in the base
// folder) or loose into the base folder. Never silently replaces something: it asks before overwriting.
// Returns true if the files were written; report says what happened.
bool Bundle_Save(CWnd *pParent, const char *psDefaultPk3Name, const FileBundle_t &files, std::string &report);

// For a bundle holding .skin files: adds what those skins need from the mod itself, so the pk3 works on its own: the
// model, the images and .shader files the skins use, and a menu picture per skin (borrowed from icon_default.tga if the
// skin has none). Never adds files that come with the game (assets*.pk3). Returns how many files were added.
int  Bundle_CompleteForSkins(FileBundle_t &files, std::string &strSummary, size_t &uBytes);

// Zip writer / TGA writer from recolor_export.cpp
bool        Zip_WriteFiles(const char *psPath, const FileBundle_t &files, std::string &err);

// Is it all right to write a new pk3 at psPath? No for the game's own archives and for a pk3 ModView is reading from
// right now (that would destroy the mod the model came from). strWhy says why not.
// identifies the model on screen; changes when another model is opened (model handles get reused, so the handle alone
// can't tell). "" when no model is loaded.
std::string Edit_ModelKey(void);

bool        Pk3Target_IsAllowed(const char *psPath, std::string &strWhy);
// after a pk3 was written: if it landed in the game folder that is being read, index it so ModView sees it at once
void        Pk3Target_Written(const char *psPath);
std::string Tga_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h);

// Renders the model as currently shown (current camera, animation and skin) into a square picture with a transparent
// background and returns it as a TGA, which is what the game's character menu icons are.
bool Icon_RenderTGA(int iSize, std::string &tga);
bool Icon_RenderJPG(int iSize, std::string &jpg);	// the same picture as icon_<skin>.jpg, on black (what the game's own icons are)
std::string Jpg_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h, int iQuality = 92);
std::string Png_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h);
// decodes a jpg with Windows instead of our own old library (progressive ones). *pic is malloc'ed RGBA, NULL on failure
bool GdiPlus_Ready(void);		// starts GDI+ the first time
bool Jpg_DecodeWindows(const unsigned char *data, int len, unsigned char **pic, int *width, int *height);

// the model's folder ("models/players/kyle") and name ("kyle"), lower case, from the primary model
std::string Edit_ModelFolder(void);
std::string Edit_ModelName(void);

// "letters, digits and underscore only" version of what the user typed
std::string Edit_CleanName(const char *ps);
// the game folder being read ("D:/.../GameData/base/", forward slashes, trailing slash)
std::string Edit_BaseFolder(void);

// ---- writing changed files back into the game (export_dlg.cpp)
enum { PK3OUT_VERSION, PK3OUT_SAMEPK3, PK3OUT_ADDON };
// asks how to save (new _v# version / into the pk3 with a backup / separate add-on pk3); source "" = only the add-on way
bool Pk3Out_Choose(CWnd *pParent, const char *psTitle, const char *psWhat, const std::string &source, const std::string &defaultAddon, int &mode, std::string &addonPath);
bool Pk3Out_Save(const std::string &source, const FileBundle_t &files, int mode, const std::string &addonPath, std::string &report);
std::string Pk3Out_ModelSource(void);		// the mod pk3 the model on screen comes from ("" for loose files / the game's archives)

// ---- menu pictures: the game's character menu lists a model_<x>.skin only when icon_<x>.jpg/.tga/.png sits next to it.
// Every pk3 Mini-Studio writes (Zip_WriteFiles) gets a picture for each model_ skin in it that has none, rendered in that
// skin, unless turned off in Settings > Saving or for one save with a MenuIconsOff in scope.
bool        MenuIcons_Enabled(void);
void        MenuIcons_SetEnabled(bool bOn);
int         MenuIcons_AddMissing(FileBundle_t &files);	// adds the pictures, returns how many
bool        MenuIcons_RenderSkin(const std::string &skin, std::string &jpg);	// one skin's picture ("default"), the view put back after
std::string MenuIcons_LastReport(void);					// what the last write added or couldn't add ("" = nothing to say)
struct MenuIconsOff { MenuIconsOff(); ~MenuIconsOff(); };

#endif	// #ifndef EDIT_COMMON_H
