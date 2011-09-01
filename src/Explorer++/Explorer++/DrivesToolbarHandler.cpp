/******************************************************************
 *
 * Project: Explorer++
 * File: DrivesToolbarHandler.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles all messages associated with the drives toolbar.
 *****************************************************************/

#include "stdafx.h"
#include "Explorer++.h"
#include "../Helper/Macros.h"

LRESULT CALLBACK DrivesToolbarSubclassStub(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer = (Explorerplusplus *)dwRefData;

	return pContainer->DrivesToolbarSubclass(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::DrivesToolbarSubclass(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch(uMsg)
	{
	case WM_MBUTTONUP:
		{
			POINT ptCursor;
			DWORD dwPos = GetMessagePos();
			ptCursor.x = GET_X_LPARAM(dwPos);
			ptCursor.y = GET_Y_LPARAM(dwPos);
			MapWindowPoints(HWND_DESKTOP,m_hDrivesToolbar,&ptCursor,1);

			int iIndex=(int)SendMessage(m_hDrivesToolbar,TB_HITTEST,0,(LPARAM)&ptCursor);
			if (iIndex>=0)
			{
				TBBUTTON tbButton;
				if (SendMessage(m_hDrivesToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton))
				{
					TCHAR *pszDrivePath=(TCHAR*)tbButton.dwData;
					BrowseFolder(pszDrivePath,SBSP_ABSOLUTE,TRUE,TRUE,FALSE);
				}
			}
		}
		break;
	}

	return DefSubclassProc(hwnd,uMsg,wParam,lParam);
}

void Explorerplusplus::InsertDrivesIntoDrivesToolbar(void)
{
	HIMAGELIST	SmallIcons;
	Shell_GetImageLists(NULL,&SmallIcons);
	SendMessage(m_hDrivesToolbar,TB_SETIMAGELIST,0,(LPARAM)SmallIcons);

	DWORD dwDrives=GetLogicalDrives();
	int iBitIndex=-1;
	TCHAR chDrive=GetFirstDriveNameFromMask(dwDrives,iBitIndex);
	while (iBitIndex!=-1)
	{
		TCHAR szDrive[4];
		StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:"),chDrive);
		InsertDriveIntoDrivesToolbar(szDrive);

		chDrive=GetNextDriveNameFromMask(dwDrives,iBitIndex);
	}

}

void Explorerplusplus::InsertDriveIntoDrivesToolbar(TCHAR *szDrive)
{
	// The drives path will be stored with the inserted item as item data
	TCHAR	*szItemData=(TCHAR *)malloc((lstrlen(szDrive)+1)*sizeof(TCHAR));
	StringCchCopy(szItemData,lstrlen(szDrive)+1,szDrive);

	TBBUTTON tbButton;
	int	iPos=0;
	int nButtons=(int)SendMessage(m_hDrivesToolbar,TB_BUTTONCOUNT,0,0);
	for (int i=0; i<nButtons; i++)
	{
		if (SendMessage(m_hDrivesToolbar,TB_GETBUTTON,i,(LPARAM)&tbButton))
		{
			TCHAR	*pszDrivePath=(TCHAR *)tbButton.dwData;
			if (lstrcmp(szDrive,pszDrivePath)<0)
				break;
			iPos++;
		}
	}

	tbButton.idCommand=TOOLBAR_DRIVES_ID_START + m_nDrivesInToolbar;
	tbButton.fsState=TBSTATE_ENABLED;
	tbButton.fsStyle=BTNS_AUTOSIZE|BTNS_SHOWTEXT;
	tbButton.dwData=(DWORD_PTR)szItemData;
	tbButton.iString=(INT_PTR)szDrive;
	tbButton.iBitmap=I_IMAGENONE;
	
	if (SendMessage(m_hDrivesToolbar,TB_INSERTBUTTON,(WPARAM)iPos,(LPARAM)&tbButton))
		m_nDrivesInToolbar++;
}

void Explorerplusplus::RemoveDriveFromDrivesToolbar(TCHAR *szDrive)
{
	int nButtons=(int)SendMessage(m_hDrivesToolbar,TB_BUTTONCOUNT,0,0);
	for (int i=0; i<nButtons; i++)
	{
		TBBUTTON tbButton;
		if (SendMessage(m_hDrivesToolbar,TB_GETBUTTON,i,(LPARAM)&tbButton))
		{
			TCHAR *pszDrivePath=(TCHAR *)tbButton.dwData;
			if(lstrcmp(szDrive,pszDrivePath)==0)
			{
				SendMessage(m_hDrivesToolbar,TB_DELETEBUTTON,i,0);
				break;
			}
		}
	}

	UpdateToolbarBandSizing(m_hMainRebar,m_hDrivesToolbar);
}

void Explorerplusplus::OnDrivesToolbarCommand(WPARAM wParam,LPARAM lParam)
{
	int iIndex=(int)SendMessage(m_hDrivesToolbar,TB_COMMANDTOINDEX,LOWORD(wParam),0);
	if (iIndex!=-1)
	{
		TBBUTTON tbButton;
		if (SendMessage(m_hDrivesToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton))
		{
			TCHAR *pszDrivePath=(TCHAR *)tbButton.dwData;
			if (GetKeyState(VK_CONTROL) & 0x80)
			{
				m_pMyTreeView->ToggleNode(pszDrivePath);
			}
			else
			{
				BrowseFolder(pszDrivePath,SBSP_ABSOLUTE);
			}
		}
	}
}


