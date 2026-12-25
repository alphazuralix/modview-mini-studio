// Filename:-	animedit.h
//
// Animation editor: changes the pose of single bones in one animation of the model on screen, with keys at chosen frames and
// smooth movement between them, and saves the result as a skeleton of that character's own.
//
#ifndef ANIMEDIT_H
#define ANIMEDIT_H

#include <string>

class CWnd;

void AnimEdit_Show(CWnd *pParent);
bool AnimEdit_IsDirty(void);												// keys that are neither in the game nor in a file
bool AnimEdit_GetWork(std::string &text, std::string &modelPath);			// false if nothing is unsaved
bool AnimEdit_SaveNow(void);												// asks for a file; false if cancelled or failed
bool AnimEdit_RestoreWork(const std::string &text);							// opens the editor with these keys, marked unsaved
// r_glm.cpp, after a bone's movement was read from the skeleton file: adds the edits being made (cheap when there are none)
void AnimEdit_Bone(const void *pMDXAHeader, int iBone, int iFrame, float mat[3][4]);

#endif
