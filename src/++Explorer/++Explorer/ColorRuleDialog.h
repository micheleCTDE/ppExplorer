#ifndef COLORRULEDIALOG_INCLUDED
#define COLORRULEDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "++Explorer_internal.h"    


class CColorRuleDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CColorRuleDialog& GetClassInstance();
	static CColorRuleDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,ColorRule_t *pColorRule,BOOL bEdit);
	~CColorRuleDialog();  

	LRESULT CALLBACK FgColorProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);

protected:

	BOOL OnInitDialog();
	BOOL OnCommand(WPARAM wParam,LPARAM lParam);
	void OnOk();
	void OnChangeColor(bool bFgColor);
	void SaveState();

	// CDialogSettings members
	void SaveExtraRegistrySettings(HKEY hKey);
	void LoadExtraRegistrySettings(HKEY hKey);
	void SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void DecodeExtraXMLSettings(TCHAR *szStrName,TCHAR *szStrValue);

private:

	CColorRuleDialog();
	CColorRuleDialog(const CColorRuleDialog&);							// not defined
	CColorRuleDialog& operator=(const CColorRuleDialog&);		// not defined

	BOOL m_bEdit;
	ColorRule_t	*m_pColorRule;
	COLORREF m_FgColor;
	COLORREF m_BgColor;

	// Persistent members
	COLORREF m_FgInitColor;
	COLORREF m_BgInitColor;
	COLORREF m_cfCustomColors[16];
};

#endif