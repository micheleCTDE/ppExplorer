#include "stdafx.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "++Explorer.h"


void Explorerplusplus::UpdateWindowStates(void)
{
	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(m_CurrentDirectory),m_CurrentDirectory);

	HandleMainWindowText();
	HandleAddressBarTitle();
	UpdateMainTBButtonStates();
	HandleTabCtrlRange();
	HandleTabText(m_iCurrTabNum,m_iCurrTabId);
	HandleTreeViewSelection();
	HandleStatusText();
}

void Explorerplusplus::SetProgramMenuItemStates(HMENU hProgramMenu)
{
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
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_WILDCARDDESELECT,m_nSelected!=0);
	SetMenuItem_Enable(hProgramMenu,IDM_EDIT_SELECTNONE,m_nSelected!=0);
	SetMenuItem_Check(hProgramMenu,IDM_VIEW_FOLDERS,m_bShowFolders);
	SetMenuItem_Check(hProgramMenu,IDM_VIEW_THUMBNAILS,m_pActiveShellBrowser->m_ViewMode==VM_THUMBNAILS);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_LOCKTOOLBARS,m_bLockToolbars);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_ADDRESSBAR,m_bShowAddressBar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_APPLICATIONTOOLBAR,m_bShowApplicationToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_BOOKMARKSTOOLBAR,m_bShowBookmarksToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_DRIVES,m_bShowDrivesToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_TOOLBARS_MAINTOOLBAR,m_bShowMainToolbar);
	SetMenuItem_Check(hProgramMenu,IDM_FILTER_APPLYFILTER,m_pActiveShellBrowser->m_bApplyFilter);
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_NEWFOLDER,!m_pActiveShellBrowser->m_bVirtualFolder || m_pActiveShellBrowser->CanCreate());
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_SPLITFILE,(m_pActiveShellBrowser->m_NumFilesSelected==1) && !m_pActiveShellBrowser->m_bVirtualFolder);
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_MERGEFILES,m_nSelected>1);
	SetMenuItem_Enable(hProgramMenu,IDM_ACTIONS_DESTROYFILES,m_nSelected!=0);
	SetMenuItem_Enable(hProgramMenu,IDM_FILE_CLOSETAB,TabCtrl_GetItemCount(m_hTabCtrl)!=0);

	if (IsCommandTargetInDevice())
	{
		for (UINT uCommand=0; uCommand<0xFFFF; uCommand++)
		{
			if (NeedsShellFolder(uCommand))
				EnableMenuItem(hProgramMenu,uCommand,MF_BYCOMMAND|MF_GRAYED);
		}
	}
}

/* True while commands would act on a folder of a device driver, or on the items in it. The treeview has its own selection. */
bool Explorerplusplus::IsCommandTargetInDevice() const
{
	if (GetFocus()==m_hTreeView)
		return GetTreeDevicePlace(TreeView_GetSelection(m_hTreeView))!=nullptr;

	return m_pActiveShellBrowser && m_pActiveShellBrowser->IsLocationFolder();
}

/* The commands that work on a PIDL or a file system path, neither of which a folder of a device driver has. */
bool Explorerplusplus::NeedsShellFolder(UINT uCommand)
{
	switch (uCommand)
	{
		case IDM_FILE_SAVEDIRECTORYLISTING:
		case TOOLBAR_SHOWCOMMANDPROMPT:
		case IDM_FILE_SHOWCOMMANDPROMPT:
		case IDM_FILE_COPYITEMPATH:
		case IDM_FILE_COPYUNIVERSALFILEPATHS:
		case IDM_FILE_SETFILEATTRIBUTES:
		case IDM_FILE_DELETE:
		case IDM_FILE_RENAME:
		case IDA_FILE_RENAME:
		case IDM_FILE_PROPERTIES:
		case IDM_RCLICK_PROPERTIES:
		case IDM_EDIT_PASTE:
		case IDM_EDIT_PASTESHORTCUT:
		case IDM_EDIT_PASTEHARDLINK:
		case IDM_ACTIONS_NEWFOLDER:
		case IDM_ACTIONS_MERGEFILES:
		case IDM_ACTIONS_SPLITFILE:
		case IDM_ACTIONS_DESTROYFILES:
		case IDM_BOOKMARKS_BOOKMARKTHISTAB:
		case IDM_VIEW_SAVECOLUMNLAYOUTASDEFAULT:
		case IDM_TOOLS_SEARCH:
			return true;
	}

	return false;
}

void Explorerplusplus::HandleMainWindowText(void)
{
	if (m_pActiveShellBrowser->IsLocationFolder())
	{
		SetWindowText(m_hContainer,m_pActiveShellBrowser->QueryLocationName().c_str());
		return;
	}

	/* The folder is named by its PIDL, rather than by its path string, which the shell cannot always parse back (for example, on a phone). */
	LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	std::wstring strFolderDisplayName;
	// Don't show full paths for virtual folders
	GetDisplayName(pidl,strFolderDisplayName,m_pActiveShellBrowser->m_bVirtualFolder ? SHGDN_NORMAL : SHGDN_FORPARSING);
	CoTaskMemFree(pidl);
	SetWindowText(m_hContainer,strFolderDisplayName.c_str());
}

void Explorerplusplus::HandleAddressBarTitle(void)
{
	LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	std::wstring strParsingPath;
	GetDisplayName(pidl,strParsingPath,SHGDN_FORPARSING);
	// If the path is a GUID (i.e. of the form ::{20D04FE0-3AEA-1069-A2D8-08002B30309D}), show the folder name
	std::wstring strAddressBarTitle;
	/* A path that starts with a GUID and continues after it is a folder inside a device (for example, a phone). Its parsing name is
	not readable, so it is shown by its full name, as in the tab tooltip. A GUID on its own is a virtual folder such as This PC. */
	bool bInsideDevice=m_pActiveShellBrowser->m_bVirtualFolder && IsPathGUID(strParsingPath.c_str()) && strParsingPath.find(_T('\\'))!=std::wstring::npos;
	if (m_pActiveShellBrowser->IsLocationFolder())
		strAddressBarTitle=m_pActiveShellBrowser->QueryLocationDisplayPath();
	else if (bInsideDevice && GetDisplayName(pidl,strAddressBarTitle,SHGDN_FORADDRESSBAR))
		;
	else if (IsPathGUID(strParsingPath.c_str()))
		GetDisplayName(pidl,strAddressBarTitle,SHGDN_INFOLDER);
	else
		strAddressBarTitle=strParsingPath;

	/* A device that is reached through its entry under the Desktop node is not shown as being inside This PC. */
	if (bInsideDevice && m_pMyTreeView->IsSelectionInDeviceAlias())
	{
		size_t uSeparator=strAddressBarTitle.find(_T('\\'));
		if (uSeparator!=std::wstring::npos)
			strAddressBarTitle.erase(0,uSeparator+1);
	}
	CoTaskMemFree(pidl);

	/* Do not overwrite text the user is typing (for example, when the folder is refreshed). */
	if (GetFocus()==m_hAddressBar && Edit_GetModify(m_hAddressBar) && m_strAddressBarTitle==strAddressBarTitle)
	{
		return;
	}

	m_strAddressBarTitle=strAddressBarTitle;
	Edit_SetText(m_hAddressBar,strAddressBarTitle.c_str());
}

void Explorerplusplus::HandleTabCtrlRange(void)
{
	int iNumTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	HWND hUpDown=FindWindowEx(m_hTabCtrl,NULL,UPDOWN_CLASS,NULL);
	if (hUpDown)
		SendMessage(hUpDown,UDM_SETRANGE32,0,iNumTabs-1);
}

void Explorerplusplus::HandleTabText(int iTab,int iTabId)
{
	LPITEMIDLIST pidlDirectory=m_pShellBrowser[iTabId]->QueryCurrentDirectoryIdl();
	TCHAR szTabText[MAX_PATH]=EMPTY_STRING,szExpandedTabText[MAX_PATH];
	if (m_pShellBrowser[iTabId]->IsLocationFolder())
		StringCchCopy(szTabText,SIZEOF_ARRAY(szTabText),m_pShellBrowser[iTabId]->QueryLocationName().c_str());
	else
		GetDisplayName(pidlDirectory,szTabText,SHGDN_INFOLDER);
	ReplaceCharacterWithString(szTabText,szExpandedTabText,SIZEOF_ARRAY(szExpandedTabText),'&',_T("&&"));
	TCITEM tcItem;
	tcItem.mask=TCIF_TEXT;
	tcItem.pszText=szExpandedTabText;
	SendMessage(m_hTabCtrl,TCM_SETITEM,(WPARAM)(int)iTab,(LPARAM)&tcItem);
	CoTaskMemFree(pidlDirectory);
}

void Explorerplusplus::UpdateMainTBButtonStates(void)
{
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,TOOLBAR_BACK,m_pActiveShellBrowser->m_pHistoryManager->GetNumBackPathsStored());
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,TOOLBAR_FORWARD,m_pActiveShellBrowser->m_pHistoryManager->GetNumForwardPathsStored());
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,(WPARAM)TOOLBAR_SHOWCOMMANDPROMPT,!m_pActiveShellBrowser->m_bVirtualFolder);
	SendMessage(m_hMainToolbar,TB_CHECKBUTTON,(WPARAM)TOOLBAR_APPLYFILTER,(LPARAM)m_pActiveShellBrowser->m_bApplyFilter);
	SendMessage(m_hMainToolbar,TB_CHECKBUTTON,(WPARAM)TOOLBAR_THUMBNAILS,(LPARAM)(m_pActiveShellBrowser->m_ViewMode==VM_THUMBNAILS));
}