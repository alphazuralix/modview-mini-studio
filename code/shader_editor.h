// Filename:-	shader_editor.h
//
// The shader maker / editor window (Skins menu).
//

#ifndef SHADER_EDITOR_H
#define SHADER_EDITOR_H

#include <string>
#include <vector>

void ShaderEditor_Show(void);
void ShaderEditor_Shutdown(void);

// unsaved work (for the close warning and the auto-save)
bool ShaderEditor_IsDirty(void);
std::string ShaderEditor_Text(void);
bool ShaderEditor_SaveNow(void);						// runs the editor's Save; false if cancelled or failed
bool ShaderEditor_RestoreText(const std::string &text);	// opens the editor with this text, marked unsaved

// Text the shader editor currently holds, if it defines any shader: the file name to use under shaders/, the text, and
// the names of the shaders in it. The skin editor adds this to a saved skin when the skin uses one of those shaders.
bool ShaderEditor_GetFile(std::string &fileName, std::string &text, std::vector<std::string> &names);

#endif	// #ifndef SHADER_EDITOR_H
