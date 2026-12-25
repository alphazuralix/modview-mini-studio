// Filename:-	recolor_export.cpp
//
// Export of a recolor: composites the layers into new TGA textures, writes a matching shader + skin file and
// packs them into a NEW pk3 (the pk3 the model came from is never touched).
//

#include "stdafx.h"
#include "includes.h"
#include "model.h"
#include "textures.h"
#include "shader.h"
#include "recolor.h"
#include "edit_common.h"
#include "shaderfix.h"
#include "zlib/zlib.h"
#include <string>
#include <vector>
#include <set>
#include <map>
#include <algorithm>
#include <functional>

namespace {

std::string Low(const std::string &s)
{
	std::string r(s);
	for (size_t i = 0; i < r.size(); i++) r[i] = (char)tolower((unsigned char)r[i]);
	return r;
}

std::string Slashes(std::string s)
{
	for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/';
	return s;
}

std::string CleanSuffix(const char *p)
{
	std::string r;
	for (; p && *p; p++)
		if (isalnum((unsigned char)*p) || *p == '_' || *p == '-') r += (char)tolower((unsigned char)*p);
	return r;
}

// ---------------------------------------------------------------- minimal zip writer

struct ZipEntry_t
{
	std::string		name;
	unsigned long	crc;
	unsigned long	csize, usize, offset;
	unsigned short	method;
	bool			dir = false;	// a folder entry ("models/players/x/")
};

void W16(std::string &o, unsigned v) { o += (char)(v & 255); o += (char)((v >> 8) & 255); }
void W32(std::string &o, unsigned long v) { W16(o, (unsigned)(v & 0xFFFF)); W16(o, (unsigned)((v >> 16) & 0xFFFF)); }

// Writes to "<path>.tmp" and only puts it in place once it is complete, so a failed write never leaves a broken pk3
// behind (the game chokes on those) and never destroys a file that was there before.
class CZipWriter
{
public:
	FILE						*f;
	std::vector<ZipEntry_t>		entries;
	bool						ok;
	std::string					m_path, m_tmp;

	CZipWriter(const char *path) : ok(false), m_path(path), m_tmp(std::string(path) + ".tmp") { f = fopen(m_tmp.c_str(), "wb"); ok = f != NULL; }
	~CZipWriter()
	{
		if (f) { fclose(f); f = NULL; remove(m_tmp.c_str()); }		// not finished: throw the half-written file away
	}

	bool Add(const std::string &name, const void *data, unsigned long size)
	{
		if (!ok) return false;
		ZipEntry_t e;
		e.name = name;
		e.usize = size;
		e.crc = crc32(0L, Z_NULL, 0);
		if (size) e.crc = crc32(e.crc, (const Bytef *)data, size);
		e.offset = (unsigned long)ftell(f);

		std::vector<unsigned char> packed;
		e.method = 0;
		e.csize = size;
		if (size > 64)
		{
			z_stream zs;
			memset(&zs, 0, sizeof(zs));
			if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK)
			{
				packed.resize(size + size / 100 + 64);
				zs.next_in = (Bytef *)data; zs.avail_in = size;
				zs.next_out = &packed[0]; zs.avail_out = (uInt)packed.size();
				int r = deflate(&zs, Z_FINISH);
				if (r == Z_STREAM_END && zs.total_out < size)
				{
					e.method = 8;
					e.csize = zs.total_out;
					packed.resize(zs.total_out);
				}
				deflateEnd(&zs);
			}
		}

		std::string h;
		W32(h, 0x04034b50);
		W16(h, 20); W16(h, 0); W16(h, e.method);
		W16(h, 0); W16(h, 0x21);					// time 00:00, date 1980-01-01
		W32(h, e.crc); W32(h, e.csize); W32(h, e.usize);
		W16(h, (unsigned)name.size()); W16(h, 0);
		h += name;
		if (fwrite(h.data(), 1, h.size(), f) != h.size()) ok = false;
		if (e.method == 8) { if (fwrite(&packed[0], 1, packed.size(), f) != packed.size()) ok = false; }
		else if (size) { if (fwrite(data, 1, size, f) != size) ok = false; }
		entries.push_back(e);
		return ok;
	}

	bool Finish()
	{
		if (!ok) return false;
		// Folder entries ("models/", "models/players/", "models/players/<name>/" ...): the game lists a pk3's folders
		// only from these (FS_ListFilteredFiles matches names ending in '/'), so without them a model folder that only
		// this pk3 has never shows in the character menu.
		{
			std::set<std::string> have, dirs;
			for (size_t i = 0; i < entries.size(); i++) have.insert(Low(entries[i].name));
			for (size_t i = 0; i < entries.size(); i++)
				for (size_t s = entries[i].name.find('/'); s != std::string::npos; s = entries[i].name.find('/', s + 1))
				{
					std::string d = entries[i].name.substr(0, s + 1);
					if (!have.count(Low(d))) dirs.insert(d);
				}
			for (std::set<std::string>::const_iterator it = dirs.begin(); it != dirs.end() && ok; ++it)
				if (!have.count(Low(*it))) { Add(*it, "", 0); have.insert(Low(*it)); entries.back().dir = true; }
		}
		unsigned long cdStart = (unsigned long)ftell(f);
		std::string cd;
		for (size_t i = 0; i < entries.size(); i++)
		{
			const ZipEntry_t &e = entries[i];
			W32(cd, 0x02014b50);
			W16(cd, 20); W16(cd, 20); W16(cd, 0); W16(cd, e.method);
			W16(cd, 0); W16(cd, 0x21);
			W32(cd, e.crc); W32(cd, e.csize); W32(cd, e.usize);
			W16(cd, (unsigned)e.name.size()); W16(cd, 0); W16(cd, 0); W16(cd, 0); W16(cd, 0);
			W32(cd, e.dir ? 0x10 : 0);		// external attributes: MS-DOS folder flag for folder entries
			W32(cd, e.offset);
			cd += e.name;
		}
		std::string end;
		W32(end, 0x06054b50);
		W16(end, 0); W16(end, 0);
		W16(end, (unsigned)entries.size()); W16(end, (unsigned)entries.size());
		W32(end, (unsigned long)cd.size());
		W32(end, cdStart);
		W16(end, 0);
		if (fwrite(cd.data(), 1, cd.size(), f) != cd.size()) ok = false;
		if (fwrite(end.data(), 1, end.size(), f) != end.size()) ok = false;
		if (fclose(f) != 0) ok = false;
		f = NULL;
		if (ok && !::MoveFileExA(m_tmp.c_str(), m_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = false;
		if (!ok) remove(m_tmp.c_str());
		return ok;
	}
};

// 32 bit uncompressed TGA (bottom-up, the most widely accepted layout). src is RGBA, top row first.
std::string MakeTGA(const std::vector<unsigned char> &rgba, int w, int h)
{
	std::string o;
	unsigned char hdr[18] = {0};
	hdr[2] = 2;
	hdr[12] = (unsigned char)(w & 255); hdr[13] = (unsigned char)(w >> 8);
	hdr[14] = (unsigned char)(h & 255); hdr[15] = (unsigned char)(h >> 8);
	hdr[16] = 32;
	hdr[17] = 8;			// 8 alpha bits, origin bottom-left
	o.assign((const char *)hdr, 18);
	o.resize(18 + (size_t)w * h * 4);
	char *d = &o[18];
	for (int y = h - 1; y >= 0; y--)
	{
		const unsigned char *row = &rgba[(size_t)y * w * 4];
		for (int x = 0; x < w; x++, d += 4)
		{
			d[0] = (char)row[x*4 + 2]; d[1] = (char)row[x*4 + 1]; d[2] = (char)row[x*4 + 0]; d[3] = (char)row[x*4 + 3];
		}
	}
	return o;
}

// in a copy of the shader text, swap every reference to a recolored texture for its new name
std::string RewriteShaderBlock(const std::string &block, const std::map<std::string, std::string> &texMap)
{
	std::string low = Low(block), out;
	size_t i = 0;
	while (i < block.size())
	{
		bool bHit = false;
		for (std::map<std::string, std::string>::const_iterator it = texMap.begin(); it != texMap.end(); ++it)
		{
			const std::string &t = it->first;
			if (low.compare(i, t.size(), t) != 0) continue;
			// must be a whole path: preceded by whitespace/quote, followed by an extension, whitespace or end
			if (i > 0 && !isspace((unsigned char)low[i-1]) && low[i-1] != '"') continue;
			size_t j = i + t.size();
			bool bExt = false;
			if (j < low.size() && low[j] == '.')
			{
				size_t k = j + 1;
				while (k < low.size() && isalnum((unsigned char)low[k])) k++;
				j = k; bExt = true;
			}
			if (j < low.size() && !isspace((unsigned char)low[j]) && low[j] != '"') continue;
			out += it->second;
			if (bExt) out += ".tga";
			i = j; bHit = true;
			break;
		}
		if (!bHit) { out += block[i]; i++; }
	}
	return out;
}

}	// anonymous namespace


std::string Recolor_ModelFolder(void)
{
	std::string p = Slashes(Model_GetFilename(Model_GetPrimaryHandle()));
	size_t n = p.find_last_of('/');
	return n == std::string::npos ? std::string("models/players") : p.substr(0, n);
}

// The files a recolor turns into: the recolored textures (TGA, renamed <texture>_<suffix>), copies of the shaders that
// use them (shaders/<model>_<suffix>.shader), the skin <psSkinBase>.skin (every surface as the current skin has it,
// recolored ones on the new textures/shaders), the menu picture and the layers file.
// A metallic, glossy version of a shader block for one recolored texture: keeps what the block has (both sides,
// cut-outs ...) and adds a chrome reflection (the game's own env_chrome, multiplied in so the color stays) and a strong
// specular shine, unless it has them already. No block: a plain base stage plus the two.
static std::string MetallicBlock(std::string block, const std::string &tex)
{
	if (block.empty()) block = "{\n\t{\n\t\tmap " + tex + "\n\t\trgbGen lightingDiffuse\n\t}\n}";
	std::string low = Low(block), add;
	if (low.find("tcgen environment") == std::string::npos)
		add += "\t{\n\t\tmap textures/common/env_chrome\n\t\tblendFunc GL_DST_COLOR GL_SRC_COLOR\n\t\ttcGen environment\n\t}\n";
	if (low.find("lightingspecular") == std::string::npos)
		add += "\t{\n\t\tmap " + tex + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\talphaGen lightingSpecular\n\t}\n";
	size_t close = block.find_last_of('}');
	if (close != std::string::npos && !add.empty()) block.insert(close, add);
	return block;
}

// ---- the effects (fire, electric aura). Both are extra stages on the part's shader, so they show in game only and
// need dynamic glow on (r_DynamicGlow 1) for the light to bloom past the outline, which is what makes it an aura.
// Pictures they use are made here and shipped in the pk3: a white rim gradient (tinted per stage), a tileable fire
// in the skin's two colours and tileable white lightning. Fire and lightning are laid over the body by position
// (tcGen vector: across from the model's x/y, up from its z), not by the texture layout, so the flames rise.

void RecolorFx_Defaults(int type, RecolorFx_t &fx)
{
	fx.type = type;
	const unsigned char fire[6] = { 255, 100, 15, 255, 215, 90 }, elec[6] = { 90, 185, 255, 255, 200, 70 };
	const unsigned char *c = type == RECOLOR_FX_ELECTRIC ? elec : fire;
	for (int i = 0; i < 3; i++) { fx.c1[i] = c[i]; fx.c2[i] = c[3 + i]; }
}

static float FxHash(int x, int y, int seed)
{
	unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)seed * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return ((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

// smooth value noise that wraps every px cells across and py cells down
static float FxNoise(float x, float y, int px, int py, int seed)
{
	int x0 = (int)floorf(x), y0 = (int)floorf(y);
	float fx = x - x0, fy = y - y0;
	fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
	auto at = [&](int cx, int cy) { return FxHash(((cx % px) + px) % px, ((cy % py) + py) % py, seed); };
	float a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * fx;
	float b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * fx;
	return a + (b - a) * fy;
}

static std::string FxRimTGA(void)
{
	const int S = 128;
	std::vector<unsigned char> px((size_t)S * S * 4);
	for (int y = 0; y < S; y++)
		for (int x = 0; x < S; x++)
		{
			float dx = (x + 0.5f) / S * 2 - 1, dy = (y + 0.5f) / S * 2 - 1, d = sqrtf(dx * dx + dy * dy);
			float t = d < 0.6f ? 0.0f : d > 0.97f ? 1.0f : (d - 0.6f) / 0.37f;
			t = t * t * (3 - 2 * t);
			unsigned char *p = &px[((size_t)y * S + x) * 4];
			p[0] = p[1] = p[2] = (unsigned char)(255 * t); p[3] = 255;
		}
	return MakeTGA(px, S, S);
}

// tall flame tongues on black, tileable, coloured dark c1 -> c1 -> c2 -> near white at the hottest
static std::string FxFireTGA(const unsigned char *c1, const unsigned char *c2)
{
	const int S = 256;
	std::vector<unsigned char> px((size_t)S * S * 4);
	for (int y = 0; y < S; y++)
		for (int x = 0; x < S; x++)
		{
			// wispy tongues: ridged noise, tall cells, pushed sideways by a slower noise so the strands curl
			float u = (float)x / S, v = (float)y / S, w = 0, n = 0, amp = 0.5f, sum = 0;
			for (int o = 0, c = 4; o < 3; o++, c *= 2, amp *= 0.5f) { w += amp * FxNoise(u * c, v * c, c, c, 50 + o); sum += amp; }
			w /= sum; u += 0.25f * (w - 0.5f); if (u < 0) u += 1; if (u >= 1) u -= 1;
			amp = 0.5f; sum = 0;
			for (int o = 0, cx = 8, cy = 2; o < 5; o++, cx *= 2, cy *= 2, amp *= 0.5f) { n += amp * (1 - fabsf(2 * FxNoise(u * cx, v * cy, cx, cy, 60 + o) - 1)); sum += amp; }
			n /= sum;
			float t = (n - 0.53f) / 0.37f; t = t < 0 ? 0 : t > 1 ? 1 : t;
			t = t * t * (3 - 2 * t);
			float r, g, b;
			if (t < 0.45f)		{ float k = t / 0.45f; r = c1[0] * 0.55f * k; g = c1[1] * 0.55f * k; b = c1[2] * 0.55f * k; }
			else if (t < 0.75f)	{ float k = (t - 0.45f) / 0.3f; r = c1[0] * (0.55f + 0.45f * k); g = c1[1] * (0.55f + 0.45f * k); b = c1[2] * (0.55f + 0.45f * k); }
			else				{ float k = (t - 0.75f) / 0.25f; r = c1[0] + (c2[0] - c1[0]) * k; g = c1[1] + (c2[1] - c1[1]) * k; b = c1[2] + (c2[2] - c1[2]) * k;
								  if (k > 0.7f) { float w = (k - 0.7f) / 0.3f * 0.35f; r += (255 - r) * w; g += (255 - g) * w; b += (255 - b) * w; } }
			unsigned char *p = &px[((size_t)y * S + x) * 4];
			p[0] = (unsigned char)r; p[1] = (unsigned char)g; p[2] = (unsigned char)b; p[3] = 255;
		}
	return MakeTGA(px, S, S);
}

// white forked bolts with a soft halo on black, tileable
static std::string FxLightningTGA(void)
{
	const int S = 256;
	std::vector<float> buf((size_t)S * S, 0.0f);
	unsigned seed = 12345;
	auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
	auto segment = [&](float x0, float y0, float x1, float y1, float w)
	{
		int bx0 = (int)floorf(min(x0, x1)) - 9, bx1 = (int)ceilf(max(x0, x1)) + 9, by0 = (int)floorf(min(y0, y1)) - 9, by1 = (int)ceilf(max(y0, y1)) + 9;
		float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
		for (int y = by0; y <= by1; y++)
			for (int x = bx0; x <= bx1; x++)
			{
				float t = l2 > 0 ? ((x - x0) * dx + (y - y0) * dy) / l2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
				float ex = x - (x0 + t * dx), ey = y - (y0 + t * dy), d2 = ex * ex + ey * ey;
				float val = w * (expf(-d2 / (2 * 1.1f * 1.1f)) + 0.35f * expf(-d2 / (2 * 3.5f * 3.5f)));
				float &b = buf[(size_t)(((y % S) + S) % S) * S + (((x % S) + S) % S)];
				if (val > b) b = val;
			}
	};
	std::function<void(float, float, float, float, float, int)> bolt = [&](float x, float y, float dir, float len, float w, int depth)
	{
		float ang = dir;
		for (float done = 0; done < len; done += 4)
		{
			ang = dir + (ang - dir) * 0.5f + (rnd() - 0.5f) * 1.4f;
			float nx = x + cosf(ang) * 4, ny = y + sinf(ang) * 4;
			segment(x, y, nx, ny, w);
			if (depth < 2 && rnd() < 0.07f) bolt(nx, ny, ang + (rnd() < 0.5f ? -0.8f : 0.8f), len * (0.2f + 0.25f * rnd()), w * 0.65f, depth + 1);
			x = nx; y = ny;
		}
	};
	for (int i = 0; i < 6; i++) bolt(rnd() * S, rnd() * S, rnd() * 6.2832f, 110 + rnd() * 110, 1.0f, 0);
	std::vector<unsigned char> px((size_t)S * S * 4);
	for (size_t i = 0; i < buf.size(); i++) { unsigned char v = (unsigned char)(255 * min(1.0f, buf[i])); px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = v; px[i * 4 + 3] = 255; }
	return MakeTGA(px, S, S);
}

std::string RecolorFx_RimTGA(void) { return FxRimTGA(); }
std::string RecolorFx_LightningTGA(void) { return FxLightningTGA(); }
std::string RecolorFx_FireTGA(const unsigned char *c1, const unsigned char *c2) { return FxFireTGA(c1, c2); }

// adds stages to the end of a shader block, as many as fit in the game's 8 per shader, in the order given
static std::string FxAddStages(std::string block, const std::vector<std::string> &stages)
{
	int depth = 0, n = 0;
	for (size_t i = 0; i < block.size(); i++) { if (block[i] == '{') { if (++depth == 2) n++; } else if (block[i] == '}') depth--; }
	std::string add;
	for (size_t i = 0; i < stages.size() && n < 8; i++, n++) add += stages[i];
	size_t close = block.find_last_of('}');
	if (close != std::string::npos) block.insert(close, add);
	return block;
}

static std::string FxColour(const unsigned char *c)
{
	char s[64]; sprintf(s, "( %.3f %.3f %.3f )", c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f);
	return s;
}

// Fire: the part's own colour glows with a slow pulse, a flickering outline in the flame colour, and two layers of
// flames rising over the body at different sizes and speeds
static std::string FireBlock(std::string block, const std::string &tex, const std::string &rim, const std::string &fire, const RecolorFx_t &fx)
{
	if (block.empty()) block = "{\n\t{\n\t\tmap " + tex + "\n\t\trgbGen lightingDiffuse\n\t}\n}";
	std::vector<std::string> st;	// most important first: what doesn't fit in the 8 stages is left out
	st.push_back("\t{\n\t\tmap " + fire + "\n\t\tblendFunc GL_ONE GL_ONE\n\t\tglow\n\t\ttcGen vector ( 0.025 0.03 0 ) ( 0 0 -0.02 )\n"
				 "\t\ttcMod turb 0 0.03 0 0.35\n\t\ttcMod scroll 0.02 0.75\n\t}\n");
	st.push_back("\t{\n\t\tmap " + rim + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\tglow\n\t\ttcGen environment\n\t\trgbGen const " + FxColour(fx.c1) + "\n\t\talphaGen wave noise 0.85 0.15 0 3\n\t}\n");
	st.push_back("\t{\n\t\tmap " + fire + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\tglow\n\t\ttcGen vector ( -0.04 0.035 0 ) ( 0.004 0 -0.032 )\n"
				 "\t\ttcMod turb 0 0.04 0.3 0.5\n\t\ttcMod scroll -0.03 1.15\n\t\talphaGen wave noise 0.7 0.3 0 2\n\t}\n");
	st.push_back("\t{\n\t\tmap " + tex + "\n\t\tblendFunc GL_ONE GL_ONE\n\t\tglow\n\t\trgbGen wave sin 0.4 0.2 0 0.7\n\t}\n");
	return FxAddStages(block, st);
}

// Electric aura: two glowing outlines (c1 flickering, c2 breathing in and out) and two sets of bolts in the two
// colours crawling over the body in different directions, flashing on and off
static std::string ElectricBlock(std::string block, const std::string &tex, const std::string &rim, const std::string &bolts, const RecolorFx_t &fx)
{
	if (block.empty()) block = "{\n\t{\n\t\tmap " + tex + "\n\t\trgbGen lightingDiffuse\n\t}\n}";
	std::vector<std::string> st;
	st.push_back("\t{\n\t\tmap " + rim + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\tglow\n\t\ttcGen environment\n\t\trgbGen const " + FxColour(fx.c1) + "\n\t\talphaGen wave noise 0.8 0.2 0 5\n\t}\n");
	st.push_back("\t{\n\t\tmap " + bolts + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\tglow\n\t\ttcGen vector ( 0.02 0.025 0 ) ( 0 0.006 -0.022 )\n"
				 "\t\ttcMod scroll 0.9 -1.3\n\t\trgbGen const " + FxColour(fx.c1) + "\n\t\talphaGen wave noise 0.55 0.9 0 9\n\t}\n");
	st.push_back("\t{\n\t\tmap " + bolts + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\tglow\n\t\ttcGen vector ( -0.024 0.018 0 ) ( 0.005 0 -0.017 )\n"
				 "\t\ttcMod scroll -1.1 0.7\n\t\trgbGen const " + FxColour(fx.c2) + "\n\t\talphaGen wave noise 0.45 0.9 0.5 7\n\t}\n");
	st.push_back("\t{\n\t\tmap " + rim + "\n\t\tblendFunc GL_SRC_ALPHA GL_ONE\n\t\tglow\n\t\ttcGen environment\n\t\ttcMod stretch sin 0.93 0.05 0 1.3\n\t\trgbGen const " + FxColour(fx.c2) + "\n\t\talphaGen wave sin 0.5 0.25 0 1.3\n\t}\n");
	return FxAddStages(block, st);
}

bool Recolor_BuildFiles(const char *psSuffix, const char *psSkinBase, const std::string *pIconJpg, bool bLayers,
						FileBundle_t &files, std::string &report, bool bMetallic, const RecolorFx_t *pFx)
{
	RecolorFx_t fx; if (pFx) fx = *pFx;
	const bool bFx = fx.type != RECOLOR_FX_NONE;
	const std::string fxFolder = Recolor_ModelFolder();
	const std::string rimTex = fxFolder + "/ministudio_fx_rim", boltTex = fxFolder + "/ministudio_lightning";
	const std::string fireTex = fxFolder + "/ministudio_fire_" + CleanSuffix(psSuffix);
	auto effects = [&](std::string blk, const std::string &tex) -> std::string
	{
		if (bMetallic) blk = MetallicBlock(blk, tex);
		if (fx.type == RECOLOR_FX_FIRE) blk = FireBlock(blk, tex, rimTex, fireTex, fx);
		if (fx.type == RECOLOR_FX_ELECTRIC) blk = ElectricBlock(blk, tex, rimTex, boltTex, fx);
		return blk;
	};
	files.clear();
	std::string suffix = CleanSuffix(psSuffix);
	if (suffix.empty()) { report = "The name needs at least one letter or digit."; return false; }

	const std::vector<RecolorSurface_t> &surfs = Recolor_Surfaces();
	if (surfs.empty()) { report = "No model is loaded."; return false; }
	if (RecolorLayers_Count() == 0) { report = "There are no layers to export."; return false; }

	// textures that actually change
	std::vector<std::string> all = Recolor_ModelTextures(), affected;
	for (size_t t = 0; t < all.size(); t++)
		for (int l = 0; l < RecolorLayers_Count(); l++)
		{
			RecolorLayer_t *L = RecolorLayers_Get(l);
			if (L->visible && Recolor_LayerAffects(*L, all[t])) { affected.push_back(all[t]); break; }
		}
	if (affected.empty()) { report = "None of the visible layers changes any texture of this model."; return false; }

	std::map<std::string, std::string> texMap;	// old texture path -> new texture path (no extension)
	for (size_t t = 0; t < affected.size(); t++) texMap[affected[t]] = affected[t] + "_" + suffix;

	std::string folder = Recolor_ModelFolder();
	int nTex = 0;
	std::string log;

	// 1. textures
	for (size_t t = 0; t < affected.size(); t++)
	{
		std::vector<unsigned char> px;
		int w = 0, h = 0;
		if (!Recolor_GetTexturePixels(affected[t], true, px, w, h)) { log += "  skipped (could not read): " + affected[t] + "\n"; texMap.erase(affected[t]); continue; }
		files.push_back(std::make_pair(texMap[affected[t]] + ".tga", MakeTGA(px, w, h)));
		nTex++;
	}
	if (nTex == 0) { report = "No texture could be read."; files.clear(); return false; }

	// 2. shaders: one new shader per original shader that touches a recolored texture
	std::map<std::string, std::string> shaderMap;		// old shader name -> new shader name
	std::string shaderFile;
	int nShaders = 0;
	for (size_t s = 0; s < surfs.size(); s++)
	{
		const RecolorSurface_t &rs = surfs[s];
		bool bTouches = false;
		for (size_t t = 0; t < rs.textures.size(); t++) if (texMap.count(rs.textures[t])) bTouches = true;
		if (!bTouches || rs.shader == "*off" || shaderMap.count(rs.shader)) continue;

		std::string block;
		if (Shader_GetBlockText(rs.shader.c_str(), block))
		{
			// a real shader (specular, glow, ...): copy it under a new name, pointing at the new texture(s). The name
			// drops any extension the skin line had ("torso_timeline.tga"): the game strips from the last dot, so
			// "torso_timeline.tga_blue" would bring back the original shader
			std::string base = rs.shader;
			{ size_t d = base.find_last_of('.'), sl = base.find_last_of('/'); if (d != std::string::npos && (sl == std::string::npos || d > sl)) base.erase(d); }
			std::string newName = base + "_" + suffix;
			std::string newBlock = RewriteShaderBlock(block, texMap);
			if (bMetallic || bFx)
			{
				std::string t = texMap.count(rs.shader) ? texMap[rs.shader] : (rs.textures.empty() || !texMap.count(rs.textures[0])) ? newName : texMap[rs.textures[0]];
				newBlock = effects(newBlock, t);
			}
			shaderFile += newName + "\n" + newBlock + "\n\n";
			shaderMap[rs.shader] = newName;
			nShaders++;
		}
		else if (ShaderFix_BlockFor(rs.shader, texMap.count(rs.shader) ? texMap[rs.shader] : (rs.textures.empty() || !texMap.count(rs.textures[0])) ? rs.shader : texMap[rs.textures[0]], block))
		{
			// no shader of its own, but a shader fix for this mesh covers the texture (e.g. both sides drawn, so sleeves
			// and capes don't vanish): the new texture gets that shader, metallic on top if asked for
			std::string t = texMap.count(rs.shader) ? texMap[rs.shader] : (rs.textures.empty() || !texMap.count(rs.textures[0])) ? rs.shader : texMap[rs.textures[0]];
			std::string tNoExt = t; size_t d = tNoExt.find_last_of('.'); if (d != std::string::npos && d > tNoExt.find_last_of('/')) tNoExt.erase(d);
			if (shaderFile.find("\n" + tNoExt + "\n") == std::string::npos)
			{
				if (!ShaderFix_BlockFor(rs.shader, tNoExt, block)) block.clear();
				shaderFile += tNoExt + "\n" + effects(block, tNoExt) + "\n\n";
				nShaders++;
			}
			shaderMap[rs.shader] = tNoExt;
		}
		else if (bMetallic || bFx)
		{
			// no shader yet: make one named after the new texture, so the skin can keep pointing at that name
			std::string t = texMap.count(rs.shader) ? texMap[rs.shader] : (rs.textures.empty() || !texMap.count(rs.textures[0])) ? rs.shader : texMap[rs.textures[0]];
			std::string tNoExt = t; size_t d = tNoExt.find_last_of('.'); if (d != std::string::npos && d > tNoExt.find_last_of('/')) tNoExt.erase(d);
			if (!shaderFile.empty() && shaderFile.find("\n" + tNoExt + "\n") != std::string::npos) { shaderMap[rs.shader] = tNoExt; continue; }
			shaderFile += tNoExt + "\n" + effects("", tNoExt) + "\n\n";
			shaderMap[rs.shader] = tNoExt;
			nShaders++;
		}
		else
		{
			// no shader definition: the skin entry is just a texture path, so name the new texture directly
			shaderMap[rs.shader] = texMap.count(rs.shader) ? texMap[rs.shader]
								 : (rs.textures.empty() || !texMap.count(rs.textures[0])) ? rs.shader : texMap[rs.textures[0]];
		}
	}
	if (!shaderFile.empty())
		files.push_back(std::make_pair("shaders/" + Low(folder.substr(folder.find_last_of('/') + 1)) + "_" + suffix + ".shader", shaderFile));

	// 3. the skin: every surface keeps what the current skin gives it, recolored ones point at the new shader
	std::string skin;
	for (size_t s = 0; s < surfs.size(); s++)
	{
		const RecolorSurface_t &rs = surfs[s];
		std::string sh = rs.shader;
		std::map<std::string, std::string>::const_iterator it = shaderMap.find(sh);
		if (it != shaderMap.end()) sh = it->second;
		skin += rs.name + "," + sh + "\r\n";
	}
	std::string skinBase = psSkinBase && psSkinBase[0] ? psSkinBase : ("model_" + suffix);
	files.push_back(std::make_pair(folder + "/" + skinBase + ".skin", skin));

	// 4. the character menu picture (icon_<skin>.jpg, named after the skin file)
	if (pIconJpg && !pIconJpg->empty())
		files.push_back(std::make_pair(folder + "/icon_" + skinBase.substr(skinBase.compare(0, 6, "model_") == 0 ? 6 : 0) + ".jpg", *pIconJpg));

	// 5. the layers themselves, so the recolor can be reopened and tweaked later
	if (bLayers) files.push_back(std::make_pair(folder + "/" + skinBase + ".mvrecolor", Recolor_LayersText()));
	if (fx.type == RECOLOR_FX_FIRE || fx.type == RECOLOR_FX_ELECTRIC) files.push_back(std::make_pair(rimTex + ".tga", FxRimTGA()));
	if (fx.type == RECOLOR_FX_FIRE) files.push_back(std::make_pair(fireTex + ".tga", FxFireTGA(fx.c1, fx.c2)));
	if (fx.type == RECOLOR_FX_ELECTRIC) files.push_back(std::make_pair(boltTex + ".tga", FxLightningTGA()));

	char sNum[128];
	sprintf(sNum, "%d texture(s), %d shader(s), 1 skin%s", nTex, nShaders, pIconJpg && !pIconJpg->empty() ? ", 1 menu picture" : "");
	report = std::string(sNum) + (log.empty() ? "" : "\n" + log);
	return true;
}

// ---------------------------------------------------------------- shared with the skin / shader editors (edit_common.h)

bool Zip_WriteFiles(const char *psPath, const FileBundle_t &filesIn, std::string &err)
{
	// every model_ skin in it gets a menu picture if it has none (Settings > Saving), before the file is opened
	FileBundle_t files(filesIn);
	MenuIcons_AddMissing(files);
	unsigned long long uTotal = 0;
	for (size_t i = 0; i < files.size(); i++) uTotal += files[i].second.size() + 2 * files[i].first.size() + 100;
	if (files.size() > 65535 || uTotal > 0x7FFFFFFFull) { err = "That is too much for one pk3 (at most 65,535 files and 2 GB). Make several smaller ones."; return false; }
	CZipWriter zip(psPath);
	if (!zip.ok) { err = std::string("Could not create ") + psPath; return false; }
	for (size_t i = 0; i < files.size(); i++)
		if (!zip.Add(files[i].first, files[i].second.data(), (unsigned long)files[i].second.size())) { err = "Writing the pk3 failed."; return false; }
	if (!zip.Finish()) { err = "Writing the pk3 failed (disk full or no permission?)."; return false; }
	return true;
}

std::string Tga_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h)
{
	return MakeTGA(rgba, w, h);
}
