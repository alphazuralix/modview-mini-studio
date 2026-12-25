// Filename:-	wingclip_ui.cpp
//
// Wing Clipper, the window: open a wing model of your own, see it on the back of the model on screen, set where it sits and
// how it beats, and save the result as a new character. The work itself is in wingclip.cpp.
//
// While the window is open the model on screen is a preview that exists only in memory (Pk3_SetOverlay); closing the window
// puts the original model back.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "model.h"
#include "R_Image.h"
#include "generic_stuff.h"
#include "pk3.h"
#include "shader.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "studio.h"
#include "dlg_template.h"
#include "wingclip.h"
#include <string>
#include <sstream>
#include <vector>
#include <set>
#include <map>
#include <algorithm>
#include <commctrl.h>

extern bool g_bReportImageLoadErrors;
extern bool Document_ModelLoadPrimary(LPCSTR psFilename);
extern void KillAllShaderFiles(void);
std::string Tga_FromRGBA(const std::vector<unsigned char> &rgba, int w, int h);

namespace {

std::string Lower(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? f : f.substr(i + 1); }
std::string DirOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? "" : f.substr(0, i + 1); }
std::string ExtOf(const std::string &p) { std::string n = NameOf(p); size_t i = n.find_last_of('.'); return i == std::string::npos ? "" : Lower(n.substr(i)); }
std::string NoExt(const std::string &p) { size_t s = p.find_last_of('/'), d = p.find_last_of('.'); return (d != std::string::npos && (s == std::string::npos || d > s)) ? p.substr(0, d) : p; }

bool ReadDisk(const std::string &path, std::string &out)
{
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	char b[65536]; size_t n; out.clear();
	while ((n = fread(b, 1, sizeof(b), f)) > 0) out.append(b, n);
	fclose(f);
	return true;
}
// a file of the game, from the pk3s or loose
bool ReadGame(const std::string &rel, std::string &out)
{
	void *p = NULL;
	int n = LoadFile((Edit_BaseFolder() + rel).c_str(), &p, false);
	if (n < 0 || !p) return false;
	out.assign((const char *)p, n);
	free(p);
	return true;
}
bool g_bFromPk3 = false;		// is the wing file one of the game's / a pk3's, or on disk?
bool ReadWing(const std::string &path, std::string &out) { return g_bFromPk3 ? ReadGame(path, out) : ReadDisk(path, out); }

// any picture ModView can read -> a .tga with sides the game accepts (powers of two, 1024 at most)
bool ToGameTGA(const std::string &data, const std::string &ext, std::string &tga)
{
	FileBundle_t tmp; tmp.push_back(std::make_pair("ministudio/clip" + ext, data));
	Pk3_SetOverlay("clip_image", tmp);
	byte *pic = NULL; int w = 0, h = 0;
	bool bPrev = g_bReportImageLoadErrors; g_bReportImageLoadErrors = false;
	R_LoadImage(tmp[0].first.c_str(), &pic, &w, &h);
	g_bReportImageLoadErrors = bPrev;
	Pk3_SetOverlay("clip_image", FileBundle_t());
	if (!pic || w <= 0 || h <= 0) return false;
	int W = 1, H = 1;
	while (W < w && W < 1024) W *= 2;
	while (H < h && H < 1024) H *= 2;
	std::vector<unsigned char> o((size_t)W * H * 4);
	for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
	{
		if (W == w && H == h) { memcpy(&o[(size_t)(y * W + x) * 4], pic + (size_t)(y * w + x) * 4, 4); continue; }
		// average of the area the new pixel covers (or the nearest pixels when it gets bigger)
		float x0 = x * (float)w / W, x1 = (x + 1) * (float)w / W, y0 = y * (float)h / H, y1 = (y + 1) * (float)h / H, sum[4] = { 0, 0, 0, 0 }, tot = 0, ta = 0;
		for (int j = (int)y0; j < h && j < y1; j++) for (int i = (int)x0; i < w && i < x1; i++)
		{
			float a = ((std::min)(x1, i + 1.0f) - (std::max)(x0, (float)i)) * ((std::min)(y1, j + 1.0f) - (std::max)(y0, (float)j));
			const byte *p = pic + (size_t)(j * w + i) * 4; float al = a * (p[3] + 0.5f);
			for (int c = 0; c < 3; c++) sum[c] += p[c] * al;
			ta += al; sum[3] += p[3] * a; tot += a;
		}
		for (int c = 0; c < 4; c++) { float v = c < 3 ? (ta > 0 ? sum[c] / ta : 0) : (tot > 0 ? sum[3] / tot : 0); o[(size_t)(y * W + x) * 4 + c] = (unsigned char)(std::min)(255.0f, v + 0.5f); }
	}
	free(pic);
	tga = Tga_FromRGBA(o, W, H);
	return !tga.empty();
}

enum { LOOK_CUT, LOOK_SMOOTH, LOOK_GLOW, LOOK_COUNT };
const char *g_look[LOOK_COUNT] = { "Feathers (cut out)", "See-through", "Glowing" };

enum {
	IDW_OPEN = 1700, IDW_PK3, IDW_FILE, IDW_LIST, IDW_TEX, IDW_LOOK, IDW_YUP, IDW_MIRROR, IDW_FLIP, IDW_TURN, IDW_FLAP, IDW_RIPPLE, IDW_RUN,
	IDW_RESET, IDW_NAME, IDW_SAVE, IDW_INFO, IDW_SLIDER = 1730, IDW_VALUE = 1750
};
struct Slider_t { const wchar_t *label; int lo, hi, def; float scale; const char *fmt; };
enum { S_SIZE, S_HEIGHT, S_DEPTH, S_GAP, S_LEAN, S_SWEEP, S_SPEED, S_UPDOWN, S_FOREAFT, S_SOFT, S_COUNT };
const Slider_t g_sl[S_COUNT] = {
	{ L"Size",				30, 200, 100,	0.01f,	"%.2f x" },
	{ L"Lower / higher",	-60, 60, 0,		0.5f,	"%+.1f" },
	{ L"Closer / farther",	-40, 40, 0,		0.25f,	"%+.2f" },
	{ L"Gap between them",	-40, 40, 0,		0.25f,	"%+.2f" },
	{ L"Lean back",			-60, 60, 0,		1.0f,	"%+.0f deg" },
	{ L"Fold back",			-60, 80, 0,		1.0f,	"%+.0f deg" },
	{ L"Beats per second",	2, 40, 12,		0.1f,	"%.1f" },
	{ L"Up and down",		0, 40, 10,		0.1f,	"%.1f x" },
	{ L"Forward and back",	0, 40, 10,		0.1f,	"%.1f x" },
	{ L"Soft tips",			0, 30, 10,		0.1f,	"%.1f x" },
};
const int g_opt[5] = { IDW_YUP, IDW_MIRROR, IDW_FLIP, IDW_FLAP, IDW_RIPPLE };
#define TIMER_PREVIEW 1

class CClipDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::string m_origPath, m_folder, m_model;		// the model the wings go on
	std::string m_glm, m_gla, m_cfg;
	std::string m_wingPath, m_previewKey, m_origKey;
	bool	m_bWingPk3;			// the wing file came out of a pk3
	std::vector<WingPart_t> m_parts;
	struct PartLook_t { std::string file, tga; int look; bool pk3; PartLook_t() : look(LOOK_CUT), pk3(false) {} };
	std::vector<PartLook_t> m_looks;
	float	m_turn;
	int		m_rev;				// textures of the preview get a new name each time they change (ModView keeps images by name)
	bool	m_bFilling, m_bClosing;
	bool	m_bDirty;			// wings are being fitted and not saved as a character yet
	std::string m_skin, m_seq;	// what was on screen before the preview

	CClipDlg() : m_bWingPk3(false), m_turn(0), m_rev(0), m_bFilling(false), m_bClosing(false), m_bDirty(false) {}

	CListCtrl *List() { return (CListCtrl *)GetDlgItem(IDW_LIST); }
	void Info(const std::string &s) { SetDlgItemText(IDW_INFO, s.c_str()); }
	int  Pos(int i) { return (int)SendDlgItemMessage(IDW_SLIDER + i, TBM_GETPOS, 0, 0); }
	float Val(int i) { return Pos(i) * g_sl[i].scale; }
	void SetPos(int i, int v) { SendDlgItemMessage(IDW_SLIDER + i, TBM_SETPOS, TRUE, v); ShowValue(i); }
	void ShowValue(int i) { char b[40]; sprintf(b, g_sl[i].fmt, Val(i)); SetDlgItemText(IDW_VALUE + i, b); }
	std::string NewName() { CString n; GetDlgItemText(IDW_NAME, n); return Lower(Edit_CleanName(n)); }

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		CListCtrl *l = List();
		l->SetExtendedStyle(LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
		l->InsertColumn(0, "Part", LVCFMT_LEFT, 130); l->InsertColumn(1, "Texture", LVCFMT_LEFT, 180); l->InsertColumn(2, "Look", LVCFMT_LEFT, 110);
		for (int i = 0; i < LOOK_COUNT; i++) SendDlgItemMessage(IDW_LOOK, CB_ADDSTRING, 0, (LPARAM)g_look[i]);
		for (int i = 0; i < S_COUNT; i++) { SendDlgItemMessage(IDW_SLIDER + i, TBM_SETRANGE, TRUE, MAKELPARAM(0, 0)); SendDlgItemMessage(IDW_SLIDER + i, TBM_SETRANGEMIN, FALSE, g_sl[i].lo); SendDlgItemMessage(IDW_SLIDER + i, TBM_SETRANGEMAX, TRUE, g_sl[i].hi); SetPos(i, g_sl[i].def); }
		CheckDlgButton(IDW_FLAP, BST_CHECKED); CheckDlgButton(IDW_RIPPLE, BST_CHECKED);
		SetDlgItemText(IDW_NAME, (m_model + "_wings").c_str());
		Info("Open a wing model to begin: .obj (any 3D program can export it), .glm or .md3.");
		CAutoLayout::Growers_t g; g.push_back(std::make_pair((UINT)IDW_LIST, 1.0f));
		m_lay.Finish(this, "Win_WingClip", g);
		Enable();
		return TRUE;
	}
	void Enable()
	{
		bool b = !m_parts.empty();
		const int ids[] = { IDW_TEX, IDW_LOOK, IDW_YUP, IDW_MIRROR, IDW_FLIP, IDW_TURN, IDW_RUN, IDW_RESET, IDW_SAVE };
		for (int i = 0; i < 9; i++) GetDlgItem(ids[i])->EnableWindow(b);
	}

	// reads everything of the model on screen that the new character needs. "" = fine
	std::string TakeModel()
	{
		m_origPath = Fwd((LPCSTR)AppVars.strLoadedModelPath); m_origKey = Edit_ModelKey();
		m_folder = Lower(Edit_ModelFolder()); m_model = Lower(Edit_ModelName());
		if (ExtOf(m_origPath) != ".glm" || m_folder.compare(0, 15, "models/players/") != 0) return "Open a player model first (a .glm in models/players).";
		if (!ReadGame(m_folder + "/" + NameOf(m_origPath), m_glm) || m_glm.size() < 164) return "The model file could not be read.";
		std::string anim(m_glm.c_str() + 72, strnlen(m_glm.c_str() + 72, 64)); anim = Fwd(anim);
		if (!ReadGame(anim + ".gla", m_gla)) return "The skeleton this model uses (" + anim + ".gla) could not be read.";
		std::vector<GlaBone_t> bones; int nf; bool body = false;
		if (!Gla_Bones(m_gla, bones, nf)) return "The skeleton this model uses is damaged.";
		for (size_t i = 0; i < bones.size(); i++)
		{
			if (Lower(bones[i].name) == "thoracic") body = true;
			if (bones[i].name.compare(0, 8, "ms_wing_") == 0) return "This model already has clipped wings. Open the model without wings and clip the new ones onto that.";
		}
		if (!body) return "Wings can only go on models that use the game's humanoid skeleton.";
		ReadGame(DirOf(anim) + "animation.cfg", m_cfg);
		ModelContainer_t *c = ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle());
		if (c) { m_skin = c->strCurrentSkinFile; if (c->iSequenceLockNumber_Primary >= 0 && c->iSequenceLockNumber_Primary < (int)c->SequenceList.size()) m_seq = c->SequenceList[c->iSequenceLockNumber_Primary].sName; }
		return "";
	}

	// ---- the wing file
	afx_msg void OnOpen()
	{
		CFileDialog dlg(TRUE, NULL, NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR, "Wing models (*.obj;*.glm;*.md3)|*.obj;*.glm;*.md3|All files (*.*)|*.*||", this);
		if (dlg.DoModal() == IDOK) LoadWing(Fwd((LPCSTR)dlg.GetPathName()), false);
	}
	afx_msg void OnPk3()
	{
		std::vector<std::string> items; const char *ext[] = { ".obj", ".glm", ".md3" };
		for (int e = 0; e < 3; e++) { std::vector< std::pair<std::string, std::string> > v; Pk3_ListEntries(ext[e], v); for (size_t i = 0; i < v.size(); i++) items.push_back(v[i].first); }
		std::sort(items.begin(), items.end()); items.erase(std::unique(items.begin(), items.end()), items.end());
		std::string pick;
		if (PickFromList(this, "Pick a wing model from the installed pk3s", items, "wing", pick)) LoadWing(pick, true);
	}
	bool LoadWing(const std::string &path, bool bPk3)
	{
		CWaitCursor wait;
		std::string data, err; std::vector<WingPart_t> parts;
		g_bFromPk3 = bPk3;
		if (!ReadWing(path, data)) { AfxMessageBox(("Can't read " + path).c_str()); return false; }
		if (!Wing_Load(ExtOf(path), data, DirOf(path), ReadWing, parts, err)) { AfxMessageBox(err.c_str(), MB_ICONWARNING); return false; }
		m_parts = parts; m_wingPath = path; m_bWingPk3 = bPk3; m_looks.clear(); m_turn = ExtOf(path) == ".md3" ? 90.0f : 0.0f; m_rev++;
		std::string missing;
		for (size_t i = 0; i < m_parts.size(); i++)
		{
			PartLook_t k;
			FindTexture(m_parts[i], k);
			if (k.tga.empty() && m_parts[i].use) missing += (missing.empty() ? "" : ", ") + m_parts[i].name;
			m_looks.push_back(k);
		}
		SetDlgItemText(IDW_FILE, path.c_str());
		CheckDlgButton(IDW_YUP, ExtOf(path) == ".obj" ? BST_CHECKED : BST_UNCHECKED); CheckDlgButton(IDW_FLIP, BST_UNCHECKED);
		// one wing or two? A pair reaches to both sides of the middle
		float mn = 1e9f, mx = -1e9f; bool md3 = ExtOf(path) == ".md3";
		for (size_t i = 0; i < m_parts.size(); i++) if (m_parts[i].use) for (size_t k = 0; k + 2 < m_parts[i].xyz.size(); k += 3) { float x = m_parts[i].xyz[k + (md3 ? 1 : 0)]; mn = (std::min)(mn, x); mx = (std::max)(mx, x); }
		CheckDlgButton(IDW_MIRROR, (mn > -(mx - mn) * 0.1f || mx < (mx - mn) * 0.1f) ? BST_CHECKED : BST_UNCHECKED);
		FillList(); Enable(); Preview();
		if (!missing.empty()) Info("No texture was found for: " + missing + ". Select the part and press Texture... to pick one.");
		return true;
	}
	bool SetTexture(PartLook_t &k, const std::string &path)
	{
		std::string data, tga;
		if (!ReadWing(path, data) || !ToGameTGA(data, ExtOf(path), tga)) return false;
		k.file = path; k.tga = tga; k.pk3 = g_bFromPk3;
		return true;
	}
	// the texture a part asks for: next to the wing file, in a textures folder there, or in the game
	void FindTexture(const WingPart_t &p, PartLook_t &k)
	{
		const char *ext[] = { ".tga", ".png", ".jpg", ".jpeg", ".bmp" };
		std::string want = Fwd(p.texture), dir = DirOf(m_wingPath);
		std::vector<std::string> tries;
		if (!want.empty())
		{
			if (want.size() > 1 && want[1] == ':') tries.push_back(want);
			tries.push_back(dir + want); tries.push_back(dir + NameOf(want)); tries.push_back(dir + "textures/" + NameOf(want));
		}
		tries.push_back(dir + p.name); tries.push_back(NoExt(m_wingPath));
		for (size_t i = 0; i < tries.size(); i++)
		{
			if (!ExtOf(tries[i]).empty() && SetTexture(k, tries[i])) return;
			for (int e = 0; e < 5; e++) if (ext[e] != std::string(".jpeg") && SetTexture(k, NoExt(tries[i]) + ext[e])) return;
		}
		if (want.empty()) return;
		bool b = g_bFromPk3; g_bFromPk3 = true;		// a path inside the game
		for (int e = 0; e < 3; e++) if (SetTexture(k, NoExt(want) + ext[e])) break;
		g_bFromPk3 = b;
	}
	void FillList()
	{
		m_bFilling = true;
		CListCtrl *l = List(); l->DeleteAllItems();
		for (size_t i = 0; i < m_parts.size(); i++)
		{
			l->InsertItem((int)i, m_parts[i].name.c_str());
			l->SetItemText((int)i, 1, m_looks[i].tga.empty() ? "(none: plain white)" : NameOf(m_looks[i].file).c_str());
			l->SetItemText((int)i, 2, g_look[m_looks[i].look]);
			l->SetCheck((int)i, m_parts[i].use);
		}
		l->SetItemState(0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_bFilling = false;
		ShowLook();
	}
	void ShowLook() { int i = List()->GetNextItem(-1, LVNI_SELECTED); SendDlgItemMessage(IDW_LOOK, CB_SETCURSEL, i >= 0 && i < (int)m_looks.size() ? m_looks[i].look : -1, 0); }
	afx_msg void OnListChange(NMHDR *p, LRESULT *r)
	{
		*r = 0; NMLISTVIEW *n = (NMLISTVIEW *)p;
		if (m_bFilling || !(n->uChanged & LVIF_STATE) || n->iItem < 0 || n->iItem >= (int)m_parts.size()) return;
		if ((n->uNewState ^ n->uOldState) & LVIS_STATEIMAGEMASK) { m_parts[n->iItem].use = List()->GetCheck(n->iItem) != 0; Soon(); }
		if (n->uNewState & LVIS_SELECTED) ShowLook();
	}
	afx_msg void OnTexture()
	{
		std::vector<int> sel; for (int i = List()->GetNextItem(-1, LVNI_SELECTED); i >= 0; i = List()->GetNextItem(i, LVNI_SELECTED)) sel.push_back(i);
		if (sel.empty()) { Info("Select a part in the list first."); return; }
		CFileDialog dlg(TRUE, NULL, NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR, "Pictures (*.tga;*.png;*.jpg;*.bmp)|*.tga;*.png;*.jpg;*.jpeg;*.bmp||", this);
		if (dlg.DoModal() != IDOK) return;
		bool b = g_bFromPk3; g_bFromPk3 = false; PartLook_t k; bool ok = SetTexture(k, Fwd((LPCSTR)dlg.GetPathName())); g_bFromPk3 = b;
		if (!ok) { AfxMessageBox("That picture could not be read. Use .tga, .png or .jpg."); return; }
		for (size_t i = 0; i < sel.size(); i++) { m_looks[sel[i]].file = k.file; m_looks[sel[i]].tga = k.tga; m_looks[sel[i]].pk3 = k.pk3; List()->SetItemText(sel[i], 1, NameOf(k.file).c_str()); }
		m_rev++; Preview();
	}
	afx_msg void OnLook()
	{
		int v = (int)SendDlgItemMessage(IDW_LOOK, CB_GETCURSEL, 0, 0); if (v < 0) return;
		for (int i = List()->GetNextItem(-1, LVNI_SELECTED); i >= 0; i = List()->GetNextItem(i, LVNI_SELECTED)) { m_looks[i].look = v; List()->SetItemText(i, 2, g_look[v]); }
		Preview();
	}
	afx_msg void OnTurn() { m_turn += 90; if (m_turn >= 360) m_turn -= 360; Preview(); }
	afx_msg void OnOption() { Preview(); }
	afx_msg void OnReset() { for (int i = 0; i < S_COUNT; i++) SetPos(i, g_sl[i].def); Preview(); }
	afx_msg void OnHScroll(UINT n, UINT pos, CScrollBar *p)
	{
		for (int i = 0; p && i < S_COUNT; i++) if (p->GetDlgCtrlID() == IDW_SLIDER + i) { ShowValue(i); Soon(); return; }
		CDialog::OnHScroll(n, pos, p);
	}
	void Soon() { if (!m_parts.empty()) SetTimer(TIMER_PREVIEW, 180, NULL); }		// once the slider rests for a moment
	afx_msg void OnTimer(UINT_PTR id) { if (id == TIMER_PREVIEW) { KillTimer(id); Preview(); } else CDialog::OnTimer(id); }

	// ---- the auto-save: where the wing file and its pictures are, and everything set here
	std::string Work()
	{
		const std::string N = "\r\n"; auto num = [](int v) { return std::to_string((long long)v); };
		std::string s = "wings 1" + N + "file " + num(m_bWingPk3) + " " + m_wingPath + N + "turn " + num((int)m_turn) + N + "name " + NewName() + N + "options";
		for (int i = 0; i < 5; i++) s += " " + num(IsDlgButtonChecked(g_opt[i]) != 0);
		s += N + "sliders"; for (int i = 0; i < S_COUNT; i++) s += " " + num(Pos(i));
		s += N;
		for (size_t i = 0; i < m_parts.size(); i++) s += "part " + num(m_parts[i].use) + " " + num(m_looks[i].look) + " " + num(m_looks[i].pk3) + " " + m_looks[i].file + N;
		return s;
	}
	bool SetWork(const std::string &text)
	{
		std::string file, name; int pk3 = 0, turn = 0; std::vector<int> opt, sl; struct P { int use, look, pk3; std::string file; }; std::vector<P> parts;
		std::istringstream in(text); std::string line;
		while (std::getline(in, line))
		{
			while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == '\n')) line.erase(line.size() - 1);
			std::istringstream l(line); std::string key; int v; l >> key;
			auto rest = [&]() { std::string r; if (l.peek() == ' ') l.get(); std::getline(l, r); return r; };		// a path can have spaces
			if (key == "file") { l >> pk3; file = rest(); }
			else if (key == "turn") l >> turn;
			else if (key == "name") l >> name;
			else if (key == "options") while (l >> v) opt.push_back(v);
			else if (key == "sliders") while (l >> v) sl.push_back(v);
			else if (key == "part") { P p = { 1, 0, 0 }; l >> p.use >> p.look >> p.pk3; p.file = rest(); parts.push_back(p); }
		}
		if (file.empty() || opt.size() != 5 || sl.size() != S_COUNT || !LoadWing(file, pk3 != 0)) return false;
		if (parts.size() != m_parts.size()) return false;		// the wing file was changed since
		std::string missing;
		for (size_t i = 0; i < parts.size(); i++)
		{
			m_parts[i].use = parts[i].use != 0; m_looks[i].look = (std::max)(0, (std::min)(parts[i].look, LOOK_COUNT - 1));
			if (parts[i].file.empty() || (parts[i].file == m_looks[i].file && (parts[i].pk3 != 0) == m_looks[i].pk3)) continue;
			bool b = g_bFromPk3; g_bFromPk3 = parts[i].pk3 != 0;
			if (!SetTexture(m_looks[i], parts[i].file)) missing += "\n" + parts[i].file;
			g_bFromPk3 = b;
		}
		m_turn = (float)turn;
		for (int i = 0; i < 5; i++) CheckDlgButton(g_opt[i], opt[i] ? BST_CHECKED : BST_UNCHECKED);
		for (int i = 0; i < S_COUNT; i++) SetPos(i, sl[i]);
		if (!name.empty()) SetDlgItemText(IDW_NAME, name.c_str());
		m_rev++; FillList(); Preview();
		if (!missing.empty()) AfxMessageBox(("These pictures of the wings are not there any more, pick them again with Texture...:\n" + missing).c_str(), MB_ICONWARNING);
		return true;
	}

	// ---- the new character's files. rev < 0: the final names
	bool MakeFiles(const std::string &name, int rev, FileBundle_t &files, WingResult_t &R, std::string &err)
	{
		std::string dir = "models/players/" + name;
		WingOpts_t o;
		o.yUp = IsDlgButtonChecked(IDW_YUP) != 0; o.mirror = IsDlgButtonChecked(IDW_MIRROR) != 0; o.flip = IsDlgButtonChecked(IDW_FLIP) != 0; o.turn = m_turn;
		o.size = Val(S_SIZE); o.height = Val(S_HEIGHT); o.depth = Val(S_DEPTH); o.gap = Val(S_GAP); o.lean = Val(S_LEAN); o.sweep = Val(S_SWEEP);
		o.flap = IsDlgButtonChecked(IDW_FLAP) != 0; o.beats = Val(S_SPEED); o.upDown = Val(S_UPDOWN); o.foreAft = Val(S_FOREAFT); o.soft = Val(S_SOFT);
		if (!Wing_Build(m_glm, m_gla, m_cfg, m_parts, o, dir + "/model.glm", "models/players/_humanoid/_humanoid_" + name, R, err)) return false;
		files.push_back(std::make_pair(dir + "/model.glm", R.glm));
		files.push_back(std::make_pair("models/players/_humanoid/_humanoid_" + name + ".gla", R.gla));

		// one shader per part
		std::string sh = "// wings clipped on with the ModView Mini-Studio Wing Clipper\r\n", N = "\r\n"; std::vector<std::string> look(m_parts.size());
		bool ripple = IsDlgButtonChecked(IDW_RIPPLE) != 0; char b[64];
		for (size_t i = 0; i < m_parts.size(); i++) if (m_parts[i].use)
		{
			sprintf(b, rev < 0 ? "/clipwing%d" : "/clipwing%d_p%d", (int)i + 1, rev); look[i] = dir + b;
			if (look[i].size() > 58) { err = "That name is too long for the game."; return false; }
			std::string map = m_looks[i].tga.empty() ? "$whiteimage" : look[i] + ".tga";
			if (!m_looks[i].tga.empty()) files.push_back(std::make_pair(look[i] + ".tga", m_looks[i].tga));
			sh += N + look[i] + N + "{" + N + "\tcull twosided" + N;
			if (m_looks[i].look != LOOK_CUT) sh += "\tsort seethrough" + N;
			if (ripple) sh += "\tdeformVertexes wave 60 sin 0 0.7 0 0.45" + N;
			sh += "\t{" + N + "\t\tmap " + map + N;
			if (m_looks[i].look == LOOK_CUT) sh += "\t\talphaFunc GE128" + N + "\t\tdepthWrite" + N;
			else sh += "\t\tblendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA" + N + "\t\tdepthWrite" + N;
			sh += "\t\trgbGen lightingDiffuse" + N + "\t}" + N;
			if (m_looks[i].look == LOOK_GLOW) sh += "\t{" + N + "\t\tmap " + map + N + "\t\tblendFunc GL_SRC_ALPHA GL_ONE" + N + "\t\tglow" + N + "\t\trgbGen wave sin 0.45 0.2 0 0.5" + N + "\t}" + N;
			sh += "}" + N;
		}
		files.push_back(std::make_pair("shaders/" + name + "_clip.shader", sh));

		// every skin of the model, with the wings in it; skins made of parts carry them in the torso part
		std::string wing;
		for (size_t i = 0; i < R.surfaces.size(); i++) wing += R.surfaces[i] + "," + (R.part[i] < 0 ? std::string("*off") : look[R.part[i]]) + N;
		std::map<std::string, std::string> list;		// file name -> where it is
		std::vector< std::pair<std::string, std::string> > all; Pk3_ListEntries("", all);
		for (size_t i = 0; i < all.size(); i++) if (Lower(DirOf(all[i].first)) == m_folder + "/") list[Lower(NameOf(all[i].first))] = all[i].first;
		WIN32_FIND_DATAA fd; HANDLE h = ::FindFirstFileA((Edit_BaseFolder() + m_folder + "/*").c_str(), &fd);
		if (h != INVALID_HANDLE_VALUE) { do if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) list[Lower(fd.cFileName)] = m_folder + "/" + fd.cFileName; while (::FindNextFileA(h, &fd)); ::FindClose(h); }
		bool bDef = false;
		for (std::map<std::string, std::string>::iterator it = list.begin(); it != list.end(); ++it)
		{
			const std::string &n = it->first; std::string data, stem = NoExt(n);
			bool skin = ExtOf(n) == ".skin", whole = skin && n.compare(0, 6, "model_") == 0, torso = skin && n.compare(0, 6, "torso_") == 0;
			bool icon = stem.compare(0, 10, "icon_head_") == 0 || stem.compare(0, 11, "icon_torso_") == 0 || stem.compare(0, 11, "icon_lower_") == 0;
			if (!skin && !icon && n != "sounds.cfg" && n != "playerchoice.txt") continue;
			if (!ReadGame(it->second, data)) continue;
			if (whole || torso) { while (!data.empty() && isspace((unsigned char)data[data.size() - 1])) data.erase(data.size() - 1); data += N + wing; }
			if (n == "model_default.skin") bDef = true;
			files.push_back(std::make_pair(dir + "/" + n, data));
		}
		if (!bDef) files.push_back(std::make_pair(dir + "/model_default.skin", DefaultSkin() + wing));
		return true;
	}
	// a model without skins: what its own surfaces name
	std::string DefaultSkin()
	{
		std::string s; int ns = 0, at = 0; memcpy(&ns, &m_glm[152], 4); memcpy(&at, &m_glm[156], 4);
		for (int i = 0; i < ns && at > 0 && (size_t)at + 144 <= m_glm.size(); i++)
		{
			std::string n(&m_glm[at], strnlen(&m_glm[at], 64)), t(&m_glm[at + 68], strnlen(&m_glm[at + 68], 64)); int k; memcpy(&k, &m_glm[at + 140], 4);
			if (!n.empty() && n[0] != '*' && t != "[nomaterial]" && !t.empty()) s += n + "," + t + "\r\n";
			at += 144 + 4 * k;
		}
		return s;
	}

	bool m_bRunning() { return IsDlgButtonChecked(IDW_RUN) != 0; }
	bool OnScreenIsOurs() { std::string k = Edit_ModelKey(); return k == m_origKey || (!m_previewKey.empty() && k == m_previewKey); }
	// puts a model on screen without touching the camera, the skin or the animation
	bool Show(const std::string &path)
	{
		float x = AppVars.xPos, y = AppVars.yPos, z = AppVars.zPos, rx = AppVars.rotAngleX, ry = AppVars.rotAngleY, rz = AppVars.rotAngleZ; bool bAnim = AppVars.bAnimate, bWrap = AppVars.bForceWrapWhenAnimating;
		ModelContainer_t *c = ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle()); std::string skin = m_skin, seq = m_seq; int frame = 0;
		if (c) { skin = c->strCurrentSkinFile; frame = c->iCurrentFrame_Primary; seq = (c->iSequenceLockNumber_Primary >= 0 && c->iSequenceLockNumber_Primary < (int)c->SequenceList.size()) ? c->SequenceList[c->iSequenceLockNumber_Primary].sName : ""; }
		if (!Model_LoadPrimary(path.c_str())) return false;
		c = ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle()); if (!c) return false;
		if (!skin.empty() && c->OldSkinSets.count(skin)) OldSkins_Apply(c, skin.c_str());
		if (!seq.empty()) Model_Sequence_Lock(Model_GetPrimaryHandle(), seq.c_str(), true, false);
		c->iCurrentFrame_Primary = c->iOldFrame_Primary = frame; ModelList_StepFrame(0, false);
		AppVars.xPos = x; AppVars.yPos = y; AppVars.zPos = z; AppVars.rotAngleX = rx; AppVars.rotAngleY = ry; AppVars.rotAngleZ = rz; AppVars.bAnimate = bAnim; AppVars.bForceWrapWhenAnimating = bWrap;
		ModelList_ForceRedraw();
		return true;
	}
	void Preview()
	{
		KillTimer(TIMER_PREVIEW);
		if (m_parts.empty()) return;
		m_bDirty = true;
		if (!OnScreenIsOurs()) { Info("Another model was opened. Close this window and open the Wing Clipper again for it."); return; }
		CWaitCursor wait;
		FileBundle_t files; WingResult_t R; std::string err, name = "ms_wing_preview";
		if (!MakeFiles(name, m_rev, files, R, err)) { Info(err); return; }
		Pk3_SetOverlay("clip", files);
		KillAllShaderFiles();
		if (!Show(Edit_BaseFolder() + "models/players/" + name + "/model.glm")) { Info("The preview could not be shown."); return; }
		m_previewKey = Edit_ModelKey();
		char b[200]; sprintf(b, "%d points and %d triangles in %d piece(s). %s", R.verts, R.tris, (int)R.surfaces.size() - 1, m_bRunning() ? "" : "Tick \"Run\" to see them beat.");
		Info(b);
	}
	afx_msg void OnRun()
	{
		ModelHandle_t h = Model_GetPrimaryHandle(); if (!h) return;
		if (m_bRunning()) { if (Model_Sequence_Lock(h, "BOTH_RUN1", true, false)) Model_StartAnim(true); else { Info("This model has no running animation to show."); CheckDlgButton(IDW_RUN, BST_UNCHECKED); } }
		else { Model_StopAnim(); if (m_seq.empty()) Model_Sequence_UnLock(h, true); else Model_Sequence_Lock(h, m_seq.c_str(), true, false); ModelList_Rewind(); }
	}

	afx_msg void OnSave()
	{
		if (!OnScreenIsOurs()) { AfxMessageBox("Another model was opened since. Open the Wing Clipper again for it."); return; }
		std::string name = NewName();
		if (name.empty()) { AfxMessageBox("Type a name for the new character (letters, digits, _)."); return; }
		if (name == m_model) { AfxMessageBox("Give the character with wings a name of its own, so the original stays as it is."); return; }
		if (name == "_humanoid" || name == "ms_wing_preview") { AfxMessageBox("That name is taken. Pick another one."); return; }
		std::string rel = "models/players/" + name + "/model.glm";
		if (FileExists((Edit_BaseFolder() + rel).c_str()) && AfxMessageBox(("There is already a character called '" + name + "'. Saving would take its place in the game. Go on?").c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;

		FileBundle_t files; WingResult_t R; std::string err;
		{ CWaitCursor wait; if (!MakeFiles(name, -1, files, R, err)) { AfxMessageBox(err.c_str(), MB_ICONWARNING); return; } }
		int mode = PK3OUT_ADDON; std::string addon = Edit_BaseFolder() + "zzz_" + name + ".pk3", report;
		std::string what = "the character '" + name + "' (" + std::to_string((long long)files.size()) + " files)";
		if (!Pk3Out_Choose(this, "Save the character with wings", what.c_str(), "", addon, mode, addon)) return;

		// the finished character goes on screen first, so its menu pictures can be taken
		Pk3_SetOverlay("clip", files); KillAllShaderFiles();
		bool run = m_bRunning(); if (run) { CheckDlgButton(IDW_RUN, BST_UNCHECKED); OnRun(); }
		if (Show(Edit_BaseFolder() + rel)) m_previewKey = Edit_ModelKey();
		bool ok = Pk3Out_Save("", files, PK3OUT_ADDON, addon, report);
		if (ok)
		{
			m_bDirty = false;
			report += "\n\nIn game: /model " + name + " in the console, or pick it in the character menu.\n\n"
				"It has a skeleton of its own with wing joints, so nothing of the game or of the original character is changed; deleting the pk3 undoes it. "
				"The textures of the body still come from '" + m_model + "', so keep that installed. The wings beat while the character moves; standing poses are too short for a beat.";
		}
		AfxMessageBox(report.c_str(), ok ? MB_ICONINFORMATION : MB_ICONWARNING);
		if (!ok) Preview();
	}

	// put the model back as it was
	void Restore()
	{
		if (m_bClosing) return;
		m_bClosing = true; KillTimer(TIMER_PREVIEW);
		bool ours = !m_previewKey.empty() && Edit_ModelKey() == m_previewKey;
		if (ours && m_bRunning()) { Model_StopAnim(); }
		Pk3_SetOverlay("clip", FileBundle_t()); KillAllShaderFiles();
		if (ours) { Show(m_origPath); if (m_seq.empty()) Model_Sequence_UnLock(Model_GetPrimaryHandle(), true); }
	}
	virtual void OnCancel()
	{
		if (m_bDirty && ::MessageBox(m_hWnd, "The wings are not saved as a character yet, and how you placed them would be lost.\n\nClose anyway?", "Wing Clipper", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
		Restore(); m_lay.SaveRect(this); DestroyWindow();
	}
	virtual void OnOK() {}
	virtual void PostNcDestroy();
	DECLARE_MESSAGE_MAP()
};

CClipDlg *g_pClip = NULL;
void CClipDlg::PostNcDestroy() { if (g_pClip == this) g_pClip = NULL; Pk3_SetOverlay("clip", FileBundle_t()); delete this; }

BEGIN_MESSAGE_MAP(CClipDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_WM_HSCROLL()
	ON_WM_TIMER()
	ON_BN_CLICKED(IDW_OPEN, OnOpen)
	ON_BN_CLICKED(IDW_PK3, OnPk3)
	ON_BN_CLICKED(IDW_TEX, OnTexture)
	ON_CBN_SELCHANGE(IDW_LOOK, OnLook)
	ON_BN_CLICKED(IDW_YUP, OnOption)
	ON_BN_CLICKED(IDW_MIRROR, OnOption)
	ON_BN_CLICKED(IDW_FLIP, OnOption)
	ON_BN_CLICKED(IDW_FLAP, OnOption)
	ON_BN_CLICKED(IDW_RIPPLE, OnOption)
	ON_BN_CLICKED(IDW_TURN, OnTurn)
	ON_BN_CLICKED(IDW_RUN, OnRun)
	ON_BN_CLICKED(IDW_RESET, OnReset)
	ON_BN_CLICKED(IDW_SAVE, OnSave)
	ON_NOTIFY(LVN_ITEMCHANGED, IDW_LIST, OnListChange)
END_MESSAGE_MAP()

}	// anonymous namespace

void WingClip_Show(CWnd *pParent)
{
	if (!Model_GetPrimaryHandle()) { AfxMessageBox("Open a player model first."); return; }
	if (g_pClip) { g_pClip->ShowWindow(SW_SHOW); Studio_Adopt(g_pClip, "Wing Clipper"); return; }

	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Wing Clipper", 330, 322, DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX);
	t.Add(C | SS_LEFT, 8, 8, 200, 10, 0xFFFF, CDlgTemplate::STATIC, L"1. The wings");
	t.Add(C | T | BS_PUSHBUTTON, 8, 20, 76, 14, IDW_OPEN, CDlgTemplate::BUTTON, L"Open a file...");
	t.Add(C | T | BS_PUSHBUTTON, 88, 20, 76, 14, IDW_PK3, CDlgTemplate::BUTTON, L"From a pk3...");
	t.Add(C | SS_LEFT | SS_PATHELLIPSIS | SS_NOPREFIX, 170, 22, 152, 10, IDW_FILE, CDlgTemplate::STATIC, L"");
	t.AddCls(C | T | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, 8, 38, 314, 54, IDW_LIST, L"SysListView32");
	t.Add(C | T | BS_PUSHBUTTON, 8, 96, 62, 14, IDW_TEX, CDlgTemplate::BUTTON, L"Texture...");
	t.Add(C | SS_LEFT, 78, 99, 22, 10, 0xFFFF, CDlgTemplate::STATIC, L"Look:");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 102, 97, 100, 100, IDW_LOOK, CDlgTemplate::COMBOBOX, L"");
	t.Add(C | T | BS_AUTOCHECKBOX, 8, 116, 150, 11, IDW_MIRROR, CDlgTemplate::BUTTON, L"The file has one wing: make the other");
	t.Add(C | T | BS_AUTOCHECKBOX, 170, 116, 150, 11, IDW_YUP, CDlgTemplate::BUTTON, L"Lying down? Stand them up (Y is up)");
	t.Add(C | T | BS_AUTOCHECKBOX, 8, 130, 150, 11, IDW_FLIP, CDlgTemplate::BUTTON, L"Swap front and back");
	t.Add(C | T | BS_PUSHBUTTON, 170, 129, 90, 14, IDW_TURN, CDlgTemplate::BUTTON, L"Turn by 90 degrees");

	auto slider = [&](int i, short x, short y)
	{
		t.Add(C | SS_LEFT, x, y + 2, 62, 10, 0xFFFF, CDlgTemplate::STATIC, g_sl[i].label);
		t.AddCls(C | T | TBS_HORZ | TBS_NOTICKS, x + 60, y, 60, 13, (WORD)(IDW_SLIDER + i), L"msctls_trackbar32");
		t.Add(C | SS_LEFT, x + 121, y + 2, 32, 10, (WORD)(IDW_VALUE + i), CDlgTemplate::STATIC, L"");
	};
	t.Add(C | SS_LEFT, 8, 150, 200, 10, 0xFFFF, CDlgTemplate::STATIC, L"2. Where they sit");
	for (int i = 0; i < 6; i++) slider(i, i % 2 ? 170 : 8, (short)(162 + (i / 2) * 15));
	t.Add(C | SS_LEFT, 8, 212, 60, 10, 0xFFFF, CDlgTemplate::STATIC, L"3. The beat");
	t.Add(C | T | BS_AUTOCHECKBOX, 70, 211, 40, 11, IDW_FLAP, CDlgTemplate::BUTTON, L"Flap");
	t.Add(C | T | BS_AUTOCHECKBOX, 114, 211, 120, 11, IDW_RIPPLE, CDlgTemplate::BUTTON, L"Ripple a little when standing");
	t.Add(C | T | BS_AUTOCHECKBOX, 240, 211, 82, 11, IDW_RUN, CDlgTemplate::BUTTON, L"Run (to watch it)");
	for (int i = 6; i < 10; i++) slider(i, i % 2 ? 170 : 8, (short)(225 + ((i - 6) / 2) * 15));
	t.Add(C | SS_LEFT | SS_SUNKEN | SS_NOPREFIX, 8, 260, 314, 20, IDW_INFO, CDlgTemplate::STATIC, L"");
	t.Add(C | SS_LEFT, 8, 287, 78, 10, 0xFFFF, CDlgTemplate::STATIC, L"4. New character name:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL, 88, 285, 110, 13, IDW_NAME, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_PUSHBUTTON, 204, 284, 118, 14, IDW_SAVE, CDlgTemplate::BUTTON, L"Save as a new character...");
	t.Add(C | T | BS_PUSHBUTTON, 204, 302, 58, 14, IDW_RESET, CDlgTemplate::BUTTON, L"Sliders back");
	t.Add(C | T | BS_PUSHBUTTON, 266, 302, 56, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Close");

	CClipDlg *p = new CClipDlg;
	std::string why = p->TakeModel();
	if (!why.empty()) { delete p; AfxMessageBox(why.c_str()); return; }
	INITCOMMONCONTROLSEX ic = { sizeof(ic), ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES }; ::InitCommonControlsEx(&ic);
	if (!p->CreateIndirect(t.Get(), pParent)) { delete p; return; }
	g_pClip = p;
	p->ShowWindow(SW_SHOW);
	Studio_Adopt(p, "Wing Clipper");
}

bool WingClip_IsDirty(void) { return g_pClip && g_pClip->m_bDirty; }
bool WingClip_SaveNow(void) { if (WingClip_IsDirty()) g_pClip->OnSave(); return !WingClip_IsDirty(); }


// the auto-save (session.cpp)
bool WingClip_GetWork(std::string &text, std::string &model)
{
	if (!WingClip_IsDirty() || g_pClip->m_parts.empty()) return false;
	text = g_pClip->Work(); model = g_pClip->m_origPath;
	return true;
}
bool WingClip_RestoreWork(const std::string &text)
{
	if (WingClip_IsDirty()) return false;
	WingClip_Show(AfxGetMainWnd());
	return g_pClip && g_pClip->SetWork(text);
}

bool WingClip_IsPreview(void) { return g_pClip != NULL && !g_pClip->m_previewKey.empty() && Edit_ModelKey() == g_pClip->m_previewKey; }

// for tests and the command line: opens the window with a wing file on disk
void WingClip_OpenFile(CWnd *pParent, const char *psPath) { WingClip_Show(pParent); if (g_pClip) g_pClip->LoadWing(Fwd(psPath), false); }
