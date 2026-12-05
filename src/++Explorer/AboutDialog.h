#ifndef ABOUTDIALOG_INCLUDED
#define ABOUTDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"

class CAboutDialog : public CBaseDialog
{
public:

	static CAboutDialog& GetClassInstance();
	static CAboutDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent);
	~CAboutDialog();

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnClose();

private:

	CAboutDialog();
	CAboutDialog(const CAboutDialog&);							// not defined
	CAboutDialog& operator=(const CAboutDialog&);		// not defined

	HICON	m_hIcon;
};

#endif