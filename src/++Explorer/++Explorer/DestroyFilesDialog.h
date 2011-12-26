#ifndef DESTROYFILESDIALOG_INCLUDED
#define DESTROYFILESDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/FileOperations.h"

class CDestroyFilesDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CDestroyFilesDialog& GetClassInstance();
	static CDestroyFilesDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::list<std::wstring> FullFilenameList);
	~CDestroyFilesDialog();

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnDestroy();
	void	OnOk();
	void	SaveState();
	void	GetResizeInformation(CBaseDialog::SizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);

	// CDialogSettings members
	void SaveExtraRegistrySettings(HKEY hKey);
	void LoadExtraRegistrySettings(HKEY hKey);
	void SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);

private:

	CDestroyFilesDialog();
	CDestroyFilesDialog(const CDestroyFilesDialog&);							// not defined
	CDestroyFilesDialog& operator=(const CDestroyFilesDialog&);		// not defined

	std::list<std::wstring>	m_FullFilenameList;
	HICON	m_hDialogIcon;

	// Persistent members
	int m_uOverwriteMethod;
};

#endif