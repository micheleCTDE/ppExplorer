#ifndef SETFILEATTRIBUTES_INCLUDED
#define SETFILEATTRIBUTES_INCLUDED

#include <list>
#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"

struct SetFileAttributesInfo_t
{
	TCHAR szFullFileName[MAX_PATH];
	WIN32_FIND_DATA	wfd;
};

typedef struct
{
	DWORD Attribute;
	UINT uControlId;
	UINT uChecked;
} Attribute_t;

class CSetFileAttributesDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CSetFileAttributesDialog& GetClassInstance();
	static CSetFileAttributesDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::list<SetFileAttributesInfo_t> sfaiList);
	~CSetFileAttributesDialog();

protected:

	void	OnDateReset(int iType);
	BOOL	OnInitDialog();
	void	InitializeDateFields();
	void	InitializeAttributesStructure(void);
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnNotify(NMHDR *pnmhdr);
	void	OnOk();
	void	ResetButtonState(HWND hwnd,BOOL bReset);
	void	SaveState();
	void	SetAttributeCheckState(HWND hwnd,int nAttributes,int nSelected);

private:

	CSetFileAttributesDialog();
	CSetFileAttributesDialog(const CSetFileAttributesDialog&);							// not defined
	CSetFileAttributesDialog& operator=(const CSetFileAttributesDialog&);		// not defined

	std::list<SetFileAttributesInfo_t> m_FileList;
	std::list<Attribute_t> m_AttributeList;
	SYSTEMTIME m_LocalWrite;
	SYSTEMTIME m_LocalCreation;
	SYSTEMTIME m_LocalAccess;
	BOOL m_bModificationDateEnabled;
	BOOL m_bCreationDateEnabled;
	BOOL m_bAccessDateEnabled;
};

#endif