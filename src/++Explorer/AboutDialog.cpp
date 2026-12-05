#include "stdafx.h"
#include "Version.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "AboutDialog.h"
#include "MainResource.h"


CAboutDialog& CAboutDialog::GetClassInstance()
{
	static CAboutDialog theInstance;
	return theInstance;
}

CAboutDialog& CAboutDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent)
{
	CAboutDialog& ad=CAboutDialog::GetClassInstance();
	ad.InitDialogParameters(hInstance,iResource,hParent,false);
	return ad;
}

CAboutDialog::CAboutDialog()
{
}

CAboutDialog::~CAboutDialog()
{
}

BOOL CAboutDialog::OnInitDialog()
{
	m_hIcon=(HICON)(LoadImage(GetModuleHandle(0),MAKEINTRESOURCE(IDI_MAIN),IMAGE_ICON,32,32,LR_VGACOLOR));
	SendMessage(m_hDlg,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(m_hIcon));

	TCHAR szBuild[64];
#ifdef WIN64
	StringCchCopy(szBuild,SIZEOF_ARRAY(szBuild),_T("64-bit Unicode build"));
#else
	StringCchCopy(szBuild,SIZEOF_ARRAY(szBuild),_T("32-bit Unicode build"));
#endif

	TCHAR szVersion[64], szBuildTime[64];
	StringCchPrintf(szVersion,SIZEOF_ARRAY(szVersion),_T("++Explorer Version %s - %s"),VERSION_STRING_W,szBuild);
	SetDlgItemText(m_hDlg,IDC_STATIC_VERSIONNUMBER,szVersion);
	StringCchPrintf(szBuildTime,SIZEOF_ARRAY(szBuildTime),_T("Build Time: %s"),BUILD_TIME_STRING);
	SetDlgItemText(m_hDlg,IDC_STATIC_BUILDTIME,szBuildTime);

	TCHAR szCopyright[64];
	StringCchPrintf(szCopyright,SIZEOF_ARRAY(szCopyright),_T("Copyright 2010-%d Michele Calgaro"),COPYRIGHT_YEAR);
	SetDlgItemText(m_hDlg,IDC_STATIC_COPYRIGHT,szCopyright);

	CenterWindow(GetParent(m_hDlg),m_hDlg);
	return TRUE;
}

BOOL CAboutDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch (LOWORD(wParam))
	{
		case IDOK:
		case IDCANCEL:
			EndDialog(m_hDlg,1);
		break;
	}
	return FALSE;
}

BOOL CAboutDialog::OnClose()
{
	DestroyIcon(m_hIcon);
	EndDialog(m_hDlg,0);
	return FALSE;
}