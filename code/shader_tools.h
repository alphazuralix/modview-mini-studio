// Filename:-	shader_tools.h
//
// Shader check & tidy-up and copying shaders between pk3s (shader_tools.cpp)
//
#ifndef SHADER_TOOLS_H
#define SHADER_TOOLS_H

#include <string>
#include <vector>
#include <functional>

struct ShaderCheck_t
{
	std::string text;						// the tidy version
	std::vector<std::string> fixed;			// what was repaired
	std::vector<std::string> flagged;		// what needs a look (not changed)
	std::vector<std::string> names;			// shaders in the tidy version
};

// imageExists("path/without/extension", lower case): can the game find that image?
ShaderCheck_t	Shader_Check(const std::string &src, const std::function<bool(const std::string &)> &imageExists);

std::vector<std::string> Shader_ImagesIn(const std::string &block);	// images a shader's { } text uses (map / clampMap / animMap)
bool	ShaderTools_TidyText(CWnd *pParent, std::string &text);	// review + tidy a text; true = text replaced
void	ShaderTools_CheckPk3(CWnd *pParent);						// Studio > Check and tidy the shaders of a pk3
void	ShaderTools_CopyShaders(CWnd *pParent);						// Studio > Copy shaders from another pk3

#endif
