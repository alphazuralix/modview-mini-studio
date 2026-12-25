// Filename:-	wingclip.cpp
//
// Wing Clipper, the part without windows (see wingclip.h).
//
// The game takes no attached model on a player that would follow the back and beat, so the wings become surfaces of the
// player model itself. Three joints per side are added to a copy of the game's skeleton, and the beat is written into every
// animation that is long enough to hold one. The copy sits next to the game's own skeleton, because the game accepts player
// skeletons only from that folder; nothing of the game is replaced.
//
#include "wingclip.h"
#include <map>
#include <set>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

namespace {

const float PI = 3.14159265f;
const float HALF = 58.0f;			// a wing reaches this far to each side at size 1
const float ROOT_Z = 50.0f;			// height of the roots, between the shoulder blades
const int	STEPS = 64;				// positions of one beat that get stored

struct V3 { float x, y, z; };
V3 operator-(const V3 &a, const V3 &b) { V3 r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }
V3 Cross(const V3 &a, const V3 &b) { V3 r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; return r; }

int   RdI(const std::string &s, size_t o) { int v = 0; if (o < s.size() && s.size() - o >= 4) memcpy(&v, s.data() + o, 4); return v; }
float RdF(const std::string &s, size_t o) { float v = 0; if (o < s.size() && s.size() - o >= 4) memcpy(&v, s.data() + o, 4); return v; }
void  PutI(std::string &s, int v) { s.append((const char *)&v, 4); }
void  PutF(std::string &s, float v) { s.append((const char *)&v, 4); }
void  PutS(std::string &s, const std::string &t, size_t n) { std::string p = t.substr(0, n - 1); p.resize(n, '\0'); s += p; }
std::string CStr(const std::string &s, size_t o, size_t n) { if (o >= s.size()) return ""; std::string t = s.substr(o, n); size_t z = t.find('\0'); return z == std::string::npos ? t : t.substr(0, z); }
std::string Low(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
float Smooth(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

// ------------------------------------------------------------------------------------------ reading wings

std::vector<std::string> Lines(const std::string &t)
{
	std::vector<std::string> v; std::string c;
	for (size_t i = 0; i <= t.size(); i++)
	{
		if (i == t.size() || t[i] == '\n') { if (!c.empty() && c[c.size()-1] == '\r') c.erase(c.size()-1); if (!c.empty() && c[c.size()-1] == '\\') { c.erase(c.size()-1); c += ' '; continue; } v.push_back(c); c.clear(); }
		else c += t[i];
	}
	return v;
}
// first word off the front of a line
std::string Word(std::string &l) { size_t a = l.find_first_not_of(" \t"); if (a == std::string::npos) { l.clear(); return ""; } size_t b = l.find_first_of(" \t", a); std::string w = l.substr(a, b == std::string::npos ? b : b - a); l = b == std::string::npos ? "" : l.substr(b); return w; }
std::string Rest(const std::string &l) { size_t a = l.find_first_not_of(" \t"), b = l.find_last_not_of(" \t"); return a == std::string::npos ? "" : l.substr(a, b - a + 1); }

bool LoadObj(const std::string &data, const std::string &folder, WingReadFile_t read, std::vector<WingPart_t> &parts, std::string &err)
{
	std::vector<V3> P; std::vector<std::pair<float, float> > T;
	std::map<std::string, std::string> tex; std::map<std::string, int> at;
	std::vector<std::map<std::pair<int, int>, int> > seen;
	int cur = -1; std::string group = "wing";
	auto part = [&](const std::string &n) { std::map<std::string, int>::iterator it = at.find(n); if (it != at.end()) { cur = it->second; return; } WingPart_t p; p.name = n; cur = (int)parts.size(); at[n] = cur; parts.push_back(p); seen.push_back(std::map<std::pair<int, int>, int>()); };
	std::vector<std::string> L = Lines(data);
	for (size_t i = 0; i < L.size(); i++)
	{
		std::string l = L[i], w = Word(l);
		if (w == "v") { V3 v; v.x = (float)atof(Word(l).c_str()); v.y = (float)atof(Word(l).c_str()); v.z = (float)atof(Word(l).c_str()); P.push_back(v); }
		else if (w == "vt") { float u = (float)atof(Word(l).c_str()), v = (float)atof(Word(l).c_str()); T.push_back(std::make_pair(u, 1 - v)); }
		else if (w == "usemtl") part(Rest(l));
		else if (w == "mtllib" && read)
		{
			std::string m, name;
			if (!read(folder + Rest(l), m)) continue;
			std::vector<std::string> M = Lines(m);
			for (size_t k = 0; k < M.size(); k++)
			{
				std::string ml = M[k], mw = Low(Word(ml));
				if (mw == "newmtl") name = Rest(ml);
				else if (mw == "map_kd" || (mw == "map_ka" && tex[name].empty()))
				{
					std::string f = Rest(ml);
					while (!f.empty() && f[0] == '-') { Word(f); Word(f); f = Rest(f); }		// options such as "-clamp on"
					tex[name] = f;
				}
			}
		}
		else if (w == "f")
		{
			if (cur < 0) part(group);
			WingPart_t &p = parts[cur]; std::vector<int> idx;
			for (std::string c = Word(l); !c.empty(); c = Word(l))
			{
				int vi = atoi(c.c_str()), ti = 0; size_t s = c.find('/'); if (s != std::string::npos) ti = atoi(c.c_str() + s + 1);
				vi = vi < 0 ? (int)P.size() + vi : vi - 1; ti = ti < 0 ? (int)T.size() + ti : ti - 1;
				if (vi < 0 || vi >= (int)P.size()) { err = "A face in the file uses a point that isn't there (line " + std::to_string((long long)i + 1) + ")."; return false; }
				if (ti >= (int)T.size()) ti = -1;
				std::pair<int, int> key(vi, ti); std::map<std::pair<int, int>, int>::iterator it = seen[cur].find(key);
				if (it == seen[cur].end())
				{
					it = seen[cur].insert(std::make_pair(key, (int)p.xyz.size() / 3)).first;
					p.xyz.push_back(P[vi].x); p.xyz.push_back(P[vi].y); p.xyz.push_back(P[vi].z); p.uv.push_back(ti < 0 ? 0 : T[ti].first); p.uv.push_back(ti < 0 ? 0 : T[ti].second);
				}
				idx.push_back(it->second);
			}
			for (size_t k = 1; k + 1 < idx.size(); k++) { p.tri.push_back(idx[0]); p.tri.push_back(idx[k]); p.tri.push_back(idx[k + 1]); }
		}
	}
	for (size_t i = 0; i < parts.size(); i++) parts[i].texture = tex[parts[i].name];
	return true;
}

bool LoadGlm(const std::string &d, std::vector<WingPart_t> &parts, std::string &err)
{
	if (d.size() < 164 || RdI(d, 4) != 6) { err = "This .glm is not a Jedi Academy model."; return false; }
	int lod = RdI(d, 148), n = RdI(d, 152), hier = RdI(d, 156);
	if (n <= 0 || n > 1000 || lod <= 0 || hier <= 0) { err = "This .glm is damaged."; return false; }
	size_t o = hier; std::vector<std::string> name, shader; std::vector<int> flags;
	for (int i = 0; i < n; i++) { name.push_back(CStr(d, o, 64)); flags.push_back(RdI(d, o + 64)); shader.push_back(CStr(d, o + 68, 64)); int nc = RdI(d, o + 140); if (nc < 0 || nc > 1000) { err = "This .glm is damaged."; return false; } o += 144 + 4 * nc; }
	for (int i = 0; i < n; i++)
	{
		size_t s = (size_t)lod + 4 + RdI(d, lod + 4 + 4 * i); int nv = RdI(d, s + 12), ov = RdI(d, s + 16), nt = RdI(d, s + 20), ot = RdI(d, s + 24);
		if ((flags[i] & 1) || nv <= 0 || nt <= 0 || (name[i].size() && name[i][0] == '*')) continue;		// tags
		if (nv > 100000 || nt > 200000 || s + ov + 40 * (size_t)nv > d.size() || s + ot + 12 * (size_t)nt > d.size()) { err = "This .glm is damaged."; return false; }
		WingPart_t p; p.name = name[i]; p.texture = shader[i] == "[nomaterial]" ? "" : shader[i]; std::string ln = Low(p.name);
		p.use = ln.find("wing") != std::string::npos; 
		for (int k = 0; k < nv; k++) { for (int c = 0; c < 3; c++) p.xyz.push_back(RdF(d, s + ov + 32 * k + 12 + 4 * c)); for (int c = 0; c < 2; c++) p.uv.push_back(RdF(d, s + ov + 32 * nv + 8 * k + 4 * c)); }
		for (int k = 0; k < 3 * nt; k++) { int v = RdI(d, s + ot + 4 * k); if (v < 0 || v >= nv) { err = "This .glm is damaged."; return false; } p.tri.push_back(v); }
		parts.push_back(p);
	}
	bool any = false; for (size_t i = 0; i < parts.size(); i++) any |= parts[i].use;
	if (!any) for (size_t i = 0; i < parts.size(); i++) parts[i].use = true;
	return true;
}

bool LoadMd3(const std::string &d, std::vector<WingPart_t> &parts, std::string &err)
{
	if (d.size() < 108 || d.compare(0, 4, "IDP3")) { err = "This is not an .md3 model."; return false; }
	int n = RdI(d, 84); size_t o = RdI(d, 100);
	for (int i = 0; i < n && i < 1000; i++)
	{
		if (o + 108 > d.size()) { err = "This .md3 is damaged."; return false; }
		WingPart_t p; p.name = CStr(d, o + 4, 64); int ns = RdI(d, o + 76), nv = RdI(d, o + 80), nt = RdI(d, o + 84), ot = RdI(d, o + 88), os = RdI(d, o + 92), ou = RdI(d, o + 96), ov = RdI(d, o + 100), oe = RdI(d, o + 104);
		if (nv <= 0 || nt < 0 || nv > 100000 || nt > 200000 || o + ov + 8 * (size_t)nv > d.size() || o + ot + 12 * (size_t)nt > d.size() || o + ou + 8 * (size_t)nv > d.size() || ot < 0 || ou < 0 || ov < 0 || os < 0 || oe <= 0) { err = "This .md3 is damaged."; return false; }
		if (ns > 0) p.texture = CStr(d, o + os, 64);
		for (int k = 0; k < nv; k++) { short v[3]; memcpy(v, d.data() + o + ov + 8 * k, 6); for (int c = 0; c < 3; c++) p.xyz.push_back(v[c] / 64.0f); p.uv.push_back(RdF(d, o + ou + 8 * k)); p.uv.push_back(RdF(d, o + ou + 8 * k + 4)); }
		for (int k = 0; k < 3 * nt; k++) { int v = RdI(d, o + ot + 4 * k); if (v < 0 || v >= nv) { err = "This .md3 is damaged."; return false; } p.tri.push_back(v); }
		parts.push_back(p); o += oe;
	}
	return true;
}

// ------------------------------------------------------------------------------------------ the player model

struct Hier_t { std::string name, shader; int flags, si, parent; std::vector<int> kids; };

struct Joint_t { float x, down, sweep, lag; };
// MU-style beat: mostly forward and back, with a downstroke; each joint bends further and a little later than the one before
const Joint_t JOINTS[3] = { { 4.0f, 13.0f, 17.0f, 0.0f }, { 24.0f, 8.0f, 7.0f, 0.07f }, { 46.0f, 9.0f, 8.0f, 0.14f } };
const float WING_K = 70.0f;		// the distances above are for a wing that reaches this far

struct Skel_t { float k, y, z; int body; int first; };		// k scales the joint distances; body = the chest bone; first = index of the first wing bone

void BeatMatrix(float phase, int j, int side, const Skel_t &sk, const WingOpts_t &o, float m[3][4])
{
	const Joint_t &J = JOINTS[j]; float bend = j ? o.soft : 1, lag = J.lag * o.soft;
	float k = (cosf(2 * PI * lag) - cosf(2 * PI * (phase - lag))) / 2;
	float h = -sinf(2 * PI * (phase - lag)) - sinf(2 * PI * lag);		// forward on the way down, back on the way up; 0 at rest
	float a = J.sweep * h * o.foreAft * bend * PI / 180 * side, b = J.down * k * o.upDown * bend * PI / 180 * side;
	float r[3][3] = { { cosf(a) * cosf(b), -sinf(a), cosf(a) * sinf(b) }, { sinf(a) * cosf(b), cosf(a), sinf(a) * sinf(b) }, { -sinf(b), 0, cosf(b) } };
	float p[3] = { J.x * sk.k * side, sk.y, sk.z };
	for (int i = 0; i < 3; i++) { m[i][3] = p[i]; for (int c = 0; c < 3; c++) { m[i][c] = r[i][c]; m[i][3] -= r[i][c] * p[c]; } }
}

// beat position (0..1) of every skeleton frame, 0 = rest
std::vector<float> Phases(const std::string &cfg, int numFrames, float beats)
{
	struct A { int first, n, loop, fps; };
	std::vector<A> v; std::vector<std::string> L = Lines(cfg);
	for (size_t i = 0; i < L.size(); i++)
	{
		std::string l = L[i]; size_t c = l.find("//"); if (c != std::string::npos) l.erase(c);
		std::string w[5]; for (int k = 0; k < 5; k++) w[k] = Word(l);
		if (w[4].empty() || !(isdigit((unsigned char)w[1][0]))) continue;
		A a = { atoi(w[1].c_str()), atoi(w[2].c_str()), atoi(w[3].c_str()), abs(atoi(w[4].c_str())) }; if (!a.fps) a.fps = 20;
		if (a.n >= 6 && a.first >= 0 && a.first + a.n <= numFrames) v.push_back(a);
	}
	std::stable_sort(v.begin(), v.end(), [](const A &a, const A &b) { return (a.loop == -1) != (b.loop == -1) ? b.loop == -1 : a.n > b.n; });
	std::vector<float> out(numFrames, 0.0f); std::vector<char> taken(numFrames, 0);
	for (size_t i = 0; i < v.size(); i++)
	{
		bool used = false; for (int f = v[i].first; f < v[i].first + v[i].n && !used; f++) used = taken[f] != 0;
		if (used) continue;
		int cycles = (std::max)(1, (int)floorf(v[i].n / (float)v[i].fps * beats + 0.5f));
		for (int k = 0; k < v[i].n; k++) { float p = k * cycles / (float)v[i].n; out[v[i].first + k] = p - floorf(p); taken[v[i].first + k] = 1; }
	}
	return out;
}

bool MakeGla(const std::string &g, const std::string &cfg, const Skel_t &sk, const WingOpts_t &o, const std::string &name, std::string &out, std::string &err)
{
	int nf = RdI(g, 76), ofr = RdI(g, 80), nb = RdI(g, 84), pool = RdI(g, 88), end = RdI(g, 96);
	std::vector<std::string> rec;
	for (int i = 0; i < nb; i++) { size_t b = 100 + RdI(g, 100 + 4 * i); int kids = RdI(g, b + 168); rec.push_back(g.substr(b, 172 + 4 * kids)); }
	{
		std::string &r = rec[sk.body]; int kids = RdI(r, 168) + 2; memcpy(&r[168], &kids, 4); PutI(r, nb); PutI(r, nb + 3);
	}
	for (int s = 0; s < 2; s++) for (int j = 0; j < 3; j++)
	{
		float x = JOINTS[j].x * sk.k * (s ? -1 : 1); std::string r; char nm[32]; sprintf(nm, "ms_wing_%c%d", s ? 'r' : 'l', j);
		PutS(r, nm, 64); PutI(r, 0); PutI(r, j ? nb + s * 3 + j - 1 : sk.body);
		for (int inv = 0; inv < 2; inv++) { float t[3] = { x, sk.y, sk.z }; for (int a = 0; a < 3; a++) { for (int c = 0; c < 3; c++) PutF(r, a == c ? 1.0f : 0.0f); PutF(r, inv ? -t[a] : t[a]); } }
		PutI(r, j < 2 ? 1 : 0); if (j < 2) PutI(r, nb + s * 3 + j + 1);
		rec.push_back(r);
	}
	int NB = nb + 6;
	std::string poolOut = g.substr(pool, end - pool); int base = (int)(poolOut.size() / 14);
	if (base + STEPS * 6 >= 0xFFFFFF) { err = "This skeleton has no room left for more movement."; return false; }
	for (int s = 0; s < 2; s++) for (int j = 0; j < 3; j++) for (int k = 0; k < STEPS; k++)
	{
		float m[3][4]; BeatMatrix(k / (float)STEPS, j, s ? -1 : 1, sk, o, m);
		unsigned char c[14]; Gla_Compress(m, c); poolOut.append((const char *)c, 14);
	}
	std::vector<float> ph = Phases(cfg, nf, o.beats);
	std::string frames; frames.reserve((size_t)nf * NB * 3 + 4);
	for (int f = 0; f < nf; f++)
	{
		frames.append(g, ofr + (size_t)f * nb * 3, nb * 3);
		int k = o.flap ? (int)floorf(ph[f] * STEPS + 0.5f) % STEPS : 0;
		for (int b = 0; b < 6; b++) { int ix = base + b * STEPS + k; frames += (char)(ix & 255); frames += (char)((ix >> 8) & 255); frames += (char)((ix >> 16) & 255); }
	}
	while (frames.size() & 3) frames += '\0';
	std::string table, bones; for (int i = 0; i < NB; i++) { PutI(table, 4 * NB + (int)bones.size()); bones += rec[i]; }
	out = g.substr(0, 8); PutS(out, name, 64); out += g.substr(72, 4);
	int oskel = 100 + 4 * NB, ofrN = oskel + (int)bones.size(), poolN = ofrN + (int)frames.size();
	PutI(out, nf); PutI(out, ofrN); PutI(out, NB); PutI(out, poolN); PutI(out, oskel); PutI(out, poolN + (int)poolOut.size());
	out += table; out += bones; out += frames; out += poolOut;
	return true;
}

std::string Surface(int index, const std::vector<V3> &v, const std::vector<V3> &n, const std::vector<float> &uv, const std::vector<int> &tri, const Skel_t &sk)
{
	std::string s; int nv = (int)v.size(), nt = (int)tri.size() / 3, ov = 40 + 12 * nt, oref = ov + 40 * nv;
	PutI(s, 0); PutI(s, index); PutI(s, 0); PutI(s, nv); PutI(s, ov); PutI(s, nt); PutI(s, 40); PutI(s, 7); PutI(s, oref); PutI(s, oref + 28);
	for (size_t i = 0; i < tri.size(); i++) PutI(s, tri[i]);
	static const float edge[3][2] = { { 2, 8 }, { 18, 30 }, { 40, 52 } };
	for (int i = 0; i < nv; i++)
	{
		PutF(s, n[i].x); PutF(s, n[i].y); PutF(s, n[i].z); PutF(s, v[i].x); PutF(s, v[i].y); PutF(s, v[i].z);
		float x = fabsf(v[i].x) / sk.k; int side = v[i].x >= 0 ? 0 : 3, chain[4] = { 0, 1 + side, 2 + side, 3 + side };
		int b[2] = { chain[3], 0 }; float w[2] = { 1, 0 }; int c = 1;
		for (int j = 0; j < 3; j++) if (x < edge[j][1])
		{
			float t = Smooth(edge[j][0], edge[j][1], x);
			b[0] = chain[j]; w[0] = 1 - t; b[1] = chain[j + 1]; w[1] = t; c = 2;
			if (w[1] > w[0]) { std::swap(b[0], b[1]); std::swap(w[0], w[1]); }
			if (w[1] < 0.01f) { c = 1; w[0] = 1; }
			break;
		}
		unsigned packed = (unsigned)(c - 1) << 30; unsigned char lowb[4] = { 0, 0, 0, 0 };
		for (int k = 0; k < c; k++) { unsigned q = (unsigned)(w[k] * 1023 + 0.5f); if (q > 1023) q = 1023; packed |= (unsigned)b[k] << (5 * k) | (q >> 8) << (20 + 2 * k); lowb[k] = (unsigned char)(q & 255); }
		s.append((const char *)&packed, 4); s.append((const char *)lowb, 4);
	}
	for (int i = 0; i < nv; i++) { PutF(s, uv[2 * i]); PutF(s, uv[2 * i + 1]); }
	PutI(s, sk.body); for (int i = 0; i < 6; i++) PutI(s, sk.first + i);
	return s;
}

}	// anonymous namespace

void Gla_Compress(const float r[3][4], unsigned char out[14])
{
	// matrix -> quaternion, taking the largest component first so half turns come out right too
	float q[4], tr = r[0][0] + r[1][1] + r[2][2];
	if (tr > 0) { float s = sqrtf(tr + 1) * 2; q[0] = s / 4; q[1] = (r[2][1] - r[1][2]) / s; q[2] = (r[0][2] - r[2][0]) / s; q[3] = (r[1][0] - r[0][1]) / s; }
	else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) { float s = sqrtf(1 + r[0][0] - r[1][1] - r[2][2]) * 2; q[0] = (r[2][1] - r[1][2]) / s; q[1] = s / 4; q[2] = (r[0][1] + r[1][0]) / s; q[3] = (r[0][2] + r[2][0]) / s; }
	else if (r[1][1] > r[2][2]) { float s = sqrtf(1 + r[1][1] - r[0][0] - r[2][2]) * 2; q[0] = (r[0][2] - r[2][0]) / s; q[1] = (r[0][1] + r[1][0]) / s; q[2] = s / 4; q[3] = (r[1][2] + r[2][1]) / s; }
	else { float s = sqrtf(1 + r[2][2] - r[0][0] - r[1][1]) * 2; q[0] = (r[1][0] - r[0][1]) / s; q[1] = (r[0][2] + r[2][0]) / s; q[2] = (r[1][2] + r[2][1]) / s; q[3] = s / 4; }
	float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); if (l < 1e-6f) { q[0] = 1; l = 1; }
	for (int i = 0; i < 7; i++)
	{
		float v = i < 4 ? (q[i] / l + 2) * 16383 : (r[i - 4][3] + 512) * 64;
		int k = (int)floorf(v + 0.5f); k = k < 0 ? 0 : k > 65535 ? 65535 : k;
		out[2 * i] = (unsigned char)(k & 255); out[2 * i + 1] = (unsigned char)(k >> 8);
	}
}

bool Gla_Bones(const std::string &g, std::vector<GlaBone_t> &bones, int &numFrames)
{
	bones.clear(); numFrames = 0;
	if (g.size() < 104 || g.compare(0, 4, "2LGA") || RdI(g, 4) != 6) return false;
	int nf = RdI(g, 76), ofr = RdI(g, 80), nb = RdI(g, 84), pool = RdI(g, 88), end = RdI(g, 96);
	if (nb <= 0 || nb > 500 || nf <= 0 || ofr <= 0 || pool <= ofr || end < pool || (size_t)end > g.size() || (size_t)ofr + (size_t)nf * nb * 3 > (size_t)pool) return false;
	for (int i = 0; i < nb; i++)
	{
		size_t b = 100 + (size_t)RdI(g, 100 + 4 * i); if (b + 172 > g.size()) return false;
		GlaBone_t x; x.name = CStr(g, b, 64); x.parent = RdI(g, b + 68); for (int k = 0; k < 12; k++) x.base[k] = RdF(g, b + 72 + 4 * k); 
		int kids = RdI(g, b + 168); if (kids < 0 || kids > nb || b + 172 + 4 * (size_t)kids > g.size()) return false;
		bones.push_back(x);
	}
	numFrames = nf;
	return true;
}

bool Wing_Load(const std::string &extIn, const std::string &data, const std::string &folder, WingReadFile_t read, std::vector<WingPart_t> &parts, std::string &err)
{
	parts.clear(); err.clear(); std::string ext = Low(extIn); bool ok;
	if (ext == ".obj") ok = LoadObj(data, folder, read, parts, err);
	else if (ext == ".glm") ok = LoadGlm(data, parts, err);
	else if (ext == ".md3") ok = LoadMd3(data, parts, err);
	else { err = "Wings can be read from .obj, .glm and .md3 files. Blender and most 3D programs can export .obj."; return false; }
	if (!ok) { parts.clear(); return false; }
	for (size_t i = 0; i < parts.size(); ) if (parts[i].tri.empty()) parts.erase(parts.begin() + i); else i++;
	if (parts.empty()) { err = "There are no faces in this file."; return false; }
	for (size_t i = 0; i < parts.size(); i++)
	{
		bool fine = true;		// (written so that "nan" fails too)
		for (size_t k = 0; k < parts[i].xyz.size(); k++) fine = fine && fabsf(parts[i].xyz[k]) < 1e6f;
		for (size_t k = 0; k < parts[i].uv.size(); k++) fine = fine && fabsf(parts[i].uv[k]) < 1e6f;
		if (!fine) { err = "This file is damaged: '" + parts[i].name.substr(0, 80) + "' has points that are not numbers."; parts.clear(); return false; }
	}
	return true;
}

bool Wing_Build(const std::string &glm, const std::string &gla, const std::string &cfg, const std::vector<WingPart_t> &parts, const WingOpts_t &o,
				const std::string &newModel, const std::string &newGla, WingResult_t &R, std::string &err)
{
	R = WingResult_t(); err.clear();
	std::vector<GlaBone_t> bones; int frames = 0;
	if (glm.size() < 164 || RdI(glm, 4) != 6) { err = "The model on screen is not a Jedi Academy .glm."; return false; }
	if (!Gla_Bones(gla, bones, frames)) { err = "The model's skeleton file could not be read."; return false; }
	Skel_t sk; sk.body = -1; sk.first = (int)bones.size();
	for (size_t i = 0; i < bones.size(); i++) if (Low(bones[i].name) == "thoracic") sk.body = (int)i;
	if (sk.body < 0 || RdI(glm, 140) != (int)bones.size()) { err = "Wings can only go on models that use the game's humanoid skeleton."; return false; }
	for (size_t i = 0; i < bones.size(); i++) if (bones[i].name.compare(0, 8, "ms_wing_") == 0) { err = "This model already has clipped wings. Open the model without wings and clip the new ones onto that."; return false; }
	if (newModel.size() > 63 || newGla.size() > 59) { err = "That name is too long for the game."; return false; }

	// ---- the model apart
	int nl = RdI(glm, 144), olod = RdI(glm, 148), ns = RdI(glm, 152), ohier = RdI(glm, 156);
	if (nl < 1 || nl > 10 || ns < 1 || ns > 1000 || olod < 164 || ohier < 164) { err = "The model file is damaged."; return false; }
	std::vector<Hier_t> H; size_t p = ohier; int torso = -1;
	for (int i = 0; i < ns; i++)
	{
		if (p + 144 > glm.size()) { err = "The model file is damaged."; return false; }
		Hier_t h; h.name = CStr(glm, p, 64); h.flags = RdI(glm, p + 64); h.shader = CStr(glm, p + 68, 64); h.si = RdI(glm, p + 132); h.parent = RdI(glm, p + 136); int nc = RdI(glm, p + 140);
		if (nc < 0 || nc > ns || p + 144 + 4 * (size_t)nc > glm.size()) { err = "The model file is damaged."; return false; }
		for (int k = 0; k < nc; k++) h.kids.push_back(RdI(glm, p + 144 + 4 * k)); H.push_back(h); p += 144 + 4 * nc;
	}
	for (int i = 0; i < ns && torso < 0; i++) if (Low(H[i].name) == "torso") torso = i;
	for (int i = 0; i < ns && torso < 0; i++) if (Low(H[i].name).compare(0, 5, "torso") == 0 && !H[i].flags) torso = i;
	if (torso < 0) torso = 0;
	std::vector<std::vector<std::string> > lods; size_t at = olod;
	for (int l = 0; l < nl; l++)
	{
		std::vector<std::string> v; int size = RdI(glm, at);
		for (int i = 0; i < ns; i++) { size_t s = at + 4 + RdI(glm, at + 4 + 4 * i); int n = RdI(glm, s + 36); if (n <= 0 || s > glm.size() || (size_t)n > glm.size() - s) { err = "The model file is damaged."; return false; } v.push_back(glm.substr(s, n)); }
		lods.push_back(v); at += size;
	}
	// how far back the body reaches where the wings join
	float back = -1000;
	for (int i = 0; i < ns; i++)
	{
		std::string n = Low(H[i].name); if (H[i].flags || n.find("cap") != std::string::npos || (n.find("torso") == std::string::npos && i != torso)) continue;
		const std::string &b = lods[0][i]; int nv = RdI(b, 12), ov = RdI(b, 16);
		for (int k = 0; k < nv; k++) { float x = RdF(b, ov + 32 * k + 12), y = RdF(b, ov + 32 * k + 16), z = RdF(b, ov + 32 * k + 20); if (fabsf(x) < 3 && fabsf(z - 52) < 4) back = (std::max)(back, y); }
	}
	if (back < -999) back = 4.8f;

	// ---- the wings: upright, turned, one or two sides, then sized and set on the back
	std::vector<std::vector<V3> > pts(parts.size()); std::vector<std::vector<int> > tris(parts.size()); std::vector<std::vector<float> > uvs(parts.size());
	float mn = 1e9f, mx = -1e9f; bool any = false; float ct = cosf(o.turn * PI / 180), st = sinf(o.turn * PI / 180);
	for (size_t i = 0; i < parts.size(); i++) if (parts[i].use)
	{
		const std::vector<float> &x = parts[i].xyz;
		for (size_t k = 0; k + 2 < x.size(); k += 3)
		{
			V3 v = { x[k], x[k + 1], x[k + 2] }; if (o.yUp) { V3 u = { v.x, -v.z, v.y }; v = u; }
			V3 w = { v.x * ct - v.y * st, v.x * st + v.y * ct, v.z }; if (o.flip) w.y = -w.y;
			pts[i].push_back(w); mn = (std::min)(mn, w.x); mx = (std::max)(mx, w.x); any = true;
		}
		tris[i] = parts[i].tri; uvs[i] = parts[i].uv;
	}
	if (!any) { err = "Tick at least one part of the wing file."; return false; }
	if (mx - mn < 1e-5f) { err = "Seen from behind, these wings have no width. Try turning them by 90 degrees."; return false; }
	float mid = (mn + mx) / 2, width = mx - mn;
	if (o.mirror)
	{
		float dir = mid >= 0 ? 1.0f : -1.0f, root = dir > 0 ? mn : mx;		// the end nearest the body
		for (size_t i = 0; i < pts.size(); i++)
		{
			size_t n = pts[i].size(), t = tris[i].size();
			for (size_t k = 0; k < n; k++) { V3 v = pts[i][k]; v.x = (v.x - root) * dir; pts[i][k] = v; }
			for (size_t k = 0; k < n; k++) { V3 v = pts[i][k]; v.x = -v.x; pts[i].push_back(v); uvs[i].push_back(uvs[i][2 * k]); uvs[i].push_back(uvs[i][2 * k + 1]); }
			for (size_t k = 0; k < t; k += 3) { int a = tris[i][k] + (int)n, b = tris[i][k + 1] + (int)n, c = tris[i][k + 2] + (int)n; tris[i].push_back(a); tris[i].push_back(c); tris[i].push_back(b); }
		}
		mx = width;
	}
	else
	{
		if (fabsf(mid) > width * 0.1f) for (size_t i = 0; i < pts.size(); i++) for (size_t k = 0; k < pts[i].size(); k++) pts[i][k].x -= mid;		// not modelled around the middle
		else mid = 0;
		mx = (std::max)(mx - mid, mid - mn);
	}
	float s = HALF / mx * o.size;
	std::vector<std::pair<float, V3> > near_;
	for (size_t i = 0; i < pts.size(); i++) for (size_t k = 0; k < pts[i].size(); k++) near_.push_back(std::make_pair(fabsf(pts[i][k].x), pts[i][k]));
	size_t cnt = (std::min)(near_.size(), (std::max<size_t>)(12, near_.size() / 12));
	std::partial_sort(near_.begin(), near_.begin() + cnt, near_.end(), [](const std::pair<float, V3> &a, const std::pair<float, V3> &b) { return a.first < b.first; });
	std::vector<float> ys, zs; for (size_t i = 0; i < cnt; i++) { ys.push_back(near_[i].second.y); zs.push_back(near_[i].second.z); }
	std::sort(ys.begin(), ys.end()); std::sort(zs.begin(), zs.end());
	float ry = ys[(size_t)(cnt * 0.55f) < cnt ? (size_t)(cnt * 0.55f) : cnt - 1], rz = zs[cnt / 2];		// about half of the root sinks into the back
	float cl = cosf(o.lean * PI / 180), sl = sinf(o.lean * PI / 180);
	float far_ = 1;
	for (size_t i = 0; i < pts.size(); i++) for (size_t k = 0; k < pts[i].size(); k++)
	{
		V3 v = pts[i][k]; float side = v.x < 0 ? -1.0f : 1.0f, x = fabsf(v.x) * s, y = (v.y - ry) * s, z = (v.z - rz) * s;
		float y1 = y * cl + z * sl, z1 = z * cl - y * sl;
		float a = o.sweep * PI / 180 * Smooth(0, 14, x), x2 = x * cosf(a) - y1 * sinf(a), y2 = x * sinf(a) + y1 * cosf(a);
		x2 = (std::max)(0.0f, x2 + o.gap * Smooth(-0.5f, 1.5f, x2)); far_ = (std::max)(far_, x2);
		V3 q = { side * x2, back + 0.4f + o.depth + y2, ROOT_Z + o.height + z1 }; pts[i][k] = q;
	}
	sk.k = far_ / WING_K; sk.y = back + 1.2f + o.depth; sk.z = ROOT_Z + o.height;

	// ---- cut into pieces the game can take (1000 points, 2000 triangles) and add them to every level of detail
	auto add = [&](const std::string &name, const std::vector<V3> &v, const std::vector<float> &uv, const std::vector<int> &t, int part)
	{
		std::vector<V3> n(v.size()); for (size_t i = 0; i < n.size(); i++) n[i].x = n[i].y = n[i].z = 0;
		for (size_t i = 0; i + 2 < t.size(); i += 3)
		{
			V3 c = Cross(v[t[i + 1]] - v[t[i]], v[t[i + 2]] - v[t[i]]); if (c.y < 0) { c.x = -c.x; c.y = -c.y; c.z = -c.z; }		// lit from behind on both sides
			for (int k = 0; k < 3; k++) { V3 &q = n[t[i + k]]; q.x += c.x; q.y += c.y; q.z += c.z; }
		}
		std::map<std::pair<int, std::pair<int, int> >, V3> same;		// points in one spot share their light
		auto key = [&](const V3 &a) { return std::make_pair((int)floorf(a.x * 100 + .5f), std::make_pair((int)floorf(a.y * 100 + .5f), (int)floorf(a.z * 100 + .5f))); };
		for (size_t i = 0; i < v.size(); i++) { std::map<std::pair<int, std::pair<int, int> >, V3>::iterator it = same.find(key(v[i])); if (it == same.end()) same[key(v[i])] = n[i]; else { it->second.x += n[i].x; it->second.y += n[i].y; it->second.z += n[i].z; } }
		for (size_t i = 0; i < v.size(); i++) { V3 q = same[key(v[i])]; float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z); if (l < 1e-9f) { q.x = q.z = 0; q.y = l = 1; } q.x /= l; q.y /= l; q.z /= l; n[i] = q; }
		int ix = (int)H.size(); Hier_t h; h.name = name; h.shader = "[nomaterial]"; h.flags = 0; h.si = 0; h.parent = torso; H.push_back(h); H[torso].kids.push_back(ix);
		std::string b = Surface(ix, v, n, uv, t, sk); for (size_t l = 0; l < lods.size(); l++) lods[l].push_back(b);
		R.surfaces.push_back(name); R.part.push_back(part); R.tris += (int)t.size() / 3; R.verts += (int)v.size();
	};
	std::set<std::string> names; for (size_t i = 0; i < H.size(); i++) names.insert(Low(H[i].name));
	int num = 0; auto fresh = [&]() { char t[32]; do sprintf(t, "clipwing_%d", num++); while (names.count(t)); return std::string(t); };
	for (size_t i = 0; i < parts.size(); i++)
	{
		std::vector<V3> v; std::vector<float> uv; std::vector<int> t; std::map<int, int> seen;
		for (size_t k = 0; k + 2 < tris[i].size(); k += 3)
		{
			if (v.size() > 990 || t.size() / 3 > 1950) { add(fresh(), v, uv, t, (int)i); v.clear(); uv.clear(); t.clear(); seen.clear(); }
			for (int c = 0; c < 3; c++)
			{
				int q = tris[i][k + c]; std::map<int, int>::iterator it = seen.find(q);
				if (it == seen.end()) { it = seen.insert(std::make_pair(q, (int)v.size())).first; v.push_back(pts[i][q]); uv.push_back(uvs[i][2 * q]); uv.push_back(uvs[i][2 * q + 1]); }
				t.push_back(it->second);
			}
		}
		if (!t.empty()) add(fresh(), v, uv, t, (int)i);
	}
	// some engines misdraw one corner of the last surface in the file as a thin string to the body, so the last one is a speck
	// inside the chest that the skins switch off
	{
		std::vector<V3> v(3); std::vector<float> uv(6, 0.0f); std::vector<int> t; for (int i = 0; i < 3; i++) { v[i].x = i == 1 ? .1f : 0; v[i].y = 0; v[i].z = i == 2 ? 45.1f : 45; t.push_back(i); }
		add("clipwing_end", v, uv, t, -1);
	}
	if (H.size() > 128) { char t[160]; sprintf(t, "With the wings this model has %d surfaces; the game shows at most 128 in a skin. Use a simpler wing model.", (int)H.size()); err = t; return false; }

	// ---- and the model together again
	std::string table, hier; int N = (int)H.size();
	for (int i = 0; i < N; i++)
	{
		PutI(table, 4 * N + (int)hier.size()); PutS(hier, H[i].name, 64); PutI(hier, H[i].flags); PutS(hier, H[i].shader, 64); PutI(hier, H[i].si); PutI(hier, H[i].parent); PutI(hier, (int)H[i].kids.size());
		for (size_t k = 0; k < H[i].kids.size(); k++) PutI(hier, H[i].kids[k]);
	}
	int oh = 164 + (int)table.size(), ol = oh + (int)hier.size(); std::string body;
	for (size_t l = 0; l < lods.size(); l++)
	{
		int start = ol + (int)body.size(), pos = 4 * N; std::string so, data;
		for (int i = 0; i < N; i++) { std::string b = lods[l][i]; int v = i, back2 = -(start + 4 + pos); memcpy(&b[4], &v, 4); memcpy(&b[8], &back2, 4); PutI(so, pos); data += b; pos += (int)b.size(); }
		PutI(body, 4 + (int)so.size() + (int)data.size()); body += so; body += data;
	}
	R.glm = glm.substr(0, 8); PutS(R.glm, newModel, 64); PutS(R.glm, newGla, 64); R.glm += glm.substr(136, 4);
	PutI(R.glm, (int)bones.size() + 6); PutI(R.glm, nl); PutI(R.glm, ol); PutI(R.glm, N); PutI(R.glm, oh); PutI(R.glm, ol + (int)body.size());
	R.glm += table; R.glm += hier; R.glm += body;
	return MakeGla(gla, cfg, sk, o, newGla, R.gla, err);
}
