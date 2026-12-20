// Filename:-	dlg_template.h
//
// Builds a dialog template in memory, so the windows Mini-Studio adds need no resource editor.
// Units are dialog units, as in a .rc file.
//
#ifndef DLG_TEMPLATE_H
#define DLG_TEMPLATE_H

#include <vector>

class CDlgTemplate
{
public:
	enum { BUTTON = 0x0080, EDIT = 0x0081, STATIC = 0x0082, LISTBOX = 0x0083, SCROLLBAR = 0x0084, COMBOBOX = 0x0085 };

	CDlgTemplate(const wchar_t *psTitle, short cx, short cy, DWORD style = DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME)
	{
		W(LOWORD(style)); W(HIWORD(style));
		W(0); W(0);						// extended style
		m_countAt = m_t.size(); W(0);	// item count, filled in as items are added
		W(0); W(0); W(cx); W(cy);
		W(0); W(0);						// no menu, default class
		S(psTitle);
		W(9); S(L"Segoe UI");			// the font Windows itself uses
	}

	// a control of a predefined class (BUTTON, EDIT, ...)
	void Add(DWORD style, short x, short y, short cx, short cy, WORD id, WORD cls, const wchar_t *text)
	{
		Head(style, x, y, cx, cy, id);
		W(0xFFFF); W(cls);
		S(text);
		W(0);
		m_t[m_countAt]++;
	}
	// a control named by its window class ("SysListView32", "SysTabControl32", ...)
	void AddCls(DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t *cls, const wchar_t *text = L"")
	{
		Head(style, x, y, cx, cy, id);
		S(cls);
		S(text);
		W(0);
		m_t[m_countAt]++;
	}
	LPCDLGTEMPLATE Get() const { return (LPCDLGTEMPLATE)&m_t[0]; }

private:
	std::vector<WORD> m_t;
	size_t m_countAt;
	void W(WORD w) { m_t.push_back(w); }
	void S(const wchar_t *s) { do { m_t.push_back(*s); } while (*s++); }
	void Align() { while ((m_t.size() * 2) % 4) m_t.push_back(0); }
	void Head(DWORD style, short x, short y, short cx, short cy, WORD id)
	{
		Align();
		W(LOWORD(style)); W(HIWORD(style));
		W(0); W(0);
		W(x); W(y); W(cx); W(cy);
		W(id);
	}
};

#endif	// #ifndef DLG_TEMPLATE_H
