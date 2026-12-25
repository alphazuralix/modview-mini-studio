// Filename:-	modelcheck.h
//
// Is this .glm / .gla / .md3 safe to load? NULL = yes, else what is wrong with it.
//
#ifndef MODELCHECK_H
#define MODELCHECK_H

const char *Glm_Problem(unsigned char *pData, int iLen);
const char *Gla_Problem(unsigned char *pData, int iLen);
const char *Md3_Problem(unsigned char *pData, int iLen);

#endif
