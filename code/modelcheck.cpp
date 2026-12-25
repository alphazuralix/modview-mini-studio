// Filename:-	modelcheck.cpp
//
// Looks a .glm, .gla or .md3 over before the loader and the renderer walk through it. Both follow the offsets and counts in
// the file without looking, so a damaged or cut-short file (a broken download, a bad export) used to end the program.
//
// Glm_Problem / Gla_Problem / Md3_Problem return NULL if the file can be used, else what is wrong with it in plain words. Small
// things that don't change the model (a wrong back pointer, a text without an end) are put right in memory.
//
#include "stdafx.h"
#include "includes.h"
#include "mdx_format.h"
#include "glm_code.h"
#include "md3_format.h"
#include "modelcheck.h"
#include <vector>

namespace {

typedef long long i64;
bool Fits(i64 ofs, i64 bytes, i64 total) { return ofs >= 0 && bytes >= 0 && ofs + bytes <= total; }

const char *CUT = "the file is cut short", *BAD = "the file is damaged";

// children / parents of a tree: every index in range and no part inside itself (that would never end)
bool TreeOk(const std::vector<int> &parent, const std::vector< std::vector<int> > &kids)
{
	int n = (int)parent.size();
	for (int i = 0; i < n; i++)
	{
		if (parent[i] < -1 || parent[i] >= n) return false;
		for (size_t k = 0; k < kids[i].size(); k++) if (kids[i][k] < 0 || kids[i][k] >= n) return false;
	}
	for (int i = 0; i < n; i++) { int p = i, steps = 0; while (p >= 0) { p = parent[p]; if (++steps > n) return false; } }
	std::vector<char> state(n, 0);		// 0 new, 1 being walked, 2 done
	for (int i = 0; i < n; i++)
	{
		if (state[i]) continue;
		std::vector< std::pair<int, size_t> > st; st.push_back(std::make_pair(i, (size_t)0)); state[i] = 1;
		while (!st.empty())
		{
			int at = st.back().first;
			if (st.back().second >= kids[at].size()) { state[at] = 2; st.pop_back(); continue; }
			int k = kids[at][st.back().second++];
			if (state[k] == 1) return false;
			if (state[k] == 0) { state[k] = 1; st.push_back(std::make_pair(k, (size_t)0)); }
		}
	}
	return true;
}

}	// anonymous namespace

const char *Glm_Problem(unsigned char *d, int len)
{
	if (len < (int)sizeof(mdxmHeader_t)) return CUT;
	mdxmHeader_t *h = (mdxmHeader_t *)d;
	if (h->version != MDXM_VERSION) return NULL;		// the loader says so itself
	if (h->ofsEnd > len) return CUT;
	if (h->ofsEnd < (int)sizeof(mdxmHeader_t)) return BAD;
	const i64 end = h->ofsEnd; const int n = h->numSurfaces;
	h->name[sizeof(h->name) - 1] = h->animName[sizeof(h->animName) - 1] = 0;
	if (n < 1 || h->numLODs < 1 || h->numBones < 1) return BAD;
	if (n > MAX_G2_SURFACES) return "it has more parts than any program here can take";
	if (h->numLODs > MAX_G2_LODS) return BAD;

	// the list of parts: reached one after another, and through the table behind the header
	const int fixedPart = (int)(size_t)&((mdxmSurfHierarchy_t *)0)->childIndexes[0], table = sizeof(mdxmHeader_t);
	if (!Fits(table, 4 * (i64)n, end)) return BAD;
	std::vector<int> parent(n); std::vector< std::vector<int> > kids(n);
	i64 at = h->ofsSurfHierarchy;
	for (int i = 0; i < n; i++)
	{
		for (int pass = 0; pass < 2; pass++)
		{
			i64 p = pass ? (i64)table + ((mdxmHierarchyOffsets_t *)(d + table))->offsets[i] : at;
			if (!Fits(p, fixedPart, end)) return BAD;
			mdxmSurfHierarchy_t *s = (mdxmSurfHierarchy_t *)(d + p);
			if (s->numChildren < 0 || s->numChildren > n || !Fits(p, fixedPart + 4 * (i64)s->numChildren, end)) return BAD;
			s->name[sizeof(s->name) - 1] = s->shader[sizeof(s->shader) - 1] = 0;
			if (pass) { parent[i] = s->parentIndex; kids[i].assign(s->childIndexes, s->childIndexes + s->numChildren); }
			else at += fixedPart + 4 * (i64)s->numChildren;
		}
	}
	if (!TreeOk(parent, kids)) return BAD;

	i64 lod = h->ofsLODs;
	for (int l = 0; l < h->numLODs; l++)
	{
		if (!Fits(lod, sizeof(mdxmLOD_t) + 4 * (i64)n, end)) return BAD;
		i64 base = lod + sizeof(mdxmLOD_t); int *ofs = (int *)(d + base);
		for (int i = 0; i < n; i++)
		{
			i64 p = base + ofs[i];
			if (!Fits(p, sizeof(mdxmSurface_t), end)) return BAD;
			mdxmSurface_t *s = (mdxmSurface_t *)(d + p);
			if (s->thisSurfaceIndex < 0 || s->thisSurfaceIndex >= n || s->numVerts < 0 || s->numTriangles < 0 || s->numBoneReferences < 0) return BAD;
			if (!Fits(p + s->ofsVerts, (i64)s->numVerts * (sizeof(mdxmVertex_t) + sizeof(mdxmVertexTexCoord_t)), end)) return BAD;
			if (!Fits(p + s->ofsTriangles, (i64)s->numTriangles * sizeof(mdxmTriangle_t), end)) return BAD;
			if (!Fits(p + s->ofsBoneReferences, (i64)s->numBoneReferences * 4, end)) return BAD;
			if (s->numVerts >= ACTUAL_SHADER_MAX_VERTEXES || (i64)s->numTriangles * 3 >= ACTUAL_SHADER_MAX_INDEXES) return "one of its parts has far more points or triangles than the game can take (1000 points, 2000 triangles)";
			const int *tri = (const int *)(d + p + s->ofsTriangles), *bone = (const int *)(d + p + s->ofsBoneReferences);
			for (i64 k = 0; k < (i64)s->numTriangles * 3; k++) if (tri[k] < 0 || tri[k] >= s->numVerts) return BAD;
			for (int k = 0; k < s->numBoneReferences; k++) if (bone[k] < 0 || bone[k] >= h->numBones) return BAD;
			if (s->numVerts && !s->numBoneReferences) return BAD;
			mdxmVertex_t *v = (mdxmVertex_t *)(d + p + s->ofsVerts);
			for (int k = 0; k < s->numVerts; k++) for (int w = 0; w < G2_GetVertWeights(&v[k]); w++)
				if (G2_GetVertBoneIndex(&v[k], w) >= s->numBoneReferences) v[k].uiNmWeightsAndBoneIndexes &= ~(31u << (iG2_BITS_PER_BONEREF * w));	// a joint the part doesn't list: its first one
			// both are what the table says anyway; the renderer uses them to walk around
			s->ofsHeader = -(int)p;
			if (i + 1 < n) s->ofsEnd = ofs[i + 1] - ofs[i];
		}
		lod += ((mdxmLOD_t *)(d + lod))->ofsEnd;
	}
	return NULL;
}

const char *Gla_Problem(unsigned char *d, int len)
{
	if (len < (int)sizeof(mdxaHeader_t)) return CUT;
	mdxaHeader_t *h = (mdxaHeader_t *)d;
	if (h->version != MDXA_VERSION) return NULL;
	if (h->ofsEnd > len) return CUT;
	if (h->ofsEnd < (int)sizeof(mdxaHeader_t)) return BAD;
	const i64 end = h->ofsEnd; const int n = h->numBones;
	h->name[sizeof(h->name) - 1] = 0;
	if (n < 1 || h->numFrames < 1) return BAD;
	if (n > MAX_POSSIBLE_BONES) return "it has more bones than any program here can take";

	const int table = sizeof(mdxaHeader_t), fixedPart = (int)(size_t)&((mdxaSkel_t *)0)->children[0];
	if (!Fits(table, 4 * (i64)n, end)) return BAD;
	std::vector<int> parent(n); std::vector< std::vector<int> > kids(n);
	for (int i = 0; i < n; i++)
	{
		i64 p = (i64)table + ((mdxaSkelOffsets_t *)(d + table))->offsets[i];
		if (!Fits(p, fixedPart, end)) return BAD;
		mdxaSkel_t *s = (mdxaSkel_t *)(d + p);
		if (s->numChildren < 0 || s->numChildren > n || !Fits(p, fixedPart + 4 * (i64)s->numChildren, end)) return BAD;
		s->name[sizeof(s->name) - 1] = 0;
		parent[i] = s->parent; kids[i].assign(s->children, s->children + s->numChildren);
	}
	if (!TreeOk(parent, kids)) return BAD;

	const i64 cells = (i64)h->numFrames * n; const int one = sizeof(mdxaCompQuatBone_t);
	if (!Fits(h->ofsFrames, cells * 3 + 1, end) || !Fits(h->ofsCompBonePool, one, end)) return BAD;		// + 1: they are read four bytes at a time
	const i64 pool = (end - h->ofsCompBonePool) / one; const unsigned char *f = d + h->ofsFrames;
	for (i64 k = 0; k < cells; k++, f += 3) if ((f[0] | f[1] << 8 | f[2] << 16) >= pool) return BAD;
	return NULL;
}

const char *Md3_Problem(unsigned char *d, int len)
{
	if (len < (int)sizeof(md3Header_t)) return CUT;
	md3Header_t *h = (md3Header_t *)d;
	if (h->version != MD3_VERSION) return NULL;
	if (h->ofsEnd > len) return CUT;
	const i64 end = h->ofsEnd;
	if (end < (int)sizeof(md3Header_t) || h->numFrames < 1 || h->numFrames > 65536 || h->numTags < 0 || h->numTags > 65536 || h->numSurfaces < 0) return BAD;
	h->name[sizeof(h->name) - 1] = 0;
	if (!Fits(h->ofsFrames, (i64)h->numFrames * sizeof(md3Frame_t), end) || !Fits(h->ofsTags, (i64)h->numFrames * h->numTags * sizeof(md3Tag_t), end)) return BAD;
	i64 p = h->ofsSurfaces;
	for (int i = 0; i < h->numSurfaces; i++)
	{
		if (!Fits(p, sizeof(md3Surface_t), end)) return BAD;
		md3Surface_t *s = (md3Surface_t *)(d + p);
		if (s->numFrames != h->numFrames || s->numVerts < 0 || s->numTriangles < 0 || s->numShaders < 0 || s->ofsEnd < (int)sizeof(md3Surface_t)) return BAD;
		if (!Fits(p + s->ofsShaders, (i64)s->numShaders * sizeof(md3Shader_t), end) || !Fits(p + s->ofsTriangles, (i64)s->numTriangles * sizeof(md3Triangle_t), end)
			|| !Fits(p + s->ofsSt, (i64)s->numVerts * sizeof(md3St_t), end) || !Fits(p + s->ofsXyzNormals, (i64)s->numVerts * s->numFrames * sizeof(md3XyzNormal_t), end)) return BAD;
		s->name[sizeof(s->name) - 1] = 0;
		md3Shader_t *sh = (md3Shader_t *)(d + p + s->ofsShaders);
		for (int k = 0; k < s->numShaders; k++) sh[k].name[sizeof(sh[k].name) - 1] = 0;
		const int *tri = (const int *)(d + p + s->ofsTriangles);
		for (i64 k = 0; k < (i64)s->numTriangles * 3; k++) if (tri[k] < 0 || tri[k] >= s->numVerts) return BAD;
		p += s->ofsEnd;
	}
	return NULL;
}
