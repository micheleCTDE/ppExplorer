#include "stdafx.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "++Explorer.h"


void Explorerplusplus::UpdateWindowStates(void)
{
	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(m_CurrentDirectory),m_CurrentDirectory);

	HandleMainWindowText();
	HandleAddressBarTitle();
	HandleToolbarItemStates();
	HandleTabCtrlRange();
	HandleTabText();
	HandleTreeViewSelection();
	HandleStatusText();
}

// Set the state of the items in the main program menu.
void Explorerplusplus::SetProgramMenuItemStates(HMENU hProgramMenu)
{
	LONG WindowStyle;
	UINT ItemToCheck;
	UINT ListViewStyle;
	UINT uViewMode=m_pShellBrowser[m_iCurrTabId]->m_ViewMode;

	SetMenuItem_Enable(hProgramMenu,IDM_FILE_COPYITEMPATH,CheckItemSelection());
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_COPYUNIVERSALFILEPATHS,CheckItemSelection());
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_SETFILEATTRIBUTES,CheckItemSelection());
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_SHOWCOMMANDPROMPT,!m_pActiveShellBrowser->m_bVirtualFolder);
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_SAVEDIRECTORYLISTING,!m_pActiveShellBrowser->m_bVirtualFolder);

	SetMenuItem_Enable(hProgramMenu,IDM_FILE_RENAME,IsRenamePossible());
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_DELETE,IsDeletionPossible());
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_PROPERTIES,CanShowFileProperties());

	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_UNDO,m_FileActionHandler.CanUndo());
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_PASTESHORTCUT,CanPaste());
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_PASTEHARDLINK,CanPaste());

	/* The following menu items are only enabled when one
	or more files are selected (they represent file actions, cut/copy, etc). */
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_WILDCARDDESELECT,m_nSelected!=0);
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_SELECTNONE,m_nSelected!=0);
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_SHOWFILESLACK,m_nSelected!=0);

	SetMenuItem_Check(hProgramMenu,IDM_VIEW_FOLDERS,m_bShowFolders);

	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_LOCKTOOLBARS,m_bLockToolbars);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_ADDRESSBAR,m_bShowAddressBar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_APPLICATIONTOOLBAR,m_bShowApplicationToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_BOOKMARKSTOOLBAR,m_bShowBookmarksToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_DRIVES,m_bShowDrivesToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_MAINTOOLBAR,m_bShowMainToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_FILTER_APPLYFILTER,m_pActiveShellBrowser->GetFilterStatus());

	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_NEWFOLDER,!m_pActiveShellBrowser->m_bVirtualFolder);
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_SPLITFILE,(m_pActiveShellBrowser->m_NumFilesSelected==1) && !m_pActiveShellBrowser->m_bVirtualFolder);
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_MERGEFILES,m_nSelected>1);
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_DESTROYFILES,m_nSelected!=0);

	WindowStyle = GetWindowLong(m_hActiveListView,GWL_STYLE);
	ListViewStyle = (WindowStyle & LVS_TYPEMASK);

	ItemToCheck = GetViewModeMenuId(uViewMode);
	CheckMenuRadioItem(hProgramMenu,IDM_VIEW_THUMBNAILS,IDM_VIEW_EXTRALARGEICONS,ItemToCheck,MF_BYCOMMAND);

	SetMenuItem_Enable(hProgramMenu,IDM_FILE_CLOSETAB,TabCtrl_GetItemCount(m_hTabCtrl)!=0);
	SetMenuItem_Enable(hProgramMenu,IDM_VIEW_AUTOSIZECOLUMNS,uViewMode==VM_DETAILS);

	if (uViewMode==VM_DETAILS || uViewMode==VM_LIST)
	{
		/* Disable auto arrange menu item. */
		SetMenuItem_Enable(hProgramMenu,IDM_ARRANGEICONSBY_AUTOARRANGE,FALSE);
		SetMenuItem_Check(hProgramMenu,IDM_ARRANGEICONSBY_AUTOARRANGE,FALSE);
	}
	else
	{
		SetMenuItem_Enable(hProgramMenu,IDM_ARRANGEICONSBY_AUTOARRANGE,TRUE);
		SetMenuItem_Check(hProgramMenu,IDM_ARRANGEICONSBY_AUTOARRANGE,m_pActiveShellBrowser->m_bAutoArrange);
	}

	SetArrangeMenuItemStates(hProgramMenu);
}

void Explorerplusplus::SetArrangeMenuItemStates(HMENU hProgramMenu)
{
	UINT ItemToCheck;
	UINT uFirst;
	UINT uLast;
	HMENU hMenu;
	HMENU hMenuRClick;

	int SortMode=m_pShellBrowser[m_iCurrTabId]->m_SortMode;

	// Go through the sort by menu and remove all the checkmarks
	int nItems=GetMenuItemCount(m_hSortBySubMenu);
	for (int i=0; i<nItems; i++)
	{
		CheckMenuItem(m_hSortBySubMenu,i,MF_BYPOSITION|MF_UNCHECKED);
		CheckMenuItem(m_hRClickSortBySubMenu,i,MF_BYPOSITION|MF_UNCHECKED);
	}

	hMenu = m_hSortBySubMenu;
	hMenuRClick = m_hRClickSortBySubMenu;

	ItemToCheck=DetermineSortModeMenuId(SortMode);
	if(ItemToCheck==-1)
		ItemToCheck=IDM_SORTBY_NAME;

	uFirst = SORTBY_BASE;
	uLast = SORTBY_END;

	SetMenuItem_Enable(m_hSortBySubMenu,IDM_ARRANGEICONSBY_ASCENDING,TRUE);
	SetMenuItem_Enable(m_hSortBySubMenu,IDM_ARRANGEICONSBY_DESCENDING,TRUE);
	SetMenuItem_Enable(m_hRClickSortBySubMenu,IDM_ARRANGEICONSBY_ASCENDING,TRUE);
	SetMenuItem_Enable(m_hRClickSortBySubMenu,IDM_ARRANGEICONSBY_DESCENDING,TRUE);

	CheckMenuRadioItem(hMenu,uFirst,uLast,ItemToCheck,MF_BYCOMMAND);
	CheckMenuRadioItem(hMenuRClick,uFirst,uLast,ItemToCheck,MF_BYCOMMAND);

	if(m_pShellBrowser[m_iCurrTabId]->m_bSortAscending)
		ItemToCheck=IDM_ARRANGEICONSBY_ASCENDING;
	else
		ItemToCheck=IDM_ARRANGEICONSBY_DESCENDING;

	CheckMenuRadioItem(hMenu,IDM_ARRANGEICONSBY_ASCENDING,IDM_ARRANGEICONSBY_DESCENDING,
					   ItemToCheck,MF_BYCOMMAND);
	CheckMenuRadioItem(hMenuRClick,IDM_ARRANGEICONSBY_ASCENDING,IDM_ARRANGEICONSBY_DESCENDING,
					   ItemToCheck,MF_BYCOMMAND);
}

// Sets the title text for the main window.
void Explorerplusplus::HandleMainWindowText(void)
{
	TCHAR	szFolderDisplayName[MAX_PATH];
	if (!m_pActiveShellBrowser->m_bVirtualFolder)
	{
		GetDisplayName(m_CurrentDirectory,szFolderDisplayName,SHGDN_FORPARSING);
	}
	else
	{
		// Don't show full paths for virtual folders (as only the foldersGUID will be shown)
		GetDisplayName(m_CurrentDirectory,szFolderDisplayName,SHGDN_NORMAL);
	}

	SetWindowText(m_hContainer,szFolderDisplayName);
}

void Explorerplusplus::HandleAddressBarTitle(void)
{
	LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	TCHAR szParsingPath[MAX_PATH];
	GetDisplayName(pidl,szParsingPath,SHGDN_FORPARSING);

	/* If the path is a GUID (i.e. of the form ::{20D04FE0-3AEA-1069-A2D8-08002B30309D}), we'll
	switch to showing the folder name. Otherwise, we'll show the full path */
	TCHAR szAddressBarTitle[MAX_PATH];
	if(IsPathGUID(szParsingPath))
		GetDisplayName(pidl,szAddressBarTitle,SHGDN_INFOLDER);
	else
		StringCchCopy(szAddressBarTitle,SIZEOF_ARRAY(szAddressBarTitle),szParsingPath);

	SetAddressBarTitle(m_hAddressBar,pidl,szAddressBarTitle);

	CoTaskMemFree(pidl);
}

void Explorerplusplus::HandleTabCtrlRange(void)
{
	int iNumTabs = TabCtrl_GetItemCount(m_hTabCtrl);

	HWND hUpDown = FindWindowEx(m_hTabCtrl,NULL,UPDOWN_CLASS,NULL);

	if(hUpDown != NULL)
	{
		SendMessage(hUpDown,UDM_SETRANGE32,0,iNumTabs-1);
	}
}

void Explorerplusplus::HandleTabText(void)
{
	HandleTabText(m_iCurrTabNum,m_iCurrTabId);
}

void Explorerplusplus::HandleTabText(int iTab,int iTabId)
{
	LPITEMIDLIST pidlDirectory = NULL;
	TCHAR szTabText[MAX_PATH];
	TCHAR szExpandedTabText[MAX_PATH];

	pidlDirectory = m_pShellBrowser[iTabId]->QueryCurrentDirectoryIdl();
	GetDisplayName(pidlDirectory,szTabText,SHGDN_INFOLDER);

	ReplaceCharacterWithString(szTabText,szExpandedTabText,
			SIZEOF_ARRAY(szExpandedTabText),'&',_T("&&"));

	TabCtrl_SetItemText(m_hTabCtrl,iTab,szExpandedTabText);

	CoTaskMemFree(pidlDirectory);
}

void Explorerplusplus::SetTabIcon(void)
{
	LPITEMIDLIST pidl = NULL;

	pidl = m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

	SetTabIcon(m_iCurrTabNum,m_iCurrTabId,pidl);

	CoTaskMemFree(pidl);
}

void Explorerplusplus::SetTabIcon(int iTabId)
{
	LPITEMIDLIST pidl = NULL;
	TCITEM tcItem;
	int nTabs;
	int i = 0;

	pidl = m_pShellBrowser[iTabId]->QueryCurrentDirectoryIdl();

	nTabs = TabCtrl_GetItemCount(m_hTabCtrl);

	for(i = 0;i < nTabs;i++)
	{
		tcItem.mask = TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);

		if((int)tcItem.lParam == iTabId)
		{
			SetTabIcon(i,iTabId,pidl);
			break;
		}
	}

	CoTaskMemFree(pidl);
}

void Explorerplusplus::SetTabIcon(int iIndex,int iTabId)
{
	LPITEMIDLIST pidl = NULL;

	pidl = m_pShellBrowser[iTabId]->QueryCurrentDirectoryIdl();

	SetTabIcon(iIndex,iTabId,pidl);

	CoTaskMemFree(pidl);
}

/* Sets a tabs icon. Normally, this icon
is the folders icon, however if the tab
is locked, the icon will be a lock. */
void Explorerplusplus::SetTabIcon(int iIndex,int iTabId,LPITEMIDLIST pidlDirectory)
{
	TCITEM			tcItem;
	SHFILEINFO		shfi;
	ICONINFO		IconInfo;
	int				iImage;
	int				iRemoveImage;

	SHGetFileInfo((LPCTSTR)pidlDirectory,0,&shfi,sizeof(shfi),
		SHGFI_PIDL|SHGFI_ICON|SHGFI_SMALLICON);

	GetIconInfo(shfi.hIcon,&IconInfo);
	iImage = ImageList_Add(TabCtrl_GetImageList(m_hTabCtrl),
		IconInfo.hbmColor,IconInfo.hbmMask);

	DeleteObject(IconInfo.hbmColor);
	DeleteObject(IconInfo.hbmMask);
	DestroyIcon(shfi.hIcon);

	/* Get the index of the current image. This image
	will be removed after the new image is set. */
	tcItem.mask=TCIF_IMAGE;
	TabCtrl_GetItem(m_hTabCtrl,iIndex,&tcItem);
	iRemoveImage=tcItem.iImage;

	/* Set the new image. */
	tcItem.mask		= TCIF_IMAGE;
	tcItem.iImage	= iImage;
	TabCtrl_SetItem(m_hTabCtrl,iIndex,&tcItem);

	if (iRemoveImage)
	{
		/* Remove the old image. */
		TabCtrl_RemoveImage(m_hTabCtrl,iRemoveImage);
	}
}