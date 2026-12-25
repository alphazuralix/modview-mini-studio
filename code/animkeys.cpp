// Filename:-	animkeys.cpp
//
// Animation editor, the part without windows (see animkeys.h).
//
#include "animkeys.h"
#include "wingclip.h"		// Gla_Bones, Gla_Compress
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

bool AnimKeys_At(const AnimSeqEdit_t &s, const AnimTrack_t &t, int f, AnimKey_t &out)
{
	if (t.empty() || f < 0 || f >= s.count) return false;
	AnimTrack_t::const_iterator b = t.lower_bound(f);
	if (b != t.end() && b->first == f) out = b->second;
	else
	{
		// between two keys; in an animation that loops, the last key runs on into the first one
		AnimTrack_t::const_iterator a; int fa, fb;
		if (b == t.begin() || b == t.end())
		{
			AnimTrack_t::const_iterator last = t.end(); --last; AnimTrack_t::const_iterator first = t.begin();
			if (!s.loop || t.size() == 1) { out = b == t.end() ? last->second : first->second; goto done; }
			a = last; fa = last->first - (b == t.end() ? 0 : s.count); fb = first->first + (b == t.end() ? s.count : 0); b = first;
		}
		else { a = b; --a; fa = a->first; fb = b->first; }
		float x = fb > fa ? (f - fa) / (float)(fb - fa) : 0; x = x * x * (3 - 2 * x);
		for (int i = 0; i < 6; i++) out.v[i] = a->second.v[i] + (b->second.v[i] - a->second.v[i]) * x;
	}
done:
	for (int i = 0; i < 6; i++) if (fabsf(out.v[i]) > 1e-4f) return true;
	return false;
}

void AnimKeys_Apply(const AnimKey_t &k, const float p[3], float m[3][4])
{
	float d = 3.14159265f / 180, cx = cosf(k.v[0] * d), sx = sinf(k.v[0] * d), cy = cosf(k.v[1] * d), sy = sinf(k.v[1] * d), cz = cosf(k.v[2] * d), sz = sinf(k.v[2] * d);
	// first about the side axis, then the front one, then the upright one
	float r[3][3] = { { cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx }, { sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx }, { -sy, cy * sx, cy * cx } };
	float t[3], o[3][4];
	for (int i = 0; i < 3; i++) t[i] = p[i] + k.v[3 + i] - (r[i][0] * p[0] + r[i][1] * p[1] + r[i][2] * p[2]);
	for (int i = 0; i < 3; i++)
	{
		for (int c = 0; c < 3; c++) o[i][c] = m[i][0] * r[0][c] + m[i][1] * r[1][c] + m[i][2] * r[2][c];
		o[i][3] = m[i][0] * t[0] + m[i][1] * t[1] + m[i][2] * t[2] + m[i][3];
	}
	memcpy(m, o, sizeof(o));
}

static int RdI(const std::string &s, size_t o) { int v = 0; if (o + 4 <= s.size()) memcpy(&v, s.data() + o, 4); return v; }

static void Uncompress(const unsigned char *c, float m[3][4])
{
	float q[4], t[3]; for (int i = 0; i < 4; i++) q[i] = (c[2 * i] | c[2 * i + 1] << 8) / 16383.0f - 2; for (int i = 0; i < 3; i++) t[i] = (c[8 + 2 * i] | c[9 + 2 * i] << 8) / 64.0f - 512;
	float w = q[0], x = q[1], y = q[2], z = q[3];
	float r[3][3] = { { 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y) }, { 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x) }, { 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y) } };
	for (int i = 0; i < 3; i++) { for (int k = 0; k < 3; k++) m[i][k] = r[i][k]; m[i][3] = t[i]; }
}

bool AnimKeys_Bake(const std::string &g, const AnimEdits_t &edits, const std::string &name, std::string &out, int &changed, std::string &err)
{
	std::vector<GlaBone_t> bones; int nf = 0; changed = 0;
	if (!Gla_Bones(g, bones, nf)) { err = "The skeleton file is damaged."; return false; }
	if (name.size() > 59) { err = "That name is too long for the game."; return false; }
	int ofr = RdI(g, 80), nb = (int)bones.size(), pool = RdI(g, 88), end = RdI(g, 96), count = (end - pool) / 14;
	out = g.substr(0, end); std::string add; std::map<std::string, int> seen;		// movement that is already in the file once
	for (size_t e = 0; e < edits.size(); e++) for (std::map<std::string, AnimTrack_t>::const_iterator it = edits[e].bones.begin(); it != edits[e].bones.end(); ++it)
	{
		int b = -1; for (int i = 0; i < nb; i++) { std::string n = bones[i].name; for (size_t k = 0; k < n.size(); k++) n[k] = (char)tolower((unsigned char)n[k]); if (n == it->first) b = i; }
		if (b < 0) continue;
		float pivot[3] = { bones[b].base[3], bones[b].base[7], bones[b].base[11] };
		for (int f = 0; f < edits[e].count && edits[e].first + f < nf; f++)
		{
			AnimKey_t k; if (!AnimKeys_At(edits[e], it->second, f, k)) continue;
			size_t at = ofr + ((size_t)(edits[e].first + f) * nb + b) * 3; const unsigned char *u = (const unsigned char *)&out[at];
			int ix = u[0] | u[1] << 8 | u[2] << 16; float m[3][4]; unsigned char c[14];
			if (ix < count) memcpy(c, g.data() + pool + ix * 14, 14); else memcpy(c, add.data() + (ix - count) * 14, 14);		// edited already by another animation that shares the frame
			Uncompress(c, m); AnimKeys_Apply(k, pivot, m); Gla_Compress(m, c);
			std::string key((const char *)c, 14); std::map<std::string, int>::iterator s = seen.find(key);
			if (s == seen.end()) { s = seen.insert(std::make_pair(key, count + (int)(add.size() / 14))).first; add += key; }
			if (s->second >= 0xFFFFFF) { err = "This skeleton has no room left for more movement."; return false; }
			out[at] = (char)(s->second & 255); out[at + 1] = (char)((s->second >> 8) & 255); out[at + 2] = (char)((s->second >> 16) & 255); changed++;
		}
	}
	out += add; int ne = (int)out.size(); memcpy(&out[96], &ne, 4);
	std::string n = name; n.resize(64, '\0'); memcpy(&out[8], n.data(), 64);
	return true;
}

std::string AnimKeys_ToText(const AnimEdits_t &E, const std::string &model)
{
	std::string s = "// ModView Mini-Studio animation edits for " + model + "\r\n"; char b[256];
	for (size_t e = 0; e < E.size(); e++)
	{
		sprintf(b, "animation %.100s %d %d %d\r\n", E[e].name.c_str(), E[e].first, E[e].count, E[e].loop ? 1 : 0); s += b;
		for (std::map<std::string, AnimTrack_t>::const_iterator it = E[e].bones.begin(); it != E[e].bones.end(); ++it)
			for (AnimTrack_t::const_iterator k = it->second.begin(); k != it->second.end(); ++k)
			{ const float *v = k->second.v; sprintf(b, "key %.60s %d %.3f %.3f %.3f %.3f %.3f %.3f\r\n", it->first.c_str(), k->first, v[0], v[1], v[2], v[3], v[4], v[5]); s += b; }
	}
	return s;
}

bool AnimKeys_FromText(const std::string &t, AnimEdits_t &E)
{
	AnimEdits_t out; size_t p = 0, cur = 0;
	while (p < t.size())
	{
		size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
		std::string l = t.substr(p, e - p); p = e + 1; char n[128]; int a, b, c; AnimKey_t k; size_t i;
		if (sscanf(l.c_str(), "animation %127s %d %d %d", n, &a, &b, &c) == 4) { AnimSeqEdit_t s; s.name = n; s.first = a; s.count = b; s.loop = c != 0; if (a < 0 || b <= 0) return false;
			for (i = 0; i < out.size() && out[i].name != s.name; i++) {}
			cur = i; if (i == out.size()) out.push_back(s); }		// the same animation twice: one entry with the keys of both
		else if (sscanf(l.c_str(), "key %127s %d %f %f %f %f %f %f", n, &a, &k.v[0], &k.v[1], &k.v[2], &k.v[3], &k.v[4], &k.v[5]) == 8) 
		{
			if (out.empty()) return false;
			bool ok = a >= 0 && a < out[cur].count; for (i = 0; i < 6; i++) ok = ok && k.v[i] >= -10000 && k.v[i] <= 10000;		// (false for "nan" too)
			for (i = 0; n[i]; i++) n[i] = (char)tolower((unsigned char)n[i]);
			if (ok) out[cur].bones[n][a] = k;
		}
	}
	if (out.empty()) return false;
	E = out;
	return true;
}
