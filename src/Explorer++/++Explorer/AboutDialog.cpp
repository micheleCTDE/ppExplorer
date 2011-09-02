/******************************************************************
 *
 * Project: ++Explorer
 * File: AboutDialog.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Manages the 'About' dialog box.
 *
 * Notes:
 *  - Always center dialog. Position is not saved/loaded.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "AboutDialog.h"
#include "Version.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "MainResource.h"


CAboutDialog::CAboutDialog(HINSTANCE hInstance,int iResource,HWND hParent) :
								CBaseDialog(hInstance,iResource,hParent,false)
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
	StringCchCopy(szBuild,SIZEOF_ARRAY(szBuild),_T(" 64-bit Unicode build"));
#else
	StringCchCopy(szBuild,SIZEOF_ARRAY(szBuild),_T(" 32-bit Unicode build"));
#endif

	TCHAR szVersion[64], szBuildTime[64];
	StringCchPrintf(szVersion,SIZEOF_ARRAY(szVersion),_T("++Explorer Version %s - %s"),VERSION_STRING_W,szBuild);
	SetDlgItemText(m_hDlg,IDC_STATIC_VERSIONNUMBER,szVersion);
	StringCchPrintf(szBuildTime,SIZEOF_ARRAY(szBuildTime),_T("Build Time: %s"),BUILD_TIME_STRING);
	SetDlgItemText(m_hDlg,IDC_STATIC_BUILDTIME,szBuildTime);

	CenterWindow(GetParent(m_hDlg),m_hDlg);
	return TRUE;
}

BOOL CAboutDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch(LOWORD(wParam))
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