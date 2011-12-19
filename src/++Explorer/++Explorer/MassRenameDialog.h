#ifndef MASSRENAMEDIALOG_INCLUDED
#define MASSRENAMEDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/FileActionHandler.h"

class CMassRenameDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CMassRenameDialog& GetClassInstance();
	static CMassRenameDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::list<std::wstring> FullFilenameList,
																						 CFileActionHandler *pFileActionHandler);
	~CMassRenameDialog();  

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnDestroy();
	void	ApplyStandardTarget(const std::wstring &strTarget,const std::wstring &strFilename,int iFileIndex,std::wstring &strOutput);
	void	GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);
	void	OnApply();
	void  OnMoreButton();
	void  OnPatternChange();
	void	SaveState();
	void  SetPatternTypeControls();

	// CDialogSettings members
	void SaveExtraRegistrySettings(HKEY hKey);
	void LoadExtraRegistrySettings(HKEY hKey);
	void SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);

private:

	CMassRenameDialog();
	CMassRenameDialog(const CMassRenameDialog&);							// not defined
	CMassRenameDialog& operator=(const CMassRenameDialog&);		// not defined

	std::list<std::wstring>	m_FullFilenameList;
	CFileActionHandler *m_pFileActionHandler;
	HICON	m_hDialogIcon;
	HICON	m_hMoreIcon;
	HWND m_hListView;

	// Persistent members
	int m_iPatternType;
	int	m_iColumnWidth0;
	int	m_iColumnWidth1;
};

#endif