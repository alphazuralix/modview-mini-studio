// Filename:-	animkeys.h
//
// Animation editor, the part without windows: keys per bone, the movement between them, and writing them into a skeleton
// file. Nothing in here depends on the rest of the program.
//
#ifndef ANIMKEYS_H
#define ANIMKEYS_H

#include <string>
#include <vector>
#include <map>

struct AnimKey_t { float v[6]; };									// turn about the side / front / upright axis (degrees), move along them
typedef std::map<int, AnimKey_t> AnimTrack_t;						// frame inside the animation -> key
struct AnimSeqEdit_t { std::string name; int first, count; bool loop; std::map<std::string, AnimTrack_t> bones; };	// bone name (lower case)
typedef std::vector<AnimSeqEdit_t> AnimEdits_t;

// the edit of a bone at a frame of the animation; false = nothing to change there
bool AnimKeys_At(const AnimSeqEdit_t &s, const AnimTrack_t &t, int frame, AnimKey_t &out);
// adds an edit to a bone's own movement; pivot = where the joint sits in the skeleton's rest pose
void AnimKeys_Apply(const AnimKey_t &k, const float pivot[3], float mat[3][4]);
// a copy of the skeleton with the edits in it, called newName (game path without extension)
bool AnimKeys_Bake(const std::string &gla, const AnimEdits_t &edits, const std::string &newName, std::string &out, int &changed, std::string &err);

std::string AnimKeys_ToText(const AnimEdits_t &edits, const std::string &model);
bool AnimKeys_FromText(const std::string &text, AnimEdits_t &edits);

#endif
