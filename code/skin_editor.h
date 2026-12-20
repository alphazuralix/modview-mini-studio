// Filename:-	skin_editor.h
//
// The skin editor / optimizer window (Skins menu).
//

#ifndef SKIN_EDITOR_H
#define SKIN_EDITOR_H

#include <string>
#include <vector>

void SkinEditor_Show(void);
void SkinEditor_Shutdown(void);

// the shader editor uses this to try a shader on some surfaces of the skin being edited (opens the skin editor if needed)
void SkinEditor_AssignShader(const std::vector<std::string> &surfaces, const std::string &shaderName);

// unsaved work (for the close warning and the auto-save)
bool SkinEditor_IsDirty(void);
bool SkinEditor_GetWork(std::string &file, std::string &text);			// the skin file name and its lines, if changed
bool SkinEditor_SaveNow(void);												// runs the editor's Save; false if cancelled or failed
bool SkinEditor_RestoreWork(const std::string &file, const std::string &text);	// opens the editor with these lines, marked unsaved

// names of the model's surfaces, lower case, in model order
std::vector<std::string> SkinEditor_ModelSurfaces(void);

#endif	// #ifndef SKIN_EDITOR_H
