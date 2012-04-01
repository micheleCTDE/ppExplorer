#include "stdafx.h"
#include "DialogSettings.h"
#include "RegistrySettings.h"
#include "XMLSettings.h"
#include "Helper.h"
#include "Macros.h"


CDialogSettings::CDialogSettings(const TCHAR *szSettingsKey)
{
	StringCchCopy(m_szSettingsKey,SIZEOF_ARRAY(m_szSettingsKey),szSettingsKey);
	m_bStateSaved=FALSE;
}

CDialogSettings::~CDialogSettings()
{
}

void CDialogSettings::SaveRegistrySettings(HKEY hParentKey)
{
	if (!m_bStateSaved)
		return;

	HKEY hKey;
	DWORD dwDisposition;
	if (RegCreateKeyEx(hParentKey,m_szSettingsKey,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&dwDisposition)==ERROR_SUCCESS)
	{
		RegSetValueEx(hKey,_T("Position"),0,REG_BINARY,(LPBYTE)(&m_ptDialog),sizeof(m_ptDialog));
		NRegistrySettings::SaveDword(hKey,_T("Width"),m_iWidth);
		NRegistrySettings::SaveDword(hKey,_T("Height"),m_iHeight);
		SaveExtraRegistrySettings(hKey);
		RegCloseKey(hKey);
	}
}

void CDialogSettings::LoadRegistrySettings(HKEY hParentKey)
{
	HKEY hKey;
	if (RegOpenKeyEx(hParentKey,m_szSettingsKey,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		DWORD dwSize=sizeof(POINT);
		RegQueryValueEx(hKey,_T("Position"),NULL,NULL,(LPBYTE)&m_ptDialog,&dwSize);
		NRegistrySettings::ReadDword(hKey,_T("Width"),(DWORD*)(&m_iWidth));
		NRegistrySettings::ReadDword(hKey,_T("Height"),(DWORD*)(&m_iHeight));
		LoadExtraRegistrySettings(hKey);
		m_bStateSaved=TRUE;
		RegCloseKey(hKey);
	}
}

void CDialogSettings::SaveExtraRegistrySettings(HKEY hKey)
{
}

void CDialogSettings::LoadExtraRegistrySettings(HKEY hKey)
{
}

void CDialogSettings::SaveDialogPosition(HWND hDlg)
{
	RECT rc;
	GetWindowRect(hDlg,&rc);
	m_ptDialog.x=rc.left;
	m_ptDialog.y=rc.top;
	m_iWidth=GetRectWidth(&rc);
	m_iHeight=GetRectHeight(&rc);
}

void CDialogSettings::RestoreDialogPosition(HWND hDlg,bool bRestoreSize)
{
	if (m_bStateSaved)
	{
		if (bRestoreSize)
			SetWindowPos(hDlg,NULL,m_ptDialog.x,m_ptDialog.y,m_iWidth,m_iHeight,SWP_NOZORDER);
		else
			SetWindowPos(hDlg,NULL,m_ptDialog.x,m_ptDialog.y,0,0,SWP_NOSIZE|SWP_NOZORDER);
	}
	else
		CenterWindow(GetParent(hDlg),hDlg);
}