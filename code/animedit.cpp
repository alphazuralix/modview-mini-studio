// Filename:-	animedit.cpp
//
// Animation editor, the window (see animedit.h; the keys and the skeleton writing are in animkeys.cpp).
//
// Pick an animation and a bone, go to a frame, move the sliders: that sets a key there. Between keys the movement is blended.
// The change is added on top of the game's own movement, so a single key changes the pose of the whole animation, and keys at
// zero before and after limit it to a part. Saving writes a copy of the skeleton for this character only, and a copy of its
// model that uses it, into a pk3 of their own.
//

#include "stdafx.h"
#include "includes.h"
#include "ModView.h"
#include "model.h"
#include "mdx_format.h"
#include "generic_stuff.h"
#include "pk3.h"
#include "recolor.h"
#include "recolor_ui.h"
#include "edit_common.h"
#include "ui_layout.h"
#include "studio.h"
#include "dlg_template.h"
#include "wingclip.h"
#include "animkeys.h"
#include "animedit.h"
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <commctrl.h>

namespace {

std::string Lower(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }
std::string Fwd(std::string s) { for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\') s[i] = '/'; return s; }
std::string NameOf(const std::string &p) { std::string f = Fwd(p); size_t i = f.find_last_of('/'); return i == std::string::npos ? f : f.substr(i + 1); }

bool ReadGame(const std::string &rel, std::string &out)
{
	void *p = NULL;
	int n = LoadFile((Edit_BaseFolder() + rel).c_str(), &p, false);
	if (n < 0 || !p) return false;
	out.assign((const char *)p, n);
	free(p);
	return true;
}

// what the renderer adds while the window is open
AnimEdits_t				g_edits;
std::vector<GlaBone_t>	g_bones;
std::string				g_animName;		// the skeleton being edited, as its file calls itself
bool					g_bLive = false, g_bShowOriginal = false;

// what the bones are to people
struct Friendly_t { const char *bone, *label; };
const Friendly_t g_friendly[] = {
	{ "pelvis", "Hips (whole body)" }, { "lower_lumbar", "Belly" }, { "upper_lumbar", "Waist" }, { "thoracic", "Chest" }, { "cervical", "Neck" }, { "cranium", "Head" },
	{ "rclavical", "Right shoulder" }, { "rhumerus", "Right upper arm" }, { "rradius", "Right lower arm" }, { "rhand", "Right hand" },
	{ "lclavical", "Left shoulder" }, { "lhumerus", "Left upper arm" }, { "lradius", "Left lower arm" }, { "lhand", "Left hand" },
	{ "rfemuryz", "Right upper leg" }, { "rtibia", "Right lower leg" }, { "rtalus", "Right foot" },
	{ "lfemuryz", "Left upper leg" }, { "ltibia", "Left lower leg" }, { "ltalus", "Left foot" }, { "jaw", "Jaw" }, { "model_root", "Everything" },
};
bool IsArm(const std::string &b) { return b.find("humerus") != std::string::npos || b.find("radius") != std::string::npos || b.find("hand") != std::string::npos || b.find("clavical") != std::string::npos || b.find("_d") != std::string::npos; }

enum { IDN_ANIM = 1800, IDN_PICK, IDN_FRAME, IDN_FRAMETXT, IDN_PREV, IDN_NEXT, IDN_PLAY, IDN_ORIG, IDN_BONE, IDN_LIST, IDN_DEL, IDN_CLEAR, IDN_ZERO, IDN_OPEN, IDN_KEEP, IDN_SAVE, IDN_INFO,
	IDN_SL = 1820, IDN_LB = 1830, IDN_VAL = 1840 };

class CAnimDlg : public CDialog
{
public:
	UI_LAYOUT_DECLARE(CDialog)
	std::string m_modelKey, m_model, m_folder, m_path, m_anim;	// m_anim: the skeleton's game path
	std::vector<std::string> m_boneName;		// per line of the bone list, lower case
	int		m_seq;								// index in g_edits
	bool	m_bDirty, m_bPlay;
	int		m_lastFrame;

	CAnimDlg() : m_seq(-1), m_bDirty(false), m_bPlay(false), m_lastFrame(-1) {}

	ModelContainer_t *C() { return ModelContainer_FindFromModelHandle(Model_GetPrimaryHandle()); }
	bool Ours() { return Edit_ModelKey() == m_modelKey; }
	void Info(const std::string &s) { SetDlgItemText(IDN_INFO, s.c_str()); }
	CListBox *List() { return (CListBox *)GetDlgItem(IDN_LIST); }
	std::string Bone() { int i = (int)SendDlgItemMessage(IDN_BONE, CB_GETCURSEL, 0, 0); return i >= 0 && i < (int)m_boneName.size() ? m_boneName[i] : ""; }
	bool Valid() { return m_seq >= 0 && m_seq < (int)g_edits.size(); }		// an animation is picked (not so after the model failed to open again)
	int  Frame() { return (int)SendDlgItemMessage(IDN_FRAME, TBM_GETPOS, 0, 0); }

	// "" = fine
	std::string TakeModel()
	{
		m_modelKey = Edit_ModelKey(); m_model = Lower(Edit_ModelName()); m_folder = Lower(Edit_ModelFolder()); m_path = Fwd((LPCSTR)AppVars.strLoadedModelPath);
		ModelContainer_t *c = C(); std::string glm, gla;
		if (!c || m_path.size() < 4 || Lower(m_path.substr(m_path.size() - 4)) != ".glm" || m_folder.compare(0, 15, "models/players/") != 0) return "Open a player model first (a .glm in models/players).";
		if (Pk3_InOverlay(m_path.c_str())) return "The model on screen is a preview. Save it in the Wing Clipper and open the saved character first.";
		if (c->SequenceList.empty()) return "This model has no list of animations (animation.cfg), so there is nothing to edit.";
		if (!ReadGame(m_folder + "/" + NameOf(m_path), glm) || glm.size() < 164) return "The model file could not be read.";
		m_anim = Fwd(std::string(glm.c_str() + 72, strnlen(glm.c_str() + 72, 64))); int nf;
		if (!ReadGame(m_anim + ".gla", gla) || !Gla_Bones(gla, g_bones, nf)) return "The skeleton this model uses (" + m_anim + ".gla) could not be read.";
		g_animName = std::string(gla.c_str() + 8, strnlen(gla.c_str() + 8, 64));
		return "";
	}

	virtual BOOL OnInitDialog()
	{
		CDialog::OnInitDialog();
		std::vector<std::string> low; for (size_t i = 0; i < g_bones.size(); i++) low.push_back(Lower(g_bones[i].name));
		for (int i = 0; i < (int)(sizeof(g_friendly) / sizeof(g_friendly[0])); i++) if (std::find(low.begin(), low.end(), g_friendly[i].bone) != low.end())
		{ SendDlgItemMessage(IDN_BONE, CB_ADDSTRING, 0, (LPARAM)(std::string(g_friendly[i].label) + "   (" + g_friendly[i].bone + ")").c_str()); m_boneName.push_back(g_friendly[i].bone); }
		for (size_t i = 0; i < low.size(); i++) if (std::find(m_boneName.begin(), m_boneName.end(), low[i]) == m_boneName.end()) { SendDlgItemMessage(IDN_BONE, CB_ADDSTRING, 0, (LPARAM)g_bones[i].name.c_str()); m_boneName.push_back(low[i]); }
		SendDlgItemMessage(IDN_BONE, CB_SETCURSEL, m_boneName.size() > 3 ? 3 : 0, 0);
		for (int i = 0; i < 6; i++) { SendDlgItemMessage(IDN_SL + i, TBM_SETRANGEMIN, FALSE, i < 3 ? -120 : -80); SendDlgItemMessage(IDN_SL + i, TBM_SETRANGEMAX, TRUE, i < 3 ? 120 : 80); }
		CAutoLayout::Growers_t g; g.push_back(std::make_pair((UINT)IDN_LIST, 1.0f));
		m_lay.Finish(this, "Win_AnimEdit", g);
		g_edits.clear(); g_bLive = true; g_bShowOriginal = false;
		ModelContainer_t *c = C();
		int s = c->iSequenceLockNumber_Primary >= 0 ? c->iSequenceLockNumber_Primary : Model_Sequence_IndexForName(c, "BOTH_STAND1");
		SetAnim(s >= 0 && s < (int)c->SequenceList.size() ? s : 0);
		BoneChanged();
		SetTimer(1, 60, NULL);
		return TRUE;
	}

	void SetAnim(int s)
	{
		ModelContainer_t *c = C(); if (!c || s < 0 || s >= (int)c->SequenceList.size()) return;
		const Sequence_t &q = c->SequenceList[s];
		for (size_t i = 0; i < g_edits.size(); ) if (g_edits[i].bones.empty()) g_edits.erase(g_edits.begin() + i); else i++;		// only looked at
		m_seq = -1; for (size_t i = 0; i < g_edits.size(); i++) if (Lower(g_edits[i].name) == Lower(q.sName)) m_seq = (int)i;
		if (m_seq < 0) { AnimSeqEdit_t e; e.name = q.sName; e.first = q.iStartFrame; e.count = (std::max)(1, q.iFrameCount); e.loop = q.iLoopFrame >= 0; m_seq = (int)g_edits.size(); g_edits.push_back(e); }
		SetDlgItemText(IDN_ANIM, q.sName);
		Model_Sequence_Lock(Model_GetPrimaryHandle(), s, true);
		SendDlgItemMessage(IDN_FRAME, TBM_SETRANGEMIN, FALSE, 0); SendDlgItemMessage(IDN_FRAME, TBM_SETRANGEMAX, TRUE, g_edits[m_seq].count - 1);
		GoTo(0); FillList();
		// others that show the same frames change with it
		std::string also; int n = 0;
		for (size_t i = 0; i < c->SequenceList.size(); i++)
		{
			const Sequence_t &o = c->SequenceList[i];
			if ((int)i != s && o.iStartFrame < q.iStartFrame + q.iFrameCount && o.iStartFrame + o.iFrameCount > q.iStartFrame) { if (++n <= 3) also += (n > 1 ? ", " : "") + std::string(o.sName); }
		}
		char b[80]; sprintf(b, "%d frames, %d per second. ", q.iFrameCount, abs(q.iFPS));
		Info(b + (n ? "The game uses the same frames for " + also + (n > 3 ? " and more" : "") + ", so those change too." : std::string("Go to a frame and move a slider: that sets a key there.")));
	}
	void GoTo(int f)
	{
		ModelContainer_t *c = C(); if (!c || !Valid()) return;
		f = (std::max)(0, (std::min)(f, g_edits[m_seq].count - 1));
		c->iCurrentFrame_Primary = c->iOldFrame_Primary = g_edits[m_seq].first + f;
		SendDlgItemMessage(IDN_FRAME, TBM_SETPOS, TRUE, f); FrameShown(f); ModelList_ForceRedraw();
	}
	void FrameShown(int f) { if (!Valid()) return; m_lastFrame = f; char b[40]; sprintf(b, "%d of %d", f + 1, g_edits[m_seq].count); SetDlgItemText(IDN_FRAMETXT, b); ShowSliders(); }
	void ShowSliders()
	{
		if (!Valid()) return;
		AnimKey_t k = { { 0, 0, 0, 0, 0, 0 } }; AnimSeqEdit_t &e = g_edits[m_seq]; std::map<std::string, AnimTrack_t>::iterator it = e.bones.find(Bone());
		if (it != e.bones.end() && !AnimKeys_At(e, it->second, Frame(), k)) memset(&k, 0, sizeof(k));
		for (int i = 0; i < 6; i++) { SendDlgItemMessage(IDN_SL + i, TBM_SETPOS, TRUE, (int)floorf(k.v[i] * (i < 3 ? 1 : 4) + 0.5f)); ShowVal(i, k.v[i]); }
	}
	void ShowVal(int i, float v) { char b[32]; sprintf(b, i < 3 ? "%+.0f deg" : "%+.2f", v); SetDlgItemText(IDN_VAL + i, b); }
	void BoneChanged()
	{
		std::string b = Bone(); bool arm = IsArm(b);
		SetDlgItemText(IDN_LB + 0, arm ? "Twist" : "Bend forward / back"); SetDlgItemText(IDN_LB + 1, arm ? "Down / up" : "Lean sideways"); SetDlgItemText(IDN_LB + 2, arm ? "Swing forward / back" : "Turn left / right");
		if (Ours()) Model_SetBoneHighlight(Model_GetPrimaryHandle(), b.c_str());
		if (m_seq >= 0) ShowSliders();
	}
	void FillList(const std::string &bone = "", int frame = -1)
	{
		CListBox *l = List(); l->ResetContent(); m_rows.clear(); if (!Valid()) return;
		AnimSeqEdit_t &e = g_edits[m_seq];
		for (std::map<std::string, AnimTrack_t>::iterator it = e.bones.begin(); it != e.bones.end(); ++it) for (AnimTrack_t::iterator k = it->second.begin(); k != it->second.end(); ++k)
		{
			std::string label = it->first; for (int i = 0; i < (int)(sizeof(g_friendly) / sizeof(g_friendly[0])); i++) if (it->first == g_friendly[i].bone) label = g_friendly[i].label;
			const float *v = k->second.v; char b[256]; sprintf(b, "%.80s, frame %d:   turned %+.0f / %+.0f / %+.0f", label.c_str(), k->first + 1, v[0], v[1], v[2]);
			if (fabsf(v[3]) + fabsf(v[4]) + fabsf(v[5]) > 0.01f) sprintf(b + strlen(b), "   moved %+.2f / %+.2f / %+.2f", v[3], v[4], v[5]);
			int n = l->AddString(b); m_rows.push_back(std::make_pair(it->first, k->first)); if (it->first == bone && k->first == frame) l->SetCurSel(n);
		}
	}
	std::vector< std::pair<std::string, int> > m_rows;

	void SetKey(const AnimKey_t &k) { std::string b = Bone(); if (b.empty() || !Valid()) return; g_edits[m_seq].bones[b][Frame()] = k; m_bDirty = true; FillList(b, Frame()); ModelList_ForceRedraw(); }
	void Stop() { if (m_bPlay) { m_bPlay = false; CheckDlgButton(IDN_PLAY, BST_UNCHECKED); Model_StopAnim(); } }

	afx_msg void OnHScroll(UINT n, UINT pos, CScrollBar *p)
	{
		int id = p ? p->GetDlgCtrlID() : 0;
		if (!Ours() || !Valid()) return;
		if (id == IDN_FRAME) { Stop(); GoTo(Frame()); return; }
		if (id >= IDN_SL && id < IDN_SL + 6)
		{
			Stop(); AnimKey_t k = { { 0, 0, 0, 0, 0, 0 } }; AnimSeqEdit_t &e = g_edits[m_seq]; std::map<std::string, AnimTrack_t>::iterator it = e.bones.find(Bone());
			if (it != e.bones.end() && !AnimKeys_At(e, it->second, Frame(), k)) memset(&k, 0, sizeof(k));
			int i = id - IDN_SL; k.v[i] = (int)SendDlgItemMessage(id, TBM_GETPOS, 0, 0) / (i < 3 ? 1.0f : 4.0f);
			ShowVal(i, k.v[i]); SetKey(k); return;
		}
		CDialog::OnHScroll(n, pos, p);
	}
	afx_msg void OnTimer(UINT_PTR id)
	{
		if (id != 1) { CDialog::OnTimer(id); return; }
		bool ours = Ours(); if (ours != g_bLive) { g_bLive = ours; if (!ours) Info("Another model was opened. Close this window and open it again for that one."); }
		if (!ours || m_seq < 0 || m_seq >= (int)g_edits.size() || !m_bPlay) return;
		ModelContainer_t *c = C(); int f = c->iCurrentFrame_Primary - g_edits[m_seq].first;
		if (f != m_lastFrame && f >= 0 && f < g_edits[m_seq].count) { SendDlgItemMessage(IDN_FRAME, TBM_SETPOS, TRUE, f); FrameShown(f); }
	}
	afx_msg void OnPick()
	{
		ModelContainer_t *c = C(); if (!Ours() || !c) return;
		std::vector<std::string> v; for (size_t i = 0; i < c->SequenceList.size(); i++) v.push_back(c->SequenceList[i].sName);
		std::string pick; if (!PickFromList(this, "Which animation?", v, "", pick)) return;
		int s = Model_Sequence_IndexForName(c, pick.c_str()); if (s >= 0) { Stop(); SetAnim(s); }
	}
	afx_msg void OnPrev() { if (Ours()) { Stop(); GoTo(Frame() - 1); } }
	afx_msg void OnNext() { if (Ours()) { Stop(); GoTo(Frame() + 1); } }
	afx_msg void OnPlay() { if (!Ours()) return; m_bPlay = IsDlgButtonChecked(IDN_PLAY) != 0; if (m_bPlay) Model_StartAnim(true); else { Model_StopAnim(); GoTo(Frame()); } }
	afx_msg void OnOrig() { g_bShowOriginal = IsDlgButtonChecked(IDN_ORIG) != 0; ModelList_ForceRedraw(); }
	afx_msg void OnBone() { BoneChanged(); }
	afx_msg void OnListSel()
	{
		int i = List()->GetCurSel(); if (i < 0 || i >= (int)m_rows.size() || !Ours()) return;
		std::pair<std::string, int> r = m_rows[i]; Stop();
		for (size_t k = 0; k < m_boneName.size(); k++) if (m_boneName[k] == r.first) SendDlgItemMessage(IDN_BONE, CB_SETCURSEL, k, 0);
		GoTo(r.second); BoneChanged();
	}
	afx_msg void OnDel()
	{
		if (!Valid()) return;
		int i = List()->GetCurSel(); if (i < 0 || i >= (int)m_rows.size()) { Info("Select a key in the list first."); return; }
		std::map<std::string, AnimTrack_t> &b = g_edits[m_seq].bones; b[m_rows[i].first].erase(m_rows[i].second); if (b[m_rows[i].first].empty()) b.erase(m_rows[i].first);
		m_bDirty = true; FillList(); ShowSliders(); ModelList_ForceRedraw();
	}
	afx_msg void OnClear()
	{
		if (!Valid() || g_edits[m_seq].bones.empty()) return;
		if (AfxMessageBox(("Take every key out of " + g_edits[m_seq].name + "?").c_str(), MB_YESNO | MB_ICONQUESTION) != IDYES) return;
		g_edits[m_seq].bones.clear(); m_bDirty = true; FillList(); ShowSliders(); ModelList_ForceRedraw();
	}
	afx_msg void OnZero() { if (!Ours()) return; Stop(); AnimKey_t k = { { 0, 0, 0, 0, 0, 0 } }; SetKey(k); ShowSliders(); Info("From this frame the bone is back at the game's own movement."); }

	bool Any() { for (size_t i = 0; i < g_edits.size(); i++) if (!g_edits[i].bones.empty()) return true; return false; }
	AnimEdits_t Used() { AnimEdits_t e; for (size_t i = 0; i < g_edits.size(); i++) if (!g_edits[i].bones.empty()) e.push_back(g_edits[i]); return e; }
	afx_msg void OnKeep() { KeepWork(); }
	bool KeepWork()
	{
		if (!Any()) { Info("There are no keys yet."); return false; }
		CFileDialog dlg(FALSE, "msanim", (m_model + ".msanim").c_str(), OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR, "Animation edits (*.msanim)|*.msanim||", this);
		if (dlg.DoModal() != IDOK) return false;
		std::string t = AnimKeys_ToText(Used(), m_model);
		if (!File_WriteSafe(dlg.GetPathName(), t.data(), t.size())) { AfxMessageBox("The file could not be written."); return false; }
		m_bDirty = false; Info("Saved. Open it again here to go on later."); return true;
	}
	afx_msg void OnOpenWork()
	{
		if (!Ours()) return;
		if (m_bDirty && AfxMessageBox("Your changes here are not saved. Open another file anyway?", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
		CFileDialog dlg(TRUE, "msanim", NULL, OFN_HIDEREADONLY | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR, "Animation edits (*.msanim)|*.msanim||", this);
		if (dlg.DoModal() == IDOK) OpenWork((LPCSTR)dlg.GetPathName());
	}
	bool OpenWork(const std::string &path)
	{
		std::string t; FILE *f = fopen(path.c_str(), "rb"); if (f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) t.append(b, n); fclose(f); }
		return TakeWork(t);
	}
	bool TakeWork(const std::string &t)
	{
		AnimEdits_t e; if (!AnimKeys_FromText(t, e)) { AfxMessageBox("That is not a file with animation edits."); return false; }
		// where the animations are in this model's skeleton now
		ModelContainer_t *c = C(); std::string gone; AnimEdits_t ok; int late = 0; if (!c) return false;
		for (size_t i = 0; i < e.size(); i++) { int s = Model_Sequence_IndexForName(c, e[i].name.c_str()); if (s < 0) { gone += "  " + e[i].name + "\n"; continue; } const Sequence_t &q = c->SequenceList[s]; e[i].first = q.iStartFrame; e[i].count = (std::max)(1, q.iFrameCount); e[i].loop = q.iLoopFrame >= 0;
			// the animation may be shorter here than where the work was made: keys past its end can't be seen or reached
			for (std::map<std::string, AnimTrack_t>::iterator it = e[i].bones.begin(); it != e[i].bones.end(); ) { AnimTrack_t &k = it->second; while (!k.empty() && k.rbegin()->first >= e[i].count) { k.erase(--k.end()); late++; } if (k.empty()) it = e[i].bones.erase(it); else ++it; }
			ok.push_back(e[i]); }
		if (ok.empty()) { AfxMessageBox("This model has none of the animations in that file."); return false; }
		Stop(); g_edits = ok; m_bDirty = false; SetAnim(Model_Sequence_IndexForName(c, ok[0].name.c_str()));
		if (!gone.empty()) AfxMessageBox(("This model doesn't have these animations, so they were left out:\n\n" + gone).c_str());
		if (late) AfxMessageBox((std::to_string((long long)late) + " key(s) were left out: these animations are shorter on this model.").c_str());
		return true;
	}

	// reads the model again from the game's files and goes on with the same animation, without keys
	void Reload()
	{
		std::string anim = m_seq >= 0 ? g_edits[m_seq].name : ""; int f = Frame();
		Stop(); g_bLive = false; g_edits.clear(); m_seq = -1; m_bDirty = false;
		float v[6] = { AppVars.xPos, AppVars.yPos, AppVars.zPos, AppVars.rotAngleX, AppVars.rotAngleY, AppVars.rotAngleZ };
		if (!Model_LoadPrimary(std::string(m_path).c_str()) || !TakeModel().empty()) { Info("Saved, but the model could not be opened again. Close this window and open it yourself."); m_modelKey.clear(); return; }
		AppVars.xPos = v[0]; AppVars.yPos = v[1]; AppVars.zPos = v[2]; AppVars.rotAngleX = v[3]; AppVars.rotAngleY = v[4]; AppVars.rotAngleZ = v[5];
		g_bLive = true; SetAnim((std::max)(0, Model_Sequence_IndexForName(C(), anim.c_str()))); GoTo(f); BoneChanged();
	}
	afx_msg void OnSave()
	{
		if (!Ours()) { AfxMessageBox("Another model was opened since. Close this window and open it again for that one."); return; }
		if (!Any()) { AfxMessageBox("There are no keys yet. Go to a frame, pick a bone and move a slider."); return; }
		std::string glm, gla, out, err, rel = m_folder + "/" + NameOf(m_path), name = "models/players/_humanoid/_humanoid_" + m_model + "_anim"; int changed = 0;
		{
			CWaitCursor wait;
			if (!ReadGame(rel, glm) || glm.size() < 164 || !ReadGame(m_anim + ".gla", gla)) { AfxMessageBox("The model or its skeleton could not be read again."); return; }
			if (!AnimKeys_Bake(gla, Used(), name, out, changed, err)) { AfxMessageBox(err.c_str(), MB_ICONWARNING); return; }
		}
		if (!changed) { AfxMessageBox("The keys are all at zero, so nothing would change."); return; }
		std::string n = name; n.resize(64, '\0'); memcpy(&glm[72], n.data(), 64);
		FileBundle_t files; files.push_back(std::make_pair(rel, glm)); files.push_back(std::make_pair(name + ".gla", out));
		std::string source = Pk3Out_ModelSource(), dir = source.empty() ? Edit_BaseFolder() : Fwd(source).substr(0, Fwd(source).find_last_of('/') + 1), stem = NameOf(source);
		if (stem.size() > 4) stem.erase(stem.size() - 4);
		std::string addon = dir + (source.empty() ? "zzz_" + m_model : stem) + "_anim.pk3", report; int mode = PK3OUT_ADDON;
		if (!Pk3Out_Choose(this, "Save the animations", ("the changed animations of '" + m_model + "'").c_str(), source, addon, mode, addon)) return;
		bool ok = Pk3Out_Save(source, files, mode, addon, report);
		if (ok)
		{
			report += "\n\nOnly '" + m_model + "' moves differently: it has a copy of the skeleton of its own now. Other players see the change only if they have this pk3 too. "
				"The timing of hits and jumps is decided by the game and stays the same.";
		}
		if (ok) Reload();		// from now on they are the model's own movement
		AfxMessageBox(report.c_str(), ok ? MB_ICONINFORMATION : MB_ICONWARNING);
	}
	virtual void OnCancel()
	{
		if (m_bDirty && Any())
		{
			int a = ::MessageBox(m_hWnd, "Your changes are not in the game yet.\n\nYES = keep them in a file, to go on later\nNO = throw them away\nCANCEL = stay here", "Animation editor", MB_YESNOCANCEL | MB_ICONQUESTION);
			if (a == IDCANCEL || (a == IDYES && !KeepWork())) return;
		}
		Stop(); if (Ours()) Model_SetBoneHighlight(Model_GetPrimaryHandle(), iITEMHIGHLIGHT_NONE);
		m_lay.SaveRect(this); DestroyWindow();
	}
	virtual void OnOK() {}
	virtual void PostNcDestroy();
	DECLARE_MESSAGE_MAP()
};

CAnimDlg *g_pAnim = NULL;
void CAnimDlg::PostNcDestroy() { if (g_pAnim == this) g_pAnim = NULL; g_edits.clear(); g_bLive = false; ModelList_ForceRedraw(); delete this; }

BEGIN_MESSAGE_MAP(CAnimDlg, CDialog)
	UI_LAYOUT_MAP()
	ON_WM_HSCROLL()
	ON_WM_TIMER()
	ON_BN_CLICKED(IDN_PICK, OnPick)
	ON_BN_CLICKED(IDN_PREV, OnPrev)
	ON_BN_CLICKED(IDN_NEXT, OnNext)
	ON_BN_CLICKED(IDN_PLAY, OnPlay)
	ON_BN_CLICKED(IDN_ORIG, OnOrig)
	ON_CBN_SELCHANGE(IDN_BONE, OnBone)
	ON_LBN_SELCHANGE(IDN_LIST, OnListSel)
	ON_BN_CLICKED(IDN_DEL, OnDel)
	ON_BN_CLICKED(IDN_CLEAR, OnClear)
	ON_BN_CLICKED(IDN_ZERO, OnZero)
	ON_BN_CLICKED(IDN_OPEN, OnOpenWork)
	ON_BN_CLICKED(IDN_KEEP, OnKeep)
	ON_BN_CLICKED(IDN_SAVE, OnSave)
END_MESSAGE_MAP()

}	// anonymous namespace

void AnimEdit_Bone(const void *pHeader, int iBone, int iFrame, float mat[3][4])
{
	if (!g_bLive || g_bShowOriginal || g_edits.empty() || iBone < 0 || iBone >= (int)g_bones.size()) return;
	const mdxaHeader_t *h = (const mdxaHeader_t *)pHeader;
	if (h->numBones != (int)g_bones.size() || _stricmp(h->name, g_animName.c_str())) return;		// another model's skeleton (a bolted-on one)
	std::string name;
	for (size_t e = 0; e < g_edits.size(); e++)
	{
		const AnimSeqEdit_t &s = g_edits[e];
		if (s.bones.empty() || iFrame < s.first || iFrame >= s.first + s.count) continue;
		if (name.empty()) name = Lower(g_bones[iBone].name);
		std::map<std::string, AnimTrack_t>::const_iterator it = s.bones.find(name);
		AnimKey_t k;
		if (it == s.bones.end() || !AnimKeys_At(s, it->second, iFrame - s.first, k)) continue;
		const float *b = g_bones[iBone].base, p[3] = { b[3], b[7], b[11] };
		AnimKeys_Apply(k, p, mat);
	}
}

void AnimEdit_Show(CWnd *pParent)
{
	if (!Model_GetPrimaryHandle()) { AfxMessageBox("Open a player model first."); return; }
	if (g_pAnim) { g_pAnim->ShowWindow(SW_SHOW); Studio_Adopt(g_pAnim, "Animations"); return; }
	const DWORD C = WS_CHILD | WS_VISIBLE, T = WS_TABSTOP;
	CDlgTemplate t(L"Animation editor", 330, 296, DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX);
	t.Add(C | SS_LEFT, 8, 10, 46, 10, 0xFFFF, CDlgTemplate::STATIC, L"Animation:");
	t.Add(C | T | WS_BORDER | ES_AUTOHSCROLL | ES_READONLY, 56, 8, 180, 13, IDN_ANIM, CDlgTemplate::EDIT, L"");
	t.Add(C | T | BS_PUSHBUTTON, 242, 7, 80, 14, IDN_PICK, CDlgTemplate::BUTTON, L"Pick another...");
	t.Add(C | SS_LEFT, 8, 28, 46, 10, 0xFFFF, CDlgTemplate::STATIC, L"Frame:");
	t.AddCls(C | T | TBS_HORZ | TBS_NOTICKS, 52, 25, 170, 14, IDN_FRAME, L"msctls_trackbar32");
	t.Add(C | SS_LEFT, 226, 28, 50, 10, IDN_FRAMETXT, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_PUSHBUTTON, 280, 25, 20, 14, IDN_PREV, CDlgTemplate::BUTTON, L"<");
	t.Add(C | T | BS_PUSHBUTTON, 302, 25, 20, 14, IDN_NEXT, CDlgTemplate::BUTTON, L">");
	t.Add(C | T | BS_AUTOCHECKBOX, 56, 42, 60, 11, IDN_PLAY, CDlgTemplate::BUTTON, L"Play");
	t.Add(C | T | BS_AUTOCHECKBOX, 120, 42, 160, 11, IDN_ORIG, CDlgTemplate::BUTTON, L"Show the original for comparison");
	t.Add(C | SS_LEFT, 8, 62, 46, 10, 0xFFFF, CDlgTemplate::STATIC, L"Body part:");
	t.Add(C | T | CBS_DROPDOWNLIST | WS_VSCROLL, 56, 60, 180, 220, IDN_BONE, CDlgTemplate::COMBOBOX, L"");
	const wchar_t *mv[3] = { L"Move sideways", L"Move forward / back", L"Move down / up" };
	for (int i = 0; i < 6; i++)
	{
		short y = (short)(80 + i * 15);
		t.Add(C | SS_LEFT, 8, y + 2, 84, 10, (WORD)(IDN_LB + i), CDlgTemplate::STATIC, i < 3 ? L"" : mv[i - 3]);
		t.AddCls(C | T | TBS_HORZ | TBS_NOTICKS, 92, y, 184, 13, (WORD)(IDN_SL + i), L"msctls_trackbar32");
		t.Add(C | SS_LEFT, 280, y + 2, 42, 10, (WORD)(IDN_VAL + i), CDlgTemplate::STATIC, L"");
	}
	t.Add(C | SS_LEFT, 8, 174, 200, 10, 0xFFFF, CDlgTemplate::STATIC, L"Keys in this animation:");
	t.Add(C | T | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 8, 186, 314, 44, IDN_LIST, CDlgTemplate::LISTBOX, L"");
	t.Add(C | T | BS_PUSHBUTTON, 8, 234, 116, 14, IDN_ZERO, CDlgTemplate::BUTTON, L"Back to normal at this frame");
	t.Add(C | T | BS_PUSHBUTTON, 128, 234, 60, 14, IDN_DEL, CDlgTemplate::BUTTON, L"Delete key");
	t.Add(C | T | BS_PUSHBUTTON, 192, 234, 60, 14, IDN_CLEAR, CDlgTemplate::BUTTON, L"Delete all");
	t.Add(C | SS_LEFT | SS_SUNKEN | SS_NOPREFIX, 8, 253, 314, 20, IDN_INFO, CDlgTemplate::STATIC, L"");
	t.Add(C | T | BS_PUSHBUTTON, 8, 278, 60, 14, IDN_OPEN, CDlgTemplate::BUTTON, L"Open work...");
	t.Add(C | T | BS_PUSHBUTTON, 72, 278, 60, 14, IDN_KEEP, CDlgTemplate::BUTTON, L"Save work...");
	t.Add(C | T | BS_PUSHBUTTON, 160, 278, 102, 14, IDN_SAVE, CDlgTemplate::BUTTON, L"Put it in the game...");
	t.Add(C | T | BS_PUSHBUTTON, 266, 278, 56, 14, IDCANCEL, CDlgTemplate::BUTTON, L"Close");

	CAnimDlg *p = new CAnimDlg;
	std::string why = p->TakeModel();
	if (!why.empty()) { delete p; AfxMessageBox(why.c_str()); return; }
	INITCOMMONCONTROLSEX ic = { sizeof(ic), ICC_BAR_CLASSES }; ::InitCommonControlsEx(&ic);
	if (!p->CreateIndirect(t.Get(), pParent)) { delete p; return; }
	g_pAnim = p;
	p->ShowWindow(SW_SHOW);
	Studio_Adopt(p, "Animations");
}

bool AnimEdit_IsDirty(void) { return g_pAnim && g_pAnim->m_bDirty && g_pAnim->Any(); }
bool AnimEdit_GetWork(std::string &text, std::string &modelPath)
{
	if (!AnimEdit_IsDirty()) return false;
	text = AnimKeys_ToText(g_pAnim->Used(), g_pAnim->m_model); modelPath = g_pAnim->m_path;
	return true;
}
bool AnimEdit_SaveNow(void) { return !AnimEdit_IsDirty() || g_pAnim->KeepWork(); }
bool AnimEdit_RestoreWork(const std::string &text)
{
	AnimEdit_Show(AfxGetMainWnd());
	if (!g_pAnim || !g_pAnim->Ours() || !g_pAnim->TakeWork(text)) return false;
	g_pAnim->m_bDirty = true;
	return true;
}
void AnimEdit_Shutdown(void) { g_bLive = false; }
