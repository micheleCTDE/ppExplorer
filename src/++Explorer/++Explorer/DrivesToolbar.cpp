#include "stdafx.h"
//#include "++Explorer_internal.h"
#include "DrivesToolbar.h"
#include "../Helper/FileContextMenuManager.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"


CDrivesToolbar::CDrivesToolbar(HWND hParent,DWORD dwStyle,DWORD dwExStyle,int iIDStart,int iIDEnd,Explorerplusplus *pexpp) :
															m_hParent(hParent), m_iIDStart(iIDStart), m_iIDEnd(iIDEnd), m_nDrivesInToolbar(0), m_pexpp(pexpp)
{
	m_hToolbar=CreateWindow(TOOLBARCLASSNAME,EMPTY_STRING,dwStyle,0,0,0,0,hParent,NULL,GetModuleHandle(NULL),NULL);

	SendMessage(m_hToolbar,TB_SETEXTENDEDSTYLE,0,dwExStyle);
	SendMessage(m_hToolbar,TB_SETBITMAPSIZE,0,MAKELONG(16,16));
	SendMessage(m_hToolbar,TB_BUTTONSTRUCTSIZE,sizeof(TBBUTTON),0);

	HIMAGELIST himlSmall;
	Shell_GetImageLists(NULL,&himlSmall);
	SendMessage(m_hToolbar,TB_SETIMAGELIST,0,(LPARAM)(himlSmall));

	SetWindowSubclass(m_hToolbar,DrivesToolbarProcStub,0,(DWORD_PTR)(this));

	InsertDrives();
}

CDrivesToolbar::~CDrivesToolbar()
{ 
	RemoveWindowSubclass(m_hToolbar,DrivesToolbarProcStub,0);
}

LRESULT CALLBACK DrivesToolbarProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	CDrivesToolbar *pdt=(CDrivesToolbar*)(dwRefData);
	return pdt->DrivesToolbarProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK CDrivesToolbar::DrivesToolbarProc(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch (uMsg)
	{
		case WM_MBUTTONUP:
		{
			POINT ptCursor;
			DWORD dwPos=GetMessagePos();
			ptCursor.x=GET_X_LPARAM(dwPos);
			ptCursor.y=GET_Y_LPARAM(dwPos);
			MapWindowPoints(HWND_DESKTOP,m_hToolbar,&ptCursor,1);
			int iIndex=(int)SendMessage(m_hToolbar,TB_HITTEST,0,(LPARAM)&ptCursor);
			if (iIndex>=0)
			{
				TBBUTTON tbButton;
				if (SendMessage(m_hToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton))
				{
					TCHAR *pszDrivePath=(TCHAR*)tbButton.dwData;
					m_pexpp->BrowseFolder(pszDrivePath,SBSP_ABSOLUTE,true,true);
				}
			}
		}
		break;
	}

	return DefSubclassProc(hwnd,uMsg,wParam,lParam);
}

void CDrivesToolbar::InsertDrives()
{
	DWORD dwDrives=GetLogicalDrives();
	int iBitIndex=-1;
	TCHAR chDrive=GetFirstDriveNameFromMask(dwDrives,iBitIndex);
	while (iBitIndex!=-1)
	{
		TCHAR szDrive[4];
		StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:"),chDrive);
		InsertDrive(szDrive);

		chDrive=GetNextDriveNameFromMask(dwDrives,iBitIndex);
	}
}

void CDrivesToolbar::InsertDrive(const TCHAR *szDrive)
{
	// The drives path will be stored with the inserted item as item data
	TCHAR	*szItemData=(TCHAR *)malloc((lstrlen(szDrive)+1)*sizeof(TCHAR));
	StringCchCopy(szItemData,lstrlen(szDrive)+1,szDrive);

	TBBUTTON tbButton;
	int	iPos=0;
	int nButtons=(int)SendMessage(m_hToolbar,TB_BUTTONCOUNT,0,0);
	for (int i=0; i<nButtons; i++)
	{
		if (SendMessage(m_hToolbar,TB_GETBUTTON,i,(LPARAM)&tbButton))
		{
			TCHAR	*pszDrivePath=(TCHAR *)tbButton.dwData;
			if (lstrcmp(szDrive,pszDrivePath)<0)
				break;
			iPos++;
		}
	}

	tbButton.idCommand=m_iIDStart+m_nDrivesInToolbar;
	tbButton.fsState=TBSTATE_ENABLED;
	tbButton.fsStyle=BTNS_AUTOSIZE|BTNS_SHOWTEXT;
	tbButton.dwData=(DWORD_PTR)szItemData;
	tbButton.iString=(INT_PTR)szDrive;
	tbButton.iBitmap=I_IMAGENONE;
	
	if (SendMessage(m_hToolbar,TB_INSERTBUTTON,(WPARAM)iPos,(LPARAM)&tbButton))
		m_nDrivesInToolbar++;
}

void CDrivesToolbar::RemoveDrive(const TCHAR *szDrive)
{
	int nButtons=(int)SendMessage(m_hToolbar,TB_BUTTONCOUNT,0,0);
	for (int i=0; i<nButtons; i++)
	{
		TBBUTTON tbButton;
		if (SendMessage(m_hToolbar,TB_GETBUTTON,i,(LPARAM)&tbButton))
		{
			TCHAR *pszDrivePath=(TCHAR *)tbButton.dwData;
			if (lstrcmp(szDrive,pszDrivePath)==0)
			{
				SendMessage(m_hToolbar,TB_DELETEBUTTON,i,0);
				break;
			}
		}
	}

	UpdateToolbarBandSizing(m_hParent,m_hToolbar);
}

LRESULT CDrivesToolbar::OnCommand(WPARAM wParam,LPARAM lParam)
{
	if (LOWORD(wParam)>=m_iIDStart && LOWORD(wParam)<m_iIDEnd)
	{
		int iIndex=(int)SendMessage(m_hToolbar,TB_COMMANDTOINDEX,LOWORD(wParam),0);
		if (iIndex!=-1)
		{
			TBBUTTON tbButton;
			if (SendMessage(m_hToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton))
			{
				TCHAR *pszDrivePath=(TCHAR *)tbButton.dwData;
				if (GetKeyState(VK_CONTROL) & 0x80)
					m_pexpp->m_pMyTreeView->ToggleNode(m_pexpp->m_pMyTreeView->LocateItem(pszDrivePath));
				else
					m_pexpp->BrowseFolder(pszDrivePath,SBSP_ABSOLUTE);
				return TRUE;
			}
		}
	}
	return FALSE;
}

bool CDrivesToolbar::HandleRClick(LPNMHDR pnmh,LPNMMOUSE pnmm)
{
	if (pnmh->hwndFrom==m_hToolbar && pnmm->dwItemSpec!=-1)
	{
		int iIndex=(int)SendMessage(m_hToolbar,TB_COMMANDTOINDEX,pnmm->dwItemSpec,0);
		if (iIndex!=-1)
		{
			TBBUTTON tbButton;
			LONG lResult=(int)SendMessage(m_hToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton);
			if (lResult)
			{
				TCHAR	*pszDrivePath=(TCHAR *)tbButton.dwData;
				LPITEMIDLIST pidlItem;
				HRESULT hr=GetIdlFromParsingName(pszDrivePath,&pidlItem);
				if (SUCCEEDED(hr))
				{
					ClientToScreen(m_hToolbar,&pnmm->pt);
					CFCMIdlList idlList;
					idlList.idlParent=pidlItem;
					std::list<CFCMIdlList> idlLists;
					idlLists.push_back(idlList);
					CFileContextMenuManager fcmm(m_hToolbar,idlLists);
					DWORD dwFrom=FROM_DRIVEBAR;
					fcmm.ShowMenu(m_pexpp,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,&pnmm->pt,(DWORD_PTR)(&dwFrom),FALSE,GetKeyState(VK_SHIFT) & 0x80);
					CoTaskMemFree(pidlItem);
					return true;
				}
			}
		}
	}
	return false;
}

void CDrivesToolbar::OnGetInfoTip(NMTBGETINFOTIP *pnmtbgit)
{
	if (pnmtbgit->iItem>=m_iIDStart && pnmtbgit->iItem<m_iIDEnd)
	{
		int iIndex=(int)SendMessage(m_hToolbar,TB_COMMANDTOINDEX,pnmtbgit->iItem,0);
		if (iIndex!=-1)
		{
			TBBUTTON tbButton;
			if (SendMessage(m_hToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton))
			{
				TCHAR *pszDrivePath=(TCHAR*)tbButton.dwData;
				GetItemInfoTip(pszDrivePath,pnmtbgit->pszText,pnmtbgit->cchTextMax);
			}
		}
	}
}
