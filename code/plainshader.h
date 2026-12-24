// Filename:-	plainshader.h
//
// Plain-words shaders: turns lines such as "glow around the body, blue, pulsing" into real shader text.
// Nothing in here depends on the rest of the program, so it can be tested on its own.
//
#ifndef PLAINSHADER_H
#define PLAINSHADER_H

#include <string>
#include <vector>

struct PlainShader_t
{
	std::string					text;		// the shader ("" if nothing usable was written)
	std::vector<std::string>	did;		// what was understood, one line per effect
	std::vector<std::string>	notes;		// words that were guessed, skipped, or don't fit together
	bool	bRim = false, bBolts = false;	// which made pictures the shader needs (see below)
	struct Fire_t { std::string path; unsigned char c1[3], c2[3]; };
	std::vector<Fire_t>			fires;
};

// name: the shader's name; base: the texture it is for; fxFolder: folder the made pictures go in (no slash at the end).
// "name ..." and "texture ..." lines in the words win over name and base.
PlainShader_t PlainShader_Translate(const std::string &words, const std::string &name, const std::string &base, const std::string &fxFolder);

const char *PlainShader_Help(void);			// the words it knows, with examples

#endif
