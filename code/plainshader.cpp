// Filename:-	plainshader.cpp
//
// Plain-words shaders. The text is cut into short phrases (lines, commas, "and"); each phrase names an effect, or only
// describes the one before it ("glow around the body, blue, slow pulse"). Every word that isn't known is reported, so the
// user sees what was not used, and near misses ("lightening", "eletric") are read as the word they look like.
//
#include "plainshader.h"
#include <map>
#include <algorithm>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

namespace {

typedef std::string S;

enum Eff { E_NONE, E_AURA, E_GLOW, E_BOLTS, E_FIRE, E_SHINE, E_CHROME, E_CLEAR, E_CUT, E_BOTH, E_TINT, E_DARK, E_LIGHT, E_UNLIT, E_RIPPLE, E_MOVE, E_PLAYER };
enum Kind { K_EFFECT, K_COLOUR, K_STRENGTH, K_SPEED, K_DIR, K_PULSE, K_FLICKER, K_AROUND, K_SHADE, K_FILL, K_NOT, K_VERY, K_BASE, K_NAME, K_PLAYER, K_TINT, K_LESS };

struct Word { Kind kind; int a; float f; unsigned rgb; };

const std::map<S, Word> &Words(void)
{
	static std::map<S, Word> w;
	if (!w.empty()) return w;
	auto many = [&](const char *list, Kind k, int a = 0, float f = 0) { S t; for (const char *p = list; ; p++) { if (*p && *p != ' ') t += *p; else { if (!t.empty()) { Word x = { k, a, f, 0 }; w[t] = x; } t.clear(); if (!*p) break; } } };
	many("glow glows glowing shining lit", K_EFFECT, E_GLOW);
	many("aura halo outline outlined outlines rim", K_EFFECT, E_AURA);
	many("around edge edges border silhouette", K_AROUND);
	many("electric electricity electrical lightning bolt bolts spark sparks sparking sparkle thunder arcs", K_EFFECT, E_BOLTS);
	many("fire flame flames flaming burning burn burns fiery", K_EFFECT, E_FIRE);
	many("shiny shine shines glossy gloss polished highlight highlights specular wet", K_EFFECT, E_SHINE);
	many("chrome mirror mirrored metal metallic reflection reflections reflective reflecting", K_EFFECT, E_CHROME);
	many("see-through seethrough transparent transparency translucent ghost ghostly glass", K_EFFECT, E_CLEAR);
	many("cutout cut-out cut holes hole", K_EFFECT, E_CUT);
	many("both-sides two-sided twosided double-sided doublesided", K_EFFECT, E_BOTH);
	many("tint tinted dye dyed paint painted recolor recolour coloured colored", K_TINT, E_TINT);
	many("darker darken", K_EFFECT, E_DARK);
	many("brighter lighter brighten lighten", K_EFFECT, E_LIGHT);
	many("unlit fullbright always-bright", K_EFFECT, E_UNLIT);
	many("ripple ripples rippling wave waves waving wavy wobble wobbles flutter flutters fluttering cloth breathe", K_EFFECT, E_RIPPLE);
	many("move moves moving scroll scrolls scrolling flow flows flowing slide slides sliding rise rising", K_EFFECT, E_MOVE);
	many("pulse pulses pulsing pulsating throb throbbing breathing fade fades fading", K_PULSE);
	many("flicker flickers flickering flash flashes flashing blink blinks blinking crackle crackling", K_FLICKER);
	many("faint barely", K_STRENGTH, 0, 0.2f); many("soft softly subtle weak gentle gently slight slightly little bit", K_STRENGTH, 0, 0.4f);
	many("medium normal", K_STRENGTH, 0, 0.7f); many("strong strongly bright brightly intense heavy powerful", K_STRENGTH, 0, 1.0f);
	many("slow slowly calm", K_SPEED, 0, 0.45f); many("fast quick quickly rapid rapidly", K_SPEED, 0, 2.2f);
	many("up upward upwards", K_DIR, 0); many("down downward downwards", K_DIR, 1); many("left", K_DIR, 2); many("right", K_DIR, 3);
	many("very really super", K_VERY); many("no not without never remove", K_NOT); many("less", K_LESS);
	many("texture picture image map skin", K_BASE); many("name named shader called", K_NAME); many("player player's team menu", K_PLAYER);
	many("dark deep", K_SHADE, 0); many("light pale pastel", K_SHADE, 1); many("neon hot vivid", K_SHADE, 2);
	many("a an the it its it's itself is be to of on in my this that body model character everything whole all over with some make makes give add want i please "
		 "like looks look color colour colors colours surface part parts from at for effect effects have has should so then also through side inside out visible "
		 "something using use same way per second time times again just more material armor armour player-model", K_FILL);
	static const struct { const char *n; unsigned c; } C[] = {
		{"red",0xff1c12},{"crimson",0xc80f28},{"scarlet",0xff2a10},{"blood",0x96000a},{"orange",0xff6a0f},{"amber",0xffa014},{"gold",0xffbe3c},{"golden",0xffbe3c},
		{"yellow",0xffe632},{"lime",0xa0ff28},{"green",0x32ff46},{"emerald",0x14c85a},{"mint",0x8cffc8},{"teal",0x14b4a0},{"turquoise",0x32e6d2},{"cyan",0x32f0ff},
		{"aqua",0x32f0ff},{"sky",0x50b9ff},{"blue",0x2850ff},{"navy",0x142878},{"indigo",0x4628dc},{"violet",0x9646ff},{"purple",0x962dff},{"magenta",0xff28dc},
		{"pink",0xff64be},{"rose",0xff5a82},{"brown",0x82501e},{"bronze",0xc8823c},{"copper",0xdc7846},{"silver",0xc8d2dc},{"platinum",0xd7dce6},{"white",0xffffff},
		{"grey",0x8c8c8c},{"gray",0x8c8c8c},{"black",0x0a0a0a},{"ice",0xb4e6ff} };
	for (size_t i = 0; i < sizeof(C) / sizeof(C[0]); i++) { Word x = { K_COLOUR, 0, 0, C[i].c }; w[C[i].n] = x; }
	return w;
}

// how many letters apart two words are (swapped neighbours count as one)
int Apart(const S &a, const S &b)
{
	std::vector<std::vector<int> > d(a.size() + 1, std::vector<int>(b.size() + 1));
	for (size_t i = 0; i <= a.size(); i++) for (size_t j = 0; j <= b.size(); j++)
	{
		if (!i || !j) { d[i][j] = (int)(i + j); continue; }
		int c = a[i-1] == b[j-1] ? 0 : 1, m = (std::min)((std::min)(d[i-1][j] + 1, d[i][j-1] + 1), d[i-1][j-1] + c);
		if (i > 1 && j > 1 && a[i-1] == b[j-2] && a[i-2] == b[j-1]) m = (std::min)(m, d[i-2][j-2] + 1);
		d[i][j] = m;
	}
	return d[a.size()][b.size()];
}

struct Item
{
	Eff e; std::vector<unsigned> col; std::vector<S> called; float strength, speed; int dir; bool pulse, flicker, player; S pic; bool on;
	Item() : e(E_NONE), strength(-1), speed(1), dir(-1), pulse(false), flicker(false), player(false), on(true) {}
};

S Num(float f) { char t[32]; sprintf(t, "%.3f", f); S s = t; while (s.size() > 1 && s[s.size()-1] == '0') s.erase(s.size()-1); if (s[s.size()-1] == '.') s.erase(s.size()-1); return s == "-0" ? S("0") : s; }
S Rgb(unsigned c) { return "( " + Num(((c >> 16) & 255) / 255.0f) + " " + Num(((c >> 8) & 255) / 255.0f) + " " + Num((c & 255) / 255.0f) + " )"; }
// a colour to multiply a picture with: the same hue, but light enough that the picture still shows
S Tint(unsigned c)
{
	float v[3] = { ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f }, m = (std::max)(v[0], (std::max)(v[1], v[2])), k = 0.5f + 0.5f * m;
	S r = "("; for (int i = 0; i < 3; i++) r += " " + Num(m > 0 ? k * (0.15f + 0.85f * v[i] / m) : 0.3f);
	return r + " )";
}
S Hex(unsigned c) { char t[16]; sprintf(t, "%06x", c & 0xffffff); return t; }
void Shade(unsigned &c, int how)
{
	int v[3] = { (int)(c >> 16) & 255, (int)(c >> 8) & 255, (int)c & 255 };
	for (int i = 0; i < 3; i++) v[i] = how == 0 ? v[i] * 45 / 100 : how == 1 ? v[i] + (255 - v[i]) * 50 / 100 : v[i];
	if (how == 2) { int m = (std::max)(v[0], (std::max)(v[1], v[2])); if (m) for (int i = 0; i < 3; i++) v[i] = v[i] * 255 / m; }
	c = (v[0] << 16) | (v[1] << 8) | v[2];
}
S NoExt(const S &n) { size_t d = n.find_last_of('.'), s = n.find_last_of('/'); return d != S::npos && (s == S::npos || d > s) ? n.substr(0, d) : n; }
bool MovesPicture(Eff e) { return e == E_BOLTS || e == E_FIRE || e == E_GLOW; }
bool Lights(Eff e) { return e == E_AURA || e == E_GLOW || e == E_BOLTS || e == E_FIRE; }

const char *Name(Eff e)
{
	switch (e) { case E_AURA: return "glow around the body"; case E_GLOW: return "the texture glows"; case E_BOLTS: return "electric bolts"; case E_FIRE: return "fire";
	case E_SHINE: return "shiny highlights"; case E_CHROME: return "metal reflection"; case E_CLEAR: return "see-through"; case E_CUT: return "transparent parts of the texture cut out";
	case E_BOTH: return "visible from both sides"; case E_TINT: return "tint"; case E_DARK: return "darker"; case E_LIGHT: return "brighter"; case E_UNLIT: return "always fully lit";
	case E_RIPPLE: return "ripples"; case E_MOVE: return "the texture moves"; case E_PLAYER: return "takes the player's colour"; default: return ""; }
}

}	// namespace

PlainShader_t PlainShader_Translate(const std::string &wordsIn, const std::string &nameIn, const std::string &baseIn, const std::string &fxFolder)
{
	PlainShader_t R;
	S name = nameIn, base = NoExt(baseIn);
	std::vector<Item> items;
	S t = wordsIn;
	std::replace(t.begin(), t.end(), '\\', '/');

	// phrases made of several words become one
	{
		S low = t; for (size_t i = 0; i < low.size(); i++) low[i] = (char)tolower((unsigned char)low[i]);
		static const char *J[][2] = { {"see through","see-through"},{"cut out","cut-out"},{"both sides","both-sides"},{"two sided","two-sided"},{"two sides","both-sides"},{"double sided","double-sided"},
			{"always bright","always-bright"},{"full bright","fullbright"},{"fully lit","fullbright"},{"ignores light","fullbright"},{"in the dark","            "} };
		for (size_t j = 0; j < sizeof(J) / sizeof(J[0]); j++)
			for (size_t p; (p = low.find(J[j][0])) != S::npos; ) { size_t n = strlen(J[j][0]); low.replace(p, n, J[j][1]); t.replace(p, n, J[j][1]); }
	}

	size_t pos = 0;
	Item pending; bool bPending = false;		// words that came before the effect they describe ("blue and gold sparks")
	while (pos <= t.size())
	{
		size_t e = t.find('\n', pos); if (e == S::npos) e = t.size();
		S line = t.substr(pos, e - pos); pos = e + 1;
		size_t c = line.find("//"); if (c != S::npos) line.erase(c);
		int last = -1;							// the effect of this line that later words describe
		std::vector<S> tok; S cur;
		for (size_t i = 0; i <= line.size(); i++)
		{
			char ch = i < line.size() ? line[i] : ' ';
			bool dot = ch == '.' && i + 1 < line.size() && isalnum((unsigned char)line[i+1]) && !cur.empty();
			if (isspace((unsigned char)ch) || ch == ',' || ch == ';' || ch == ':' || ch == '!' || ch == '"' || ch == '(' || ch == ')' || ch == '+' || ch == '&' || (ch == '.' && !dot))
			{
				if (!cur.empty()) { tok.push_back(cur); cur.clear(); }
				if (ch == ',' || ch == ';' || ch == '.' || ch == '+' || ch == '&' || ch == ':') tok.push_back(",");
			}
			else cur += ch;
		}
		tok.push_back(",");

		Item now; bool bAny = false, bNot = false, bVery = false, bAround = false, bPic = false, bNamed = false, bPlayer = false, bLess = false; int shade = -1; bool strengthSaid = false;
		std::vector<Eff> effs; bool bTint = false; float percent = -1;
		for (size_t i = 0; i < tok.size(); i++)
		{
			S w = tok[i], lw = w; for (size_t k = 0; k < lw.size(); k++) lw[k] = (char)tolower((unsigned char)lw[k]);
			if (lw != "," && lw != "and" && lw != "then" && lw != "plus")
			{
				if (w.find('/') != S::npos)
				{
					S p = NoExt(w);
					if (bNamed) { name = p; bNamed = false; }
					else if (!effs.empty() && effs.back() == E_GLOW) { now.pic = p; bAny = true; }
					else { base = p; }
					bPic = false; continue;
				}
				if (lw[0] == '#' && lw.size() == 7) { now.col.push_back((unsigned)strtoul(lw.c_str() + 1, NULL, 16)); now.called.push_back(lw); bAny = true; continue; }
				if (isdigit((unsigned char)lw[0])) { percent = (float)atof(lw.c_str()); if (lw[lw.size()-1] != '%' && percent <= 1) percent *= 100; bAny = true; continue; }
				const std::map<S, Word> &W = Words();
				std::map<S, Word>::const_iterator it = W.find(lw);
				if (it == W.end() && lw.size() >= 4)
				{
					int best = 3; std::map<S, Word>::const_iterator hit = W.end();
					for (std::map<S, Word>::const_iterator k = W.begin(); k != W.end(); ++k)
					{
						if (k->first.size() < 4) continue;
						int d = Apart(lw, k->first);
						if (d < best && d <= (lw.size() >= 7 ? 2 : 1)) { best = d; hit = k; }
					}
					if (hit != W.end()) { R.notes.push_back("Read \"" + w + "\" as \"" + hit->first + "\"."); it = hit; }
				}
				if (it == W.end()) { R.notes.push_back("Didn't know \"" + w + "\", so it was left out."); continue; }
				const Word &x = it->second;
				switch (x.kind)
				{
				case K_EFFECT:
					if (x.a == E_MOVE && ((!effs.empty() && MovesPicture(effs.back())) || (effs.empty() && last >= 0 && MovesPicture(items[last].e)))) { if (lw.compare(0, 3, "ris") == 0 && now.dir < 0) now.dir = 0; bAny = true; break; }
					// "burning glow", "electric aura": one effect said twice, not two
					if ((x.a == E_GLOW || x.a == E_AURA) && !effs.empty() && (effs.back() == E_FIRE || effs.back() == E_BOLTS)) { bAround = bAround || x.a == E_AURA; break; }
					if (std::find(effs.begin(), effs.end(), (Eff)x.a) == effs.end()) effs.push_back((Eff)x.a);
					bAny = true; break;
				case K_TINT: bTint = true; bAny = true; break;
				case K_COLOUR: {
					unsigned col = x.rgb; S called = it->first;
					if (shade >= 0) { static const char *sh[] = { "dark ", "light ", "neon " }; Shade(col, shade); called = sh[shade] + called; shade = -1; }
					if (i && (tok[i-1] == "sky" || tok[i-1] == "Sky" || tok[i-1] == "ice") && !now.col.empty()) now.called.back() += " " + called;		// "sky blue" is one colour
					else { now.col.push_back(col); now.called.push_back(called); }
					bAny = true; break;
				}
				case K_SHADE: shade = x.a; break;
				case K_STRENGTH: now.strength = bVery ? (x.f > 0.6f ? 1.3f : x.f * 0.5f) : x.f; strengthSaid = true; bVery = false; bAny = true; break;
				case K_SPEED: now.speed = bVery ? (x.f > 1 ? 4.0f : 0.2f) : x.f; bVery = false; bAny = true; break;
				case K_DIR: now.dir = x.a; bAny = true; break;
				case K_PULSE: now.pulse = true; bAny = true; break;
				case K_FLICKER: now.flicker = true; bAny = true; break;
				case K_AROUND: bAround = true; bAny = true; break;
				case K_NOT: bNot = true; break;
				case K_VERY: bVery = true; break;
				case K_LESS: bLess = true; break;
				case K_BASE: bPic = true; break;
				case K_NAME: bNamed = true; break;
				case K_PLAYER: bPlayer = true; bAny = true; break;
				default: break;
				}
				continue;
			}

			// ---- end of a phrase
			// a colour straight before "and" goes on ("blue and gold sparks")
			if (lw == "and" && effs.empty() && !bTint && !now.col.empty()) continue;
			if (shade >= 0 && now.col.empty() && effs.empty()) { effs.push_back(shade == 0 ? E_DARK : E_LIGHT); bAny = true; }
			else if (shade == 1 && now.strength < 0) { now.strength = 0.4f; strengthSaid = true; }
			shade = -1;
			if (!bAny) { bNot = bVery = bLess = false; continue; }
			if (percent >= 0) { now.strength = percent / 100; strengthSaid = true; }
			if (bPlayer) now.player = true;

			for (size_t k = 0; k < effs.size(); k++)
				if (effs[k] == E_GLOW && now.pic.empty() && !bPic && (bAround || std::find(tok.begin(), tok.end(), S("itself")) == tok.end())) effs[k] = E_AURA;
			if (bAround && effs.empty() && last < 0) effs.push_back(E_AURA);
			if (effs.empty() && bTint) effs.push_back(now.player ? E_PLAYER : E_TINT);
			if (effs.size() > 1) { std::vector<Eff> u; for (size_t k = 0; k < effs.size(); k++) if (std::find(u.begin(), u.end(), effs[k]) == u.end()) u.push_back(effs[k]); effs = u; }

			if (bNot && !effs.empty())
			{
				for (size_t k = 0; k < effs.size(); k++) for (size_t q = 0; q < items.size(); q++) if (items[q].e == effs[k]) items[q].on = false;
			}
			else if (effs.empty())
			{
				Item *to = last >= 0 ? &items[last] : &pending;
				if (last < 0) bPending = true;
				to->col.insert(to->col.end(), now.col.begin(), now.col.end()); to->called.insert(to->called.end(), now.called.begin(), now.called.end());
				if (now.strength >= 0) to->strength = now.strength;
				if (now.speed != 1) to->speed = now.speed;
				if (now.dir >= 0) to->dir = now.dir;
				to->pulse |= now.pulse; to->flicker |= now.flicker; to->player |= now.player;
			}
			else
				for (size_t k = 0; k < effs.size(); k++)
				{
					Item it = now; it.e = effs[k];
					if (bPending)
					{
						it.col.insert(it.col.begin(), pending.col.begin(), pending.col.end()); it.called.insert(it.called.begin(), pending.called.begin(), pending.called.end());
						if (it.strength < 0) it.strength = pending.strength;
						if (it.speed == 1) it.speed = pending.speed;
						if (it.dir < 0) it.dir = pending.dir;
						it.pulse |= pending.pulse; it.flicker |= pending.flicker; it.player |= pending.player;
					}
					items.push_back(it); last = (int)items.size() - 1;
				}
			if (!effs.empty()) { pending = Item(); bPending = false; }
			now = Item(); bAny = bNot = bVery = bAround = bPic = bNamed = bPlayer = bLess = bTint = false; effs.clear(); percent = -1; strengthSaid = false;
		}
		// a line that only names colours and the like, with no effect in it: the most likely wish
		if (bPending && last < 0)
		{
			if (pending.pulse || pending.flicker) { pending.e = E_AURA; items.push_back(pending); R.notes.push_back("Pulsing or flickering needs something that glows, so a glow around the body was added."); }
			else if (pending.player) { pending.e = E_PLAYER; items.push_back(pending); }
			else if (!pending.col.empty()) { pending.e = E_TINT; items.push_back(pending); }
			else R.notes.push_back("One line has no effect in it: \"" + line.substr(0, 60) + "\".");
			pending = Item(); bPending = false;
		}
	}

	std::vector<Item> on; for (size_t i = 0; i < items.size(); i++) if (items[i].on) on.push_back(items[i]);
	if (on.empty()) { R.notes.push_back("No effect was recognised. Press \"Words I know\" for examples."); return R; }
	if (name.empty() || base.empty()) { R.notes.push_back(base.empty() ? "Pick the base texture first (or add a line: texture models/players/...)." : "Give the shader a name first."); return R; }

	// the changes to the texture itself come first, then what lies over it
	std::stable_sort(on.begin(), on.end(), [](const Item &a, const Item &b) { return !Lights(a.e) && Lights(b.e); });

	// ---- build it: settings of the whole shader, then the layers from the skin outwards
	const S N = "\r\n";
	S head, baseStage, under, over; S baseBlend, baseColour = "rgbGen lightingDiffuse", baseAlpha, baseMove;
	int layers = 1, waiting = 0; std::vector<S> dropped;		// waiting: effects that still have no layer of their own
	for (size_t i = 0; i < on.size(); i++) if (Lights(on[i].e) || on[i].e == E_TINT || on[i].e == E_DARK || on[i].e == E_LIGHT || on[i].e == E_CHROME || on[i].e == E_SHINE) waiting++;
	bool bThinned = false;
	auto say = [&](const Item &it, const S &extra) { S s = Name(it.e); if (!extra.empty()) s += ": " + extra; R.did.push_back(s); return s; };
	auto layer = [&](S &where, const S &comment, const std::vector<S> &l, bool extra) -> bool
	{
		if (extra) { if (layers + waiting >= 8) { bThinned = true; return false; } }
		else { waiting--; if (layers >= 8) { dropped.push_back(comment); return false; } }
		layers++;
		where += "\t// " + comment + N + "\t{" + N; for (size_t i = 0; i < l.size(); i++) if (!l[i].empty()) where += "\t\t" + l[i] + N;
		where += "\t}" + N; return true;
	};
	auto alpha = [&](const Item &it, float dflt) -> S
	{
		float s = it.strength >= 0 ? it.strength : dflt; if (s > 1) s = 1;
		if (it.pulse) return "alphaGen wave sin " + Num(s * 0.6f) + " " + Num(s * 0.4f) + " 0 " + Num(0.6f * it.speed);
		if (it.flicker) return "alphaGen wave noise " + Num(s * 0.6f) + " " + Num(s * 0.4f) + " 0 " + Num(5 * it.speed);
		return "alphaGen const " + Num(s);
	};
	auto how = [&](const Item &it) -> S
	{
		S s; for (size_t i = 0; i < it.called.size(); i++) s += (s.empty() ? S() : S(" and ")) + it.called[i];
		if (it.player) s = "the player's colour";
		if (it.strength >= 0) s += (s.empty() ? "" : ", ") + Num((float)(int)(it.strength * 100 + 0.5f)) + "%";
		if (it.pulse) s += s.empty() ? "pulsing" : ", pulsing"; if (it.flicker) s += s.empty() ? "flickering" : ", flickering";
		return s;
	};
	auto paint = [&](const Item &it, size_t i, unsigned dflt) -> S
	{ return it.player ? S("rgbGen entity") : "rgbGen const " + Rgb(it.col.empty() ? dflt : it.col[(std::min)(i, it.col.size() - 1)]); };
	auto scroll = [&](const Item &it, float x, float y) -> S
	{
		float len = (std::max)(fabsf(x), fabsf(y));
		if (it.dir == 0) { x = 0; y = len; } else if (it.dir == 1) { x = 0; y = -len; } else if (it.dir == 2) { x = len; y = 0; } else if (it.dir == 3) { x = -len; y = 0; }
		return "tcMod scroll " + Num(x * it.speed) + " " + Num(y * it.speed);
	};

	const S rim = fxFolder + "/ministudio_fx_rim", bolts = fxFolder + "/ministudio_lightning";
	bool seenCull = false;
	for (size_t i = 0; i < on.size(); i++)
	{
		const Item &it = on[i];
		if ((it.pulse || it.flicker) && !Lights(it.e)) R.notes.push_back(S("Pulsing only works on something that glows, so it was left out of \"") + Name(it.e) + "\".");
		switch (it.e)
		{
		case E_BOTH: if (!seenCull) { head += "\tcull twosided" + N; seenCull = true; } say(it, ""); break;
		case E_RIPPLE:
		{
			float a = it.strength >= 0 ? it.strength * 1.6f : 0.7f;
			head += "\tdeformVertexes wave 60 sin 0 " + Num(a) + " 0 " + Num(0.45f * it.speed) + N; say(it, how(it)); break;
		}
		case E_CLEAR:
		{
			float s = it.strength >= 0 && it.strength <= 1 ? it.strength : 0.5f;		// "see-through 70%" = 70% of what is behind shows
			baseBlend = "blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA"; baseAlpha = "alphaGen const " + Num(1 - s); say(it, Num(s * 100) + "%"); break;
		}
		case E_CUT: if (baseBlend.empty()) baseBlend = "alphaFunc GE128"; say(it, ""); break;
		case E_UNLIT: baseColour = "rgbGen identity"; say(it, ""); break;
		case E_PLAYER: baseColour = "rgbGen lightingDiffuseEntity"; say(it, "from the character menu"); break;
		case E_MOVE: { Item m = it; if (m.dir < 0) m.dir = 0; baseMove = scroll(m, 0, 0.25f); say(it, ""); break; }
		case E_TINT:
			if (it.col.empty()) { R.notes.push_back("A tint needs a colour, for example: tint red."); break; }
			{ std::vector<S> l; l.push_back("map $whiteimage"); l.push_back("blendFunc GL_DST_COLOR GL_ZERO"); l.push_back("rgbGen const " + Tint(it.col[0])); layer(under, say(it, how(it)), l, false); } break;
		case E_DARK:
			{ float k = it.strength >= 0 ? 1 - (std::min)(it.strength, 1.0f) * 0.7f : 0.55f; std::vector<S> l; l.push_back("map $whiteimage"); l.push_back("blendFunc GL_DST_COLOR GL_ZERO"); l.push_back("rgbGen const ( " + Num(k) + " " + Num(k) + " " + Num(k) + " )"); layer(under, say(it, ""), l, false); } break;
		case E_LIGHT:
			{ float k = it.strength >= 0 ? (std::min)(it.strength, 1.0f) : 0.45f; std::vector<S> l; l.push_back("map " + base); l.push_back("blendFunc GL_ONE GL_ONE"); l.push_back("rgbGen const ( " + Num(k) + " " + Num(k) + " " + Num(k) + " )"); layer(under, say(it, ""), l, false); } break;
		case E_CHROME:
			{ std::vector<S> l; l.push_back("map gfx/effects/chr_inv"); l.push_back("blendFunc GL_DST_COLOR GL_SRC_COLOR"); l.push_back("detail"); l.push_back("tcGen environment"); layer(under, say(it, ""), l, false); } break;
		case E_SHINE:
			{ std::vector<S> l; l.push_back("map " + base); l.push_back("blendFunc GL_SRC_ALPHA GL_ONE"); l.push_back("detail"); l.push_back("alphaGen lightingSpecular"); layer(under, say(it, ""), l, false); } break;
		case E_AURA:
			for (size_t c = 0; c < (std::max<size_t>)(1, (std::min<size_t>)(2, it.col.size())); c++)
			{
				std::vector<S> l; l.push_back("map " + rim); l.push_back("blendFunc GL_SRC_ALPHA GL_ONE"); l.push_back("glow"); l.push_back("tcGen environment");
				if (c) l.push_back("tcMod stretch sin 0.93 0.05 0 1.3");
				l.push_back(paint(it, c, 0x50b9ff)); l.push_back(alpha(it, 0.8f));
				S cm = c ? S("its second colour") : say(it, how(it)); if (layer(over, cm, l, c > 0)) R.bRim = true;
			}
			break;
		case E_GLOW:
			{
				float s = it.strength >= 0 ? (std::min)(it.strength, 1.0f) : 0.6f;
				std::vector<S> l; l.push_back("map " + (it.pic.empty() ? base : it.pic)); l.push_back("blendFunc GL_SRC_ALPHA GL_ONE"); l.push_back("glow");
				if (it.dir >= 0) l.push_back(scroll(it, 0, 0.5f));
				l.push_back(it.col.empty() && !it.player ? S("rgbGen identity") : paint(it, 0, 0xffffff)); Item a = it; a.strength = s; l.push_back(alpha(a, s)); S h = how(it); if (!it.pic.empty()) h = "light from " + it.pic + (h.empty() ? S() : ", " + h);
				layer(over, say(it, h), l, false);
			}
			break;
		case E_BOLTS:
			{
				float s = it.strength >= 0 ? (std::min)(it.strength, 1.0f) : 0.8f; S cm = say(it, how(it));
				for (int c = 0; c < 2; c++)
				{
					std::vector<S> l; l.push_back("map " + bolts); l.push_back("blendFunc GL_SRC_ALPHA GL_ONE"); l.push_back("glow");
					l.push_back(c ? "tcGen vector ( -0.024 0.018 0 ) ( 0.005 0 -0.017 )" : "tcGen vector ( 0.02 0.025 0 ) ( 0 0.006 -0.022 )");
					l.push_back(c ? scroll(it, -1.1f, 0.7f) : scroll(it, 0.9f, -1.3f)); l.push_back(paint(it, c, 0x5ab9ff));
					l.push_back("alphaGen wave noise " + Num(s * (c ? 0.45f : 0.6f)) + " " + Num(s) + (c ? " 0.5 " : " 0 ") + Num((c ? 7 : 9) * (std::min)(it.speed, 2.0f)));
					if (layer(over, c ? S("more bolts, crossing the first") : cm, l, c > 0)) R.bBolts = true;
				}
			}
			break;
		case E_FIRE:
			{
				float s = it.strength >= 0 ? (std::min)(it.strength, 1.0f) : 0.8f; S cm = say(it, how(it));
				unsigned a = it.player ? 0xffffff : it.col.empty() ? 0xff640f : it.col[0], b = it.player ? 0xffffff : it.col.size() > 1 ? it.col[1] : it.col.empty() ? 0xffd75a : a; if (!it.player && it.col.size() == 1) Shade(b, 1);
				PlainShader_t::Fire_t f; f.path = fxFolder + "/ministudio_fire_" + Hex(a) + (it.col.size() > 1 ? "_" + Hex(b) : S());
				for (int k = 0; k < 3; k++) { f.c1[k] = (unsigned char)(a >> (16 - 8 * k)); f.c2[k] = (unsigned char)(b >> (16 - 8 * k)); }
				bool used = false;
				for (int c = 0; c < 2; c++)
				{
					std::vector<S> l; l.push_back("map " + f.path); l.push_back("blendFunc GL_SRC_ALPHA GL_ONE"); l.push_back("glow");
					l.push_back(c ? "tcGen vector ( -0.04 0.035 0 ) ( 0.004 0 -0.032 )" : "tcGen vector ( 0.025 0.03 0 ) ( 0 0 -0.02 )");
					l.push_back(c ? "tcMod turb 0 0.04 0.3 0.5" : "tcMod turb 0 0.03 0 0.35"); l.push_back(c ? scroll(it, -0.03f, 1.15f) : scroll(it, 0.02f, 0.75f));
					l.push_back(it.player ? "rgbGen entity" : "rgbGen identity"); l.push_back(c ? "alphaGen wave noise " + Num(s * 0.7f) + " " + Num(s * 0.3f) + " 0 2" : "alphaGen const " + Num(s));
					if (layer(over, c ? S("smaller flames, rising faster") : cm, l, c > 0)) used = true;
				}
				if (used) R.fires.push_back(f);
			}
			break;
		default: break;
		}
	}
	if (baseAlpha.empty() && baseBlend.empty()) baseBlend = "";
	baseStage = "\t// the texture itself" + N + "\t{" + N + "\t\tmap " + base + N;
	if (!baseBlend.empty()) baseStage += "\t\t" + baseBlend + N;
	if (baseBlend == "alphaFunc GE128") baseStage += "\t\tdepthWrite" + N;
	if (!baseMove.empty()) baseStage += "\t\t" + baseMove + N;
	baseStage += "\t\t" + baseColour + N;
	if (!baseAlpha.empty()) baseStage += "\t\t" + baseAlpha + N;
	baseStage += "\t}" + N;
	for (size_t i = 0; i < dropped.size(); i++) R.notes.push_back("The game allows 8 layers per shader, so this did not fit: " + dropped[i] + ".");
	if (bThinned) R.notes.push_back("That is a lot for one shader (8 layers at most), so some effects got one layer instead of two.");
	if (name.size() > 63) R.notes.push_back("The shader's name is longer than the 63 letters the game allows.");
	R.text = name + N + "{" + N + head + baseStage + under + over + "}" + N;
	return R;
}

const char *PlainShader_Help(void)
{
	return
		"Write what you want, one effect per line or separated by commas.\r\n\r\n"
		"EXAMPLES\r\n"
		"  glow around the body, blue, slow pulse\r\n"
		"  blue and gold electric sparks, fast\r\n"
		"  green fire, soft\r\n"
		"  shiny metal, dark\r\n"
		"  tint dark red, and a faint red outline\r\n"
		"  see-through 40%, both sides\r\n"
		"  glow in the player's colour\r\n\r\n"
		"EFFECTS\r\n"
		"  glow / aura / outline\tlight around the edge of the body\r\n"
		"  the texture itself glows\tits own colours light up\r\n"
		"  glow from texture <path>\tanother picture as the light\r\n"
		"  electric / lightning / sparks\r\n"
		"  fire / flames / burning\r\n"
		"  shiny / glossy\t\thighlights where light hits\r\n"
		"  metal / chrome / mirror\r\n"
		"  see-through 50%\t\tbigger number = clearer\r\n"
		"  cut out\t\t\tthe texture's transparent parts become holes\r\n"
		"  both sides\t\tdrawn from inside too (capes, wings)\r\n"
		"  tint <colour>, darker, brighter\r\n"
		"  tint with the player's colour\r\n"
		"  always bright\t\tignores the map's light\r\n"
		"  ripple / flutter\t\tthe surface itself moves a little\r\n"
		"  the texture scrolls up / down / left / right\r\n\r\n"
		"HOW\r\n"
		"  colours: red, sky, gold, dark purple, light green, neon pink ... or #ff8800\r\n"
		"  strength: faint, soft, medium, strong, very strong, or 60%\r\n"
		"  speed: slow, fast, very fast\r\n"
		"  pulsing, flickering\r\n"
		"  no <effect>\t\ttakes one out again\r\n\r\n"
		"ALSO\r\n"
		"  texture models/players/kyle/torso\r\n"
		"  name models/players/kyle/torso_fx\r\n";
}
