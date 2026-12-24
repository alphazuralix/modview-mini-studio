// Filename:-	wingclip.h
//
// Wing Clipper, the part without windows: reads a wing model (.obj, .glm, .md3), sets it on the back of a player model that
// uses the game's humanoid skeleton, and gives that model its own copy of the skeleton with wing joints that beat.
// Nothing in here depends on the rest of the program.
//
#ifndef WINGCLIP_H
#define WINGCLIP_H

#include <string>
#include <vector>

struct WingPart_t
{
	std::string			name;			// surface / material name
	std::string			texture;		// what the file says it wears ("" = nothing)
	bool				use = true;
	std::vector<float>	xyz, uv;		// 3 and 2 per vertex
	std::vector<int>	tri;			// 3 per triangle
};

struct WingOpts_t
{
	bool	yUp = false;				// the file has Y up (.obj from Blender and most tools)
	bool	mirror = false;				// the file holds one wing: make the other
	bool	flip = false;				// front to back
	float	turn = 0;					// degrees about the upright axis, before anything else
	float	size = 1;					// 1 = about 58 units to each side
	float	height = 0, depth = 0, gap = 0;	// game units
	float	lean = 0;					// degrees, top backwards
	float	sweep = 0;					// degrees, tips backwards
	bool	flap = true;
	float	beats = 1.2f;				// per second
	float	upDown = 1, foreAft = 1;	// 1 = the usual stroke
	float	soft = 1;					// how much the tips trail and bend
};

struct WingResult_t
{
	std::string					glm, gla;
	std::vector<std::string>	surfaces;	// name of each new surface...
	std::vector<int>			part;		// ...and the part it came from (index into the parts); -1 = the hidden end piece
	int							tris = 0, verts = 0;
};

typedef bool (*WingReadFile_t)(const std::string &path, std::string &out);

// ext = ".obj", ".glm", ".md3"; readBeside opens files the model names (an .mtl), given relative to it. Parts that share a
// material are one part. err says what is wrong with the file.
bool Wing_Load(const std::string &ext, const std::string &data, const std::string &folder, WingReadFile_t read, std::vector<WingPart_t> &parts, std::string &err);

// newModel "models/players/<x>/model.glm", newGla "models/players/_humanoid/<y>" (no extension)
bool Wing_Build(const std::string &glm, const std::string &gla, const std::string &animCfg, const std::vector<WingPart_t> &parts, const WingOpts_t &o,
				const std::string &newModel, const std::string &newGla, WingResult_t &out, std::string &err);

// ---- the skeleton file, shared with the animation editor
struct GlaBone_t { std::string name; int parent; float base[12]; };
bool Gla_Bones(const std::string &gla, std::vector<GlaBone_t> &bones, int &numFrames);
void Gla_Compress(const float m[3][4], unsigned char out[14]);			// a bone transform as the file stores it

#endif
