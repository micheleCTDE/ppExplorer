#ifndef FILTERDIALOG_INCLUDED
#define FILTERDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"

class Explorerplusplus;  // To access the main application class 


class CFilterDialog;		 // da eliminare dopo l'eliminazione di CFilterDialogPersistentSettings

class CFilterDialogPersistentSettings : public CDialogSettings
{
public:

	~CFilterDialogPersistentSettings();

	static CFilterDialogPersistentSettings &GetInstance();

protected:

	void			SaveExtraRegistrySettings(HKEY hKey);
	void			LoadExtraRegistrySettings(HKEY hKey);

	void			SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void			DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);
	void			LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode);

private:

	friend CFilterDialog;

	static const TCHAR SETTINGS_KEY[];

	CFilterDialogPersistentSettings();

	CFilterDialogPersistentSettings(const CFilterDialogPersistentSettings &);
	CFilterDialogPersistentSettings & operator=(const CFilterDialogPersistentSettings &);

	std::list<std::wstring>	m_FilterList;
};

class CFilterDialog : public CBaseDialog
{
public:

	enum ESelectMode
	{
		SM_FILTER=0,
		SM_SELECT,
		SM_DESELECT
	};

	CFilterDialog(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,ESelectMode mode);
	~CFilterDialog();

protected:

	BOOL				OnInitDialog();
	BOOL				OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL				OnDestroy();
	void				SaveState();

	void				GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);

private:

	void				OnOk();

	Explorerplusplus	*m_pexpp;
	ESelectMode m_SelectMode;
	HICON				m_hDialogIcon;
	HICON				m_hDelHistoryIcon;

	CFilterDialogPersistentSettings	*m_pfdps;
};

#endif