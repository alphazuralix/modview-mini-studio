// Filename:-	animedit.h
//
// Animation editor: changes the pose of single bones in one animation of the model on screen, with keys at chosen frames and
// smooth movement between them, and saves the result as a skeleton of that character's own.
//
#ifndef ANIMEDIT_H
#define ANIMEDIT_H

class CWnd;

void AnimEdit_Show(CWnd *pParent);
// r_glm.cpp, after a bone's movement was read from the skeleton file: adds the edits being made (cheap when there are none)
void AnimEdit_Bone(const void *pMDXAHeader, int iBone, int iFrame, float mat[3][4]);

#endif
