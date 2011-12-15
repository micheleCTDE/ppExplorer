#ifndef FILTERDIALOG_INCLUDED
#define FILTERDIALOG_INCLUDED

#include "../Helper/AdvComboBox.h"
#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"

class Explorerplusplus;  // To access the main application class 

class CFilterDialog : public CBaseDialog, public CDialogSettings
{
public:

	enum ESelectMode
	{
		SM_FILTER=0,
		SM_SELECT,
		SM_DESELECT
	};

	static CFilterDialog& GetClassInstance();
	static CFilterDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,ESelectMode mode);
	void InitDialogParameters(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp);
	~CFilterDialog();

protected:

	BOOL OnInitDialog();
	BOOL OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL OnDestroy();
	void OnOk();
	void SaveState();
	void GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);

	// CDialogSettings members
	void SaveExtraRegistrySettings(HKEY hKey);
	void LoadExtraRegistrySettings(HKEY hKey);
	void SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);
	void LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode);

private:

	CFilterDialog();
	CFilterDialog(const CFilterDialog&);							// not defined
	CFilterDialog& operator=(const CFilterDialog&);		// not defined

	Explorerplusplus *m_pexpp;
	ESelectMode m_SelectMode;
	HICON	m_hDialogIcon;
	HICON	m_hDelHistoryIcon;

	// Persistent members
	static const TCHAR SETTINGS_KEY[];
	AdvComboBox	m_ACBPattern;
};

#endif