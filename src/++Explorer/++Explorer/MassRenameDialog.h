#ifndef MASSRENAMEDIALOG_INCLUDED
#define MASSRENAMEDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/ResizableDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/FileActionHandler.h"

class CMassRenameDialog;

class CMassRenameDialogPersistentSettings : public CDialogSettings
{
public:

	~CMassRenameDialogPersistentSettings();

	static CMassRenameDialogPersistentSettings &GetInstance();

protected:

	void			SaveExtraRegistrySettings(HKEY hKey);
	void			LoadExtraRegistrySettings(HKEY hKey);

	void			SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void			DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);

private:

	friend CMassRenameDialog;

	static const TCHAR SETTINGS_KEY[];
	static const int DEFAULT_MASS_RENAME_COLUMN_WIDTH = 250;

	CMassRenameDialogPersistentSettings();

	CMassRenameDialogPersistentSettings(const CMassRenameDialogPersistentSettings &);
	CMassRenameDialogPersistentSettings & operator=(const CMassRenameDialogPersistentSettings &);

	int m_iPatternType;
	int	m_iColumnWidth0;
	int	m_iColumnWidth1;
};

class CMassRenameDialog : public CBaseDialog
{
public:

	enum E_MRDPatternType
	{
		MRD_STANDARD,
		MRD_REGEX
	};

	CMassRenameDialog(HINSTANCE hInstance,int iResource,HWND hParent,std::list<std::wstring> FullFilenameList,CFileActionHandler *pFileActionHandler);
	~CMassRenameDialog();

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnClose();
	BOOL	OnDestroy();

	void	SaveState();

	void	GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);

private:

	void	OnApply();
	void	OnOk();
	void	OnCancel();

	void  OnPatternChange();
	void  OnMoreButton();
	void	ApplyStandardTarget(const std::wstring &strTarget,const std::wstring &strFilename,int iFileIndex,std::wstring &strOutput);
	void  SetPatternTypeControls() const;

	std::list<std::wstring>	m_FullFilenameList;
	HICON	m_hDialogIcon;
	HICON	m_hMoreIcon;
	CFileActionHandler *m_pFileActionHandler;
	HWND m_hListView;

	CMassRenameDialogPersistentSettings	*m_pmrdps;
};

#endif