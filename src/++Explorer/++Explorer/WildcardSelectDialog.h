#ifndef WILDCARDSELECT_INCLUDED
#define WILDCARDSELECT_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"


class Explorerplusplus;  // To access the main application class 
class CWildcardSelectDialog;

class CWildcardSelectDialogPersistentSettings : public CDialogSettings
{
public:

	~CWildcardSelectDialogPersistentSettings();

	static			CWildcardSelectDialogPersistentSettings &GetInstance();

protected:

	void			SaveExtraRegistrySettings(HKEY hKey);
	void			LoadExtraRegistrySettings(HKEY hKey);

	void			SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void			DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);
	void			LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode);

private:

	friend			CWildcardSelectDialog;

	static const	TCHAR SETTINGS_KEY[];

	CWildcardSelectDialogPersistentSettings();

	CWildcardSelectDialogPersistentSettings(const CWildcardSelectDialogPersistentSettings &);
	CWildcardSelectDialogPersistentSettings & operator=(const CWildcardSelectDialogPersistentSettings &);

	std::list<std::wstring>	m_PatternList;
};

class CWildcardSelectDialog : public CBaseDialog
{
public:

	CWildcardSelectDialog(HINSTANCE hInstance,int iResource,HWND hParent,BOOL bSelect,Explorerplusplus *pexpp);
	~CWildcardSelectDialog();

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnClose();
	BOOL	OnDestroy();

	void	SaveState();

	void	GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);

private:

	void				OnOk();
	void				OnCancel();

	Explorerplusplus	*m_pexpp;
	BOOL				m_bSelect;
	HICON				m_hDialogIcon;
	HICON				m_hDelHistoryIcon;

	CWildcardSelectDialogPersistentSettings	*m_pwsdps;
};

#endif