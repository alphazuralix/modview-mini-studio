// Filename:-	shaderfix.h
//
// Shader fixes (shaderfix.cpp): shader recipes learned from a good .shader file, applied to models on the same mesh.
//
#ifndef SHADERFIX_H
#define SHADERFIX_H

#include <string>
#include <functional>

void	ShaderFix_Show(CWnd *pParent);		// Studio > Shader fixes
// for exports: the fix's { } block for texture texNoExt of the model on screen, written for shaderName (false: no fix covers it)
bool	ShaderFix_BlockFor(const std::string &texNoExt, const std::string &shaderName, std::string &block);
// adds/updates shaders in GameData/base/zzz_ministudio_shaderfixes.pk3 (get(k, name, block) gives the k-th one)
bool	ShaderFix_WriteAddon(size_t count, const std::function<void(size_t, std::string &, std::string &)> &get, int &added, int &replaced, std::string &err);

#endif
