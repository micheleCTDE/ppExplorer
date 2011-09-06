#ifndef COLORRULEDIALOG_INCLUDED
#define COLORRULEDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"

class CColorRuleDialog;

class CColorRuleDialogPersistentSettings : public CDialogSettings
{
public:

	~CColorRuleDialogPersistentSettings();

	static CColorRuleDialogPersistentSettings &GetInstance();

protected:

	void			SaveExtraRegistrySettings(HKEY hKey);
	void			LoadExtraRegistrySettings(HKEY hKey);

	void			SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void			DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);

private:

	friend CColorRuleDialog;

	static const TCHAR SETTINGS_KEY[];

	CColorRuleDialogPersistentSettings();
	CColorRuleDialogPersistentSettings(const CColorRuleDialogPersistentSettings &);
	CColorRuleDialogPersistentSettings & operator=(const CColorRuleDialogPersistentSettings &);

	COLORREF	m_FgInitColor;
	COLORREF	m_BgInitColor;
	COLORREF	m_cfCustomColors[16];
};

class CColorRuleDialog : public CBaseDialog
{
public:

	CColorRuleDialog(HINSTANCE hInstance,int iResource,HWND hParent,ColorRule_t *pColorRule,BOOL bEdit);
	~CColorRuleDialog();

	LRESULT CALLBACK	FgColorProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnClose();

	void	SaveState();

private:

	void	OnOk();
	void	OnCancel();
	void	OnChangeColor(bool bFgColor);

	BOOL				 m_bEdit;
	ColorRule_t	*m_pColorRule;
	COLORREF		 m_FgColor;
	COLORREF		 m_BgColor;

	CColorRuleDialogPersistentSettings *m_pcrdps;
};

#endif