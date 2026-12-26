#include "stdafx.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ShellFileOperations.h"
#include "++Explorer.h"

#define CONTROL_PANEL_CATEGORY_VIEW	_T("::{26EE0668-A00A-44D7-9371-BEB064C98683}")

UINT DirectoryWatchFlags=FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_SIZE|FILE_NOTIFY_CHANGE_ATTRIBUTES|FILE_NOTIFY_CHANGE_LAST_WRITE;

UINT uParentWatchFlags=FILE_NOTIFY_CHANGE_DIR_NAME;

DWORD WINAPI Thread_IconFinder(LPVOID pParam);
void CALLBACK IconThreadInitialization(ULONG_PTR dwParam);
void CALLBACK QuitIconAPC(ULONG_PTR dwParam);

DWORD WINAPI Thread_IconFinder(LPVOID pParam)
{
	// Warning C4127 (conditional expression is constant) temporarily disabled for this funtion
	#pragma warning (disable:4127)
	while (TRUE)
	{
		SleepEx(INFINITE,TRUE);
	}
	return 0;
}

void CALLBACK IconThreadInitialization(ULONG_PTR dwParam)
{
	/* This will be balanced out by a corresponding CoUninitialize() when the thread is ended.
	It must be apartment threaded, or some icons (such as those used for XML files) may not load properly.
	It *may* be due to the fact that one or more of the other threads in use do not initialize COM/
	use the same threading model. */
	CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
}

void CALLBACK QuitIconAPC(ULONG_PTR dwParam)
{
	CoUninitialize();
}

// Main window creation. Settings are loaded very early on. Any initial settings must be in place before this
void Explorerplusplus::OnWindowCreate(void)
{
	LoadAllSettings();

	g_hLanguageModule=GetModuleHandle(NULL);

	/* Before the tabs are restored, so that they can use it. If the DLL is missing or does not match the application, the old
	phone code is all there is, as when the setting is off. */
	if (m_bUseAndroidDriver)
		m_PhoneDriver.Start(m_hContainer,WM_USER_STORAGECHANGE);

	m_hIconThread=CreateThread(NULL,0,Thread_IconFinder,NULL,0,NULL);
	SetThreadPriority(m_hIconThread,THREAD_PRIORITY_BELOW_NORMAL);
	QueueUserAPC(IconThreadInitialization,m_hIconThread,NULL);

	m_hTreeViewIconThread=CreateThread(NULL,0,Thread_IconFinder,NULL,0,NULL);
	SetThreadPriority(m_hTreeViewIconThread,THREAD_PRIORITY_BELOW_NORMAL);
	QueueUserAPC(IconThreadInitialization,m_hTreeViewIconThread,NULL);

	// These need to occur after the language module has been initialized, but before the tabs are restored
	SetMenu(m_hContainer,LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_MAINMENU)));
	m_hBookmarksMenu						=GetSubMenu(GetMenu(m_hContainer),6);
	m_hTabRightClickMenu				=GetSubMenu(LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_TAB_RCLICK)),0);
	m_hToolbarRightClickMenu		=GetSubMenu(LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_TOOLBAR_MENU)),0);
	m_hBookmarksRightClickMenu	=GetSubMenu(LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_BOOKMARKSTOOLBAR_MENU)),0);
	m_hApplicationRightClickMenu=GetSubMenu(LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_APPLICATIONTOOLBAR_MENU)),0);

	m_pDirMon=new CDirectoryMonitor();

	CreateStatusBar();
	CreateMainControls();
	InitializeTabs();
	CreateFolderControls();
	ResizeWindows();
	RestoreTabs();

	SHChangeNotifyEntry shcne;

	// Don't need to specify any file for this notification
	shcne.fRecursive=TRUE;
	shcne.pidl			=NULL;

	// Register for any shell changes. This should be done after the tabs have been created
	SHChangeNotifyRegister(m_hContainer,SHCNRF_ShellLevel,SHCNE_ASSOCCHANGED,WM_USER_ASSOCCHANGED,1,&shcne);

	// A phone is not a volume, so it is reported through the portable device interface class instead
	DEV_BROADCAST_DEVICEINTERFACE dbdi;
	ZeroMemory(&dbdi,sizeof(dbdi));
	dbdi.dbcc_size=sizeof(dbdi);
	dbdi.dbcc_devicetype=DBT_DEVTYP_DEVICEINTERFACE;
	dbdi.dbcc_classguid=PORTABLE_DEVICE_INTERFACE_GUID;
	m_hPortableDevNotify=RegisterDeviceNotification(m_hContainer,&dbdi,DEVICE_NOTIFY_WINDOW_HANDLE);

	InitializeMenus();
	// Initialize bookmarks
	InitializeBookmarkToolbarMap();
	InsertBookmarksIntoMenu();
	InsertBookmarkToolbarButtons();

	// Place the main window in the clipboard chain. This will allow the 'Paste' button to be enabled/disabled dynamically
	m_hNextClipboardViewer=SetClipboardViewer(m_hContainer);

	SetFocus(m_hActiveListView);
}

void Explorerplusplus::LoadAllSettings()
{
	LoadApplicationToolbar();
	LoadBookmarks();
	LoadColorRules();
	LoadDefaultColumns();
	LoadGenericSettings();
	LoadState();
	LoadToolbarInformation();

	// Validate settings
	if (m_TreeViewWidth<=0)
		m_TreeViewWidth=DEFAULT_TREEVIEW_WIDTH;
	ApplyToolbarSettings();
}

void Explorerplusplus::SaveAllSettings(void)
{
	SaveGenericSettings();
	SaveTabSettings();
	SaveDefaultColumns();
	SaveBookmarks();
	SaveApplicationToolbar();
	SaveToolbarInformation();
	SaveColorRules();
	SaveState();
}

void Explorerplusplus::SetMenuOwnerDraw(HMENU hMenu)
{
	int nTopLevelMenus=GetMenuItemCount(hMenu);
	SetMenuOwnerDrawInternal(hMenu,nTopLevelMenus);
}

// Marks the specified menu as owner drawn.
void Explorerplusplus::SetMenuOwnerDrawInternal(HMENU hMenu,int nMenus)
{
	MENUITEMINFO mi;
	for (int i=0; i<nMenus; i++)
	{
		SetMenuItemOwnerDrawn(hMenu,i);

		mi.cbSize=sizeof(mi);
		mi.fMask =MIIM_SUBMENU;
		GetMenuItemInfo(hMenu,i,TRUE,&mi);

		if (mi.hSubMenu)
			SetMenuOwnerDraw(mi.hSubMenu);
	}
}

void Explorerplusplus::SetMenuItemOwnerDrawn(HMENU hMenu,int iItem)
{
	MENUITEMINFO mi;
	CustomMenuInfo_t *pcmi=NULL;

	mi.cbSize=sizeof(mi);
	mi.fMask=MIIM_FTYPE|MIIM_ID;
	GetMenuItemInfo(hMenu,iItem,TRUE,&mi);

	if (!(mi.fType & MFT_OWNERDRAW))
		mi.fType |= MFT_OWNERDRAW;

	pcmi=(CustomMenuInfo_t *)malloc(sizeof(CustomMenuInfo_t));
	pcmi->bUseImage=FALSE;
	pcmi->dwItemData=0;

	mi.fMask|= MIIM_DATA;
	mi.dwItemData=(ULONG_PTR)pcmi;
	SetMenuItemInfo(hMenu,iItem,TRUE,&mi);
}

void Explorerplusplus::SetMenuItemBitmap(HMENU hMenu,UINT ItemID,int iBitmap)
{
	MENUITEMINFO mi;
	mi.cbSize=sizeof(mi);
	mi.fMask=MIIM_DATA;
	if (GetMenuItemInfo(hMenu,ItemID,FALSE,&mi))
	{
		CustomMenuInfo_t *pcmi=(CustomMenuInfo_t*)mi.dwItemData;
		if (pcmi)
		{
			pcmi->bUseImage=TRUE;
			pcmi->iImage=iBitmap;
		}
	}
}

void Explorerplusplus::GotoFolder(int FolderCSIDL)
{
	LPITEMIDLIST pidl;
	if (SHGetFolderLocation(NULL,FolderCSIDL,NULL,0,&pidl)==S_OK)
	{
		BrowseFolder(pidl,SBSP_SAMEBROWSER|SBSP_ABSOLUTE);
		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OpenListViewItem(int iItem,bool bOpenInNewTab)
{
	if (m_pActiveShellBrowser->IsLocationFolder())
	{
		/* Only folders can be opened on a phone so far. */
		std::shared_ptr<HistoryEntry_t> pChild=m_pActiveShellBrowser->QueryChildPlace(iItem);
		if (pChild)
			BrowsePlace(*pChild,SBSP_SAMEBROWSER|SBSP_ABSOLUTE,bOpenInNewTab,false);
		else
			MessageBeep(MB_ICONWARNING);
		return;
	}

	LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	LPITEMIDLIST ridl=m_pActiveShellBrowser->QueryItemRelativeIdl(iItem);
	if (ridl)
	{
		LPITEMIDLIST pidlComplete=ILCombine(pidl,ridl);
		OpenItem(pidlComplete,bOpenInNewTab);
		CoTaskMemFree(pidlComplete);
		CoTaskMemFree(ridl);
	}
	CoTaskMemFree(pidl);
}

void Explorerplusplus::OpenItem(TCHAR *szItem,bool bOpenInNewTab)
{
	LPITEMIDLIST pidlItem;
	HRESULT hr=GetIdlFromParsingName(szItem,&pidlItem);
	if (SUCCEEDED(hr))
	{
		OpenItem(pidlItem,bOpenInNewTab);
		CoTaskMemFree(pidlItem);
	}
}

void Explorerplusplus::OpenItem(LPITEMIDLIST pidlItem,bool bOpenInNewTab)
{
	bool bControlPanelParent=false;
	LPITEMIDLIST pidlControlPanel;
	HRESULT hr=SHGetFolderLocation(NULL,CSIDL_CONTROLS,NULL,0,&pidlControlPanel);
	if (SUCCEEDED(hr))
	{
		// If the parent of the item is the control panel, pass it to the shell	to open
		if (ILIsParent(pidlControlPanel,pidlItem,FALSE) && !CompareIdls(pidlControlPanel,pidlItem))
			bControlPanelParent=true;
		CoTaskMemFree(pidlControlPanel);
	}
	// Check also against Control Panel "Category View"
	if (!bControlPanelParent &&
		  SUCCEEDED(GetIdlFromParsingName(CONTROL_PANEL_CATEGORY_VIEW,&pidlControlPanel)))
	{
		if (ILIsParent(pidlControlPanel,pidlItem,FALSE) && !CompareIdls(pidlControlPanel,pidlItem))
			bControlPanelParent=true;
		CoTaskMemFree(pidlControlPanel);
	}

	SFGAOF uAttributes=SFGAO_FOLDER|SFGAO_STREAM|SFGAO_LINK;
	if (SUCCEEDED(GetItemAttributes(pidlItem,&uAttributes)))
	{
		if ((uAttributes & SFGAO_FOLDER) && !(uAttributes & SFGAO_STREAM) && !bControlPanelParent)
			BrowseFolder(pidlItem,SBSP_SAMEBROWSER,bOpenInNewTab,false);
		else if (uAttributes & SFGAO_LINK && !bControlPanelParent)
		{
			// This item is a shortcut
			TCHAR	szItemPath[MAX_PATH];
			TCHAR	szTargetPath[MAX_PATH];
			GetDisplayName(pidlItem,szItemPath,SHGDN_FORPARSING);
			hr=NFileOperations::ResolveLink(m_hContainer,0,szItemPath,szTargetPath,SIZEOF_ARRAY(szTargetPath));
			if (hr==S_OK)
			{
				/* The target of the shortcut was found successfully. Query it to determine whether
				it is a folder or not. */
				hr=GetItemAttributes(szTargetPath,&uAttributes);

				/* Note this is functionally equivalent to recursively calling this function again.
				However, the link may be arbitrarily deep (or point to itself). Therefore, DO NOT
				call this function recursively with itself without some way of stopping. */
				if (SUCCEEDED(hr))
				{
					if ((uAttributes & SFGAO_FOLDER))
					{
						LPITEMIDLIST pidlTarget;
						hr=GetIdlFromParsingName(szTargetPath,&pidlTarget);
						if (SUCCEEDED(hr))
						{
							if (!(uAttributes & SFGAO_STREAM))
								BrowseFolder(pidlTarget,SBSP_SAMEBROWSER,bOpenInNewTab,false);		// Link to folder
							else
								OpenFileItem(pidlTarget,EMPTY_STRING);	// Link to zip file
							CoTaskMemFree(pidlTarget);
						}
					}
					else
						hr=E_FAIL;
				}
			}

			/* It is possible the target may not resolve, yet the shortcut is still valid. This is
			the case with shortcut URL's for example. Also, even if the shortcut points to a dead
			folder, it should still attempted to be opened. */
			if (FAILED(hr))
				OpenFileItem(pidlItem,EMPTY_STRING);
		}
		else if (bControlPanelParent && (uAttributes & SFGAO_FOLDER))
		{
			TCHAR szParsingPath[MAX_PATH];
			TCHAR szExplorerPath[MAX_PATH];
			GetDisplayName(pidlItem,szParsingPath,SHGDN_FORPARSING);
			MyExpandEnvironmentStrings(_T("%windir%\\explorer.exe"),szExplorerPath,SIZEOF_ARRAY(szExplorerPath));

			/* Invoke Windows Explorer directly. Note that only folder
			items need to be passed directly to Explorer. Two central
			reasons:
			1. Explorer can only open folder items.
			2. Non-folder items can be opened directly (regardless of
			whether or not they're children of the control panel). */
			ShellExecute(m_hContainer,_T("open"),szExplorerPath,szParsingPath,NULL,SW_SHOWNORMAL);
		}
		else
			OpenFileItem(pidlItem,EMPTY_STRING);
	}
}

void Explorerplusplus::OpenFileItem(LPITEMIDLIST pidlItem,TCHAR *szParameters)
{
	LPITEMIDLIST pidlParent=ILClone(pidlItem);
	ILRemoveLastID(pidlParent);
	TCHAR	szItemDirectory[MAX_PATH];
	GetDisplayName(pidlParent,szItemDirectory,SHGDN_FORPARSING);
	ExecuteFileAction(m_hContainer,EMPTY_STRING,szParameters,szItemDirectory,(LPCITEMIDLIST)pidlItem);
	CoTaskMemFree(pidlParent);
}

void Explorerplusplus::OnMainToolbarRClick(void)
{
	SetMenuItem_Check(m_hToolbarRightClickMenu,IDM_TOOLBARS_LOCKTOOLBARS,m_bLockToolbars);
	SetMenuItem_Check(m_hToolbarRightClickMenu,IDM_TOOLBARS_ADDRESSBAR,m_bShowAddressBar);
	SetMenuItem_Check(m_hToolbarRightClickMenu,IDM_TOOLBARS_APPLICATIONTOOLBAR,m_bShowApplicationToolbar);
	SetMenuItem_Check(m_hToolbarRightClickMenu,IDM_TOOLBARS_BOOKMARKSTOOLBAR,m_bShowBookmarksToolbar);
	SetMenuItem_Check(m_hToolbarRightClickMenu,IDM_TOOLBARS_DRIVES,m_bShowDrivesToolbar);
	SetMenuItem_Check(m_hToolbarRightClickMenu,IDM_TOOLBARS_MAINTOOLBAR,m_bShowMainToolbar);
	SetFocus(m_hMainToolbar);
	DWORD dwPos=GetMessagePos();
	POINT ptCursor;
	ptCursor.x=GET_X_LPARAM(dwPos);
	ptCursor.y=GET_Y_LPARAM(dwPos);
	TrackPopupMenu(m_hToolbarRightClickMenu,TPM_LEFTALIGN,ptCursor.x,ptCursor.y,0,m_hMainRebar,NULL);
}

void Explorerplusplus::OnBookmarksToolbarRClick(int iItem)
{
	POINT ptCursor;
	DWORD dwPos;

	SetFocus(m_hMainToolbar);
	dwPos=GetMessagePos();
	ptCursor.x=GET_X_LPARAM(dwPos);
	ptCursor.y=GET_Y_LPARAM(dwPos);

	m_iSelectedRClick=iItem;

	TrackPopupMenu(m_hBookmarksRightClickMenu,TPM_LEFTALIGN,
		ptCursor.x,ptCursor.y,0,m_hMainRebar,NULL);
}

BOOL Explorerplusplus::OnSize(int MainWindowWidth,int MainWindowHeight)
{
	RECT			rc;
	TCITEM			tcItem;
	int				IndentBottom=0;
	int				IndentTop=0;
	int				IndentLeft=0;
	int				iIndentRebar=0;
	int				iHolderWidth;
	int				iHolderHeight;
	int				iTabBackingWidth;
	int				iTabBackingLeft;
	int				nTabs;
	int				i=0;

	if (m_hMainRebar)
	{
		GetWindowRect(m_hMainRebar,&rc);
		iIndentRebar+=GetRectHeight(&rc);
	}

	GetWindowRect(m_hStatusBar,&rc);
	IndentBottom+=GetRectHeight(&rc);

	if (m_bShowFolders)
	{
		GetClientRect(m_hHolder,&rc);
		IndentLeft=GetRectWidth(&rc);
	}

	IndentTop=iIndentRebar+TAB_WINDOW_HEIGHT;

	/* <---- Tab control+backing ----> */
	iTabBackingLeft=IndentLeft;
	iTabBackingWidth=MainWindowWidth-IndentLeft;

	UINT uFlags=SWP_SHOWWINDOW;

	SetWindowPos(m_hTabBacking,NULL,iTabBackingLeft,iIndentRebar,iTabBackingWidth,TAB_WINDOW_HEIGHT,uFlags);
	SetWindowPos(m_hTabCtrl,NULL,0,0,iTabBackingWidth,TAB_WINDOW_HEIGHT,SWP_SHOWWINDOW|SWP_NOZORDER);

	/* <---- Holder window+child windows ----> */
	iHolderHeight=MainWindowHeight-IndentBottom-iIndentRebar;
	iHolderWidth =m_TreeViewWidth;
	// Holder
	SetWindowPos(m_hHolder,NULL,0,iIndentRebar,iHolderWidth,iHolderHeight,SWP_NOZORDER);
	// Treeview
	SetWindowPos(m_hTreeView,NULL,1,0,iHolderWidth-5,iHolderHeight,SWP_NOZORDER);

	/* <---- ALL listview windows ----> */
	nTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	for (i=0; i<nTabs; i++)
	{
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
		uFlags=SWP_NOZORDER;
		if ((int)tcItem.lParam==m_iCurrTabId)
			uFlags|=SWP_SHOWWINDOW;
		SetWindowPos(m_hListView[(int)tcItem.lParam],NULL,IndentLeft,IndentTop,MainWindowWidth-IndentLeft,
								 MainWindowHeight-IndentBottom-IndentTop,uFlags);
	}


	// Status bar
	RECT rc_sb;
	GetWindowRect(m_hStatusBar,&rc_sb);
	SetWindowPos(m_hStatusBar,NULL,0,MainWindowHeight-(rc_sb.bottom-rc_sb.top),MainWindowWidth,24,SWP_NOZORDER);
	SetStatusBarParts(MainWindowWidth);
	UpdateLoadingIndicator();
	// Rebar
	MoveWindow(m_hMainRebar,0,0,MainWindowWidth,0,FALSE);

	SetFocus(m_hLastActiveWindow);
	return TRUE;
}

int Explorerplusplus::OnDestroy(void)
{
	m_PhoneDriver.Stop();

	if (m_pClipboardDataObject)
	{
		if (OleIsCurrentClipboard(m_pClipboardDataObject)==S_OK)
		{
			/* Ensure that any data that was copied to the clipboard
			remains there after we exit. */
			OleFlushClipboard();
		}
	}

	if (m_hPortableDevNotify)
	{
		UnregisterDeviceNotification(m_hPortableDevNotify);
		m_hPortableDevNotify=NULL;
	}

	CoTaskMemFree(m_pidlDeviceSpace);
	m_pidlDeviceSpace=NULL;
	CoTaskMemFree(m_pidlDeviceSpacePending);
	m_pidlDeviceSpacePending=NULL;
	m_strDeviceSpace.clear();
	m_strDeviceSpacePending.clear();

	QueueUserAPC(QuitIconAPC,m_hIconThread,NULL);

	ImageList_Destroy(m_himlToolbarSmall);

	ChangeClipboardChain(m_hContainer,m_hNextClipboardViewer);
	PostQuitMessage(0);

	return 0;
}

int Explorerplusplus::OnClose(void)
{
	m_iLastSelectedTab=m_iCurrTabNum;
	SaveAllSettings();
	RevokeDragDrop(m_hTabCtrl);
	DestroyWindow(m_hContainer);
	return 0;
}

void Explorerplusplus::OnDirChanged(int iTabId)
{
	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(m_CurrentDirectory),m_CurrentDirectory);
	SetCurrentDirectory(m_CurrentDirectory);

	HandleDirectoryMonitoring(iTabId);
	m_nSelected=0;

	/* Set the focus back to the first item. */
	ListView_SetItemState(m_hActiveListView,0,LVIS_FOCUSED,LVIS_FOCUSED);
	UpdateWindowStates();
	LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	SetTabIcon(m_iCurrTabNum,m_iCurrTabId,pidl);
	CoTaskMemFree(pidl);
}

void Explorerplusplus::OnTabCtrlGetDispInfo(LPARAM lParam)
{
	HWND			ToolTipControl;
	LPNMTTDISPINFO	lpnmtdi;
	NMHDR			*nmhdr=NULL;
	static TCHAR	szTabToolTip[512];
	TCITEM			tcItem;

	lpnmtdi=(LPNMTTDISPINFO)lParam;
	nmhdr=&lpnmtdi->hdr;

	ToolTipControl=(HWND)SendMessage(m_hTabCtrl,TCM_GETTOOLTIPS,0,0);

	if (nmhdr->hwndFrom==ToolTipControl)
	{
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,nmhdr->idFrom,&tcItem);

		CShellBrowser *pTabShellBrowser=m_pShellBrowser[(int)tcItem.lParam];
		std::wstring strTabToolTip;
		LPITEMIDLIST pidlTab=NULL;
		if (pTabShellBrowser->m_bVirtualFolder)
			pidlTab=pTabShellBrowser->QueryCurrentDirectoryIdl();

		/* The parsing name of a folder inside a device is not readable, so the name shown in the address bar is used instead. */
		if (pTabShellBrowser->IsLocationFolder())
			StringCchCopy(szTabToolTip,SIZEOF_ARRAY(szTabToolTip),pTabShellBrowser->QueryLocationDisplayPath().c_str());
		else if (pidlTab && GetDisplayName(pidlTab,strTabToolTip,SHGDN_FORADDRESSBAR))
			StringCchCopy(szTabToolTip,SIZEOF_ARRAY(szTabToolTip),strTabToolTip.c_str());
		else
			pTabShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(szTabToolTip),szTabToolTip);

		CoTaskMemFree(pidlTab);
		lpnmtdi->lpszText=szTabToolTip;
	}
}

void Explorerplusplus::OnSetFocus(void)
{
	SetFocus(m_hLastActiveWindow);
}

/*
*Called when the contents of the clipboard change.
*All cut items are deghosted, and the 'Paste' button
*is enabled/disabled.
 */
void Explorerplusplus::OnDrawClipboard(void)
{
	if (m_pClipboardDataObject)
	{
		if (OleIsCurrentClipboard(m_pClipboardDataObject)==S_FALSE)
		{
			/* Deghost all items that have been 'cut'. */
			for each (auto strFile in m_CutFileNameList)
			{
				// Only deghost the items if the tab they are/were in still exists
				if (m_bTabsMap[m_iCutTabInternal])
				{
					int iItem=m_pShellBrowser[m_iCutTabInternal]->LocateFileItemIndex(strFile.c_str());

					/* It is possible that the ghosted file does NOT exist within the current folder.
					This is the case when (for example), a file is cut, and the folder is changed, 
					in which case the item is no longer available. */
					if (iItem!=-1)
						m_pShellBrowser[m_iCutTabInternal]->SetGhostStatus(iItem,false);
				}
			}

			m_CutFileNameList.clear();
			ClearCutDeviceState();

			/* Deghost any cut treeview items. */
			if (m_hCutTreeViewItem)
			{
				TVITEM tvItem;

				tvItem.mask=TVIF_HANDLE|TVIF_STATE;
				tvItem.hItem=m_hCutTreeViewItem;
				tvItem.state=0;
				tvItem.stateMask=TVIS_CUT;
				TreeView_SetItem(m_hTreeView,&tvItem);

				m_hCutTreeViewItem=NULL;
			}

			m_pClipboardDataObject->Release();
			m_pClipboardDataObject=NULL;
		}
	}

	/* Forward the message to the next window in the chain. */
	SendMessage(m_hNextClipboardViewer,WM_DRAWCLIPBOARD,0,0);
}

void Explorerplusplus::OnChangeCBChain(WPARAM wParam,LPARAM lParam)
{
	if ((HWND)wParam==m_hNextClipboardViewer)
		m_hNextClipboardViewer=(HWND)lParam;
	else if (m_hNextClipboardViewer)
		SendMessage(m_hNextClipboardViewer,WM_CHANGECBCHAIN,wParam,lParam);
}

void Explorerplusplus::HandleDirectoryMonitoring(int iTabId)
{
	int iDirMonitorId=m_pShellBrowser[iTabId]->GetDirMonitorId();
	// Stop monitoring old directory
	m_pDirMon->StopDirectoryMonitor(iDirMonitorId);
	TCHAR	szDirectoryToWatch[MAX_PATH];
	m_pShellBrowser[iTabId]->QueryCurrentDirectory(SIZEOF_ARRAY(szDirectoryToWatch),szDirectoryToWatch);
	// Don't watch virtual folders
	if (m_pShellBrowser[iTabId]->m_bVirtualFolder)
		iDirMonitorId=-1;
	else
	{
		DirectoryAltered_t *pDirectoryAltered=(DirectoryAltered_t*)malloc(sizeof(DirectoryAltered_t));
		pDirectoryAltered->iIndex=iTabId;
		pDirectoryAltered->iFolderIndex=m_pShellBrowser[iTabId]->m_iUniqueFolderIndex;
		pDirectoryAltered->pData=this;
		// Start monitoring new directory
		iDirMonitorId=m_pDirMon->WatchDirectory(NULL,szDirectoryToWatch,DirectoryWatchFlags,DirectoryAlteredCallback,FALSE,
																						(void*)pDirectoryAltered);
	}
	m_pShellBrowser[iTabId]->SetDirMonitorId(iDirMonitorId);
}

void Explorerplusplus::OnTbnDropDown(LPARAM lParam)
{
	RECT rc;
	GetWindowRect(m_hMainToolbar,&rc);
	POINT	ptOrigin;
	ptOrigin.x=rc.left;
	ptOrigin.y=rc.bottom-4;
	NMTOOLBAR	*nmTB=(NMTOOLBAR*)lParam;
	if (nmTB->iItem==TOOLBAR_BACK)
	{
		SendMessage(m_hMainToolbar,TB_GETRECT,(WPARAM)TOOLBAR_BACK,(LPARAM)&rc);
		ptOrigin.x+=rc.left;
		std::shared_ptr<HistoryEntry_t> pPlace=m_pActiveShellBrowser->CreateHistoryPopup(m_hContainer,&ptOrigin,TRUE);
		if (pPlace)
			BrowsePlace(*pPlace,SBSP_ABSOLUTE|SBSP_WRITENOHISTORY);
	}
	else if (nmTB->iItem==TOOLBAR_FORWARD)
	{
		SendMessage(m_hMainToolbar,TB_GETRECT,(WPARAM)TOOLBAR_FORWARD,(LPARAM)&rc);
		ptOrigin.x+=rc.left;
		std::shared_ptr<HistoryEntry_t> pPlace=m_pActiveShellBrowser->CreateHistoryPopup(m_hContainer,&ptOrigin,FALSE);
		if (pPlace)
			BrowsePlace(*pPlace,SBSP_ABSOLUTE|SBSP_WRITENOHISTORY);
	}
}

void Explorerplusplus::OnTabMClick(WPARAM wParam,LPARAM lParam)
{
	if (GetFocus()==m_hTabCtrl)
	{
		TCHITTESTINFO	htInfo;
		htInfo.pt.x=LOWORD(lParam);
		htInfo.pt.y=HIWORD(lParam);
		int iTabHit=TabCtrl_HitTest(m_hTabCtrl,&htInfo);
		if (iTabHit!=-1)
			ProcessTabCommand(IDM_TAB_CLOSETAB,iTabHit);
	}
}

BOOL Explorerplusplus::OnDrawItem(WPARAM wParam,LPARAM lParam)
{
	DRAWITEMSTRUCT *pDrawItem=(DRAWITEMSTRUCT*)lParam;
	if (pDrawItem->CtlType== ODT_MENU)
		return m_pCustomMenu->OnDrawItem(wParam,lParam);
	return TRUE;
}

void Explorerplusplus::OnPreviousWindow(void)
{
	if (m_bListViewRenaming)
		SendMessage(ListView_GetEditControl(m_hActiveListView),WM_USER_KEYDOWN,VK_TAB,VK_SHIFT);
	else
	{
		if (GetFocus()==m_hActiveListView && m_bShowFolders)
			SetFocus(m_hTreeView);
		else
			SetFocus(m_hActiveListView);
	}
}

void Explorerplusplus::OnNextWindow(void)
{
	if (m_bListViewRenaming)
		SendMessage(ListView_GetEditControl(m_hActiveListView),WM_USER_KEYDOWN,VK_TAB,0);
	else
	{
		if (GetFocus()==m_hActiveListView && m_bShowFolders)
			SetFocus(m_hTreeView);
		else
			SetFocus(m_hActiveListView);
	}
}

void Explorerplusplus::CreateStatusBar(void)
{
	UINT StatusBarStyles=WS_CHILD|WS_CLIPSIBLINGS|SBARS_SIZEGRIP|WS_CLIPCHILDREN|WS_VISIBLE;
	m_hStatusBar=CreateWindow(STATUSCLASSNAME,EMPTY_STRING,StatusBarStyles,0,0,0,0,m_hContainer,NULL,GetModuleHandle(0),NULL);
}

void Explorerplusplus::SetGoMenuName(HMENU hMenu,UINT uMenuID,UINT csidl)
{
	MENUITEMINFO	mii;
	LPITEMIDLIST	pidl=NULL;
	TCHAR			szFolderName[MAX_PATH];
	HRESULT			hr;

	hr=SHGetFolderLocation(NULL,csidl,NULL,0,&pidl);

	/* Don't use SUCCEEDED(hr). */
	if (hr==S_OK)
	{
		GetDisplayName(pidl,szFolderName,SHGDN_INFOLDER);

		mii.cbSize=sizeof(mii);
		mii.fMask=MIIM_STRING;
		mii.dwTypeData=szFolderName;
		SetMenuItemInfo(hMenu,uMenuID,FALSE,&mii);

		CoTaskMemFree(pidl);
	}
	else
	{
		mii.cbSize=sizeof(mii);
		mii.fMask=MIIM_DATA;
		GetMenuItemInfo(hMenu,uMenuID,FALSE,&mii);

		/* Free the custom menu information. */
		free((CustomMenuInfo_t *)mii.dwItemData);

		/* Now, delete the menu .*/
		DeleteMenu(hMenu,uMenuID,MF_BYCOMMAND);
	}
}

HRESULT Explorerplusplus::BrowseFolder(const TCHAR *szPath,UINT wFlags,bool bOpenInNewTab,bool bSwitchToNewTab)
{
	// Doesn't matter if we can't get the pidl here, as some paths will be relative, or will be filled by the shellbrowser
	LPITEMIDLIST pidl=NULL;
	HRESULT hr=GetIdlFromParsingName(szPath,&pidl);
	BrowseFolder(pidl,wFlags,bOpenInNewTab,bSwitchToNewTab);
	if (SUCCEEDED(hr))
		CoTaskMemFree(pidl);
	return hr;
}

HRESULT Explorerplusplus::BrowsePlace(const HistoryEntry_t &Place,UINT wFlags,bool bOpenInNewTab,bool bSwitchToNewTab)
{
	if (!Place.IsLocationOnly())
		return BrowseFolder(Place.pidl,wFlags,bOpenInNewTab,bSwitchToNewTab);

	int iTabObjectIndex=m_iCurrTabId;
	HRESULT hr;
	if (!bOpenInNewTab)
		hr=m_pActiveShellBrowser->BrowsePlace(Place,wFlags);
	else
		hr=CreateLocationTab(Place,NULL,bSwitchToNewTab,&iTabObjectIndex);

	if (SUCCEEDED(hr))
		OnDirChanged(iTabObjectIndex);

	return hr;
}

HRESULT Explorerplusplus::BrowseFolder(LPITEMIDLIST pidlDirectory,UINT wFlags,bool bOpenInNewTab,bool bSwitchToNewTab)
{
	HRESULT hr=E_FAIL;
	int iTabObjectIndex=-1;
	if (!bOpenInNewTab)
	{
		hr=m_pActiveShellBrowser->BrowseFolder(pidlDirectory,wFlags);
		iTabObjectIndex=m_iCurrTabId;
	}
	else
		hr=CreateNewTab(pidlDirectory,NULL,bSwitchToNewTab,&iTabObjectIndex);
	if (SUCCEEDED(hr))
		OnDirChanged(iTabObjectIndex);
	return hr;
}

void Explorerplusplus::SetDefaultColumns(void)
{
	m_RealFolderColumnList.push_back(Column_t(CM_NAME,DEFAULT_COLUMN_WIDTH));
	m_RealFolderColumnList.push_back(Column_t(CM_TYPE,DEFAULT_COLUMN_WIDTH));
	m_RealFolderColumnList.push_back(Column_t(CM_SIZE,DEFAULT_COLUMN_WIDTH));
	m_RealFolderColumnList.push_back(Column_t(CM_DATEMODIFIED,DEFAULT_COLUMN_WIDTH));
	m_RealFolderColumnList.push_back(Column_t(CM_ATTRIBUTES,DEFAULT_COLUMN_WIDTH));
	m_MyComputerColumnList.push_back(Column_t(CM_NAME,DEFAULT_COLUMN_WIDTH));
	m_MyComputerColumnList.push_back(Column_t(CM_TOTALSIZE,DEFAULT_COLUMN_WIDTH));
	m_MyComputerColumnList.push_back(Column_t(CM_FREESPACE,DEFAULT_COLUMN_WIDTH));
	m_OthersColumnList.push_back(Column_t(CM_NAME,DEFAULT_COLUMN_WIDTH));
	m_PrintersColumnList.push_back(Column_t(CM_NAME,DEFAULT_COLUMN_WIDTH));
	m_PrintersColumnList.push_back(Column_t(CM_NUMPRINTERDOCUMENTS,DEFAULT_COLUMN_WIDTH));
	m_PrintersColumnList.push_back(Column_t(CM_PRINTERSTATUS,DEFAULT_COLUMN_WIDTH));
}

void Explorerplusplus::OnLockToolbars(void)
{
	m_bLockToolbars=!m_bLockToolbars;
	int nBands=(int)SendMessage(m_hMainRebar,RB_GETBANDCOUNT,0,0);
	for (int i=0; i<nBands; i++)
	{
		REBARBANDINFO	rbbi;
		rbbi.cbSize=sizeof(REBARBANDINFO);
		rbbi.fMask=RBBIM_STYLE;
		SendMessage(m_hMainRebar,RB_GETBANDINFO,i,(LPARAM)&rbbi);
		if (m_bLockToolbars)
		{
			rbbi.fStyle&=~RBBS_GRIPPERALWAYS;
			rbbi.fStyle|=RBBS_NOGRIPPER;
		}
		else
		{
			rbbi.fStyle&=~RBBS_NOGRIPPER;
			rbbi.fStyle|=RBBS_GRIPPERALWAYS;
		}
		SendMessage(m_hMainRebar,RB_SETBANDINFO,i,(LPARAM)&rbbi);
	}
}

void Explorerplusplus::OnCreateNewFolder(void)
{
	if (m_pActiveShellBrowser->m_bVirtualFolder)
	{
		/* A folder inside a device has no file system path, so the new folder is created through its shell folder. */
		LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
		LPITEMIDLIST pidlNewFolder=NULL;

		if (SUCCEEDED(NShellFileOperations::NewFolder(pidlDirectory,&pidlNewFolder)))
		{
			/* The new folder is not reported by the device, so the list is refreshed to show it. */
			RefreshCurrentTab();

			m_bSelectingItems=true;
			NListView::SelectAllItems(m_hActiveListView,false);
			m_bSelectingItems=false;
			UpdateWindowStates();
			SetFocus(m_hActiveListView);

			LPITEMIDLIST pidlItem=ILCombine(pidlDirectory,pidlNewFolder);
			/* A device does not report new folders, so the tree is told of it here. */
			m_pMyTreeView->AddItemByPidl(pidlItem);
			m_pActiveShellBrowser->QueueRename(pidlItem);
			CoTaskMemFree(pidlItem);
			CoTaskMemFree(pidlNewFolder);
		}
		else
			MessageBox(m_hContainer,_T("The folder could not be created"),PPE_PROGRAM_NAME,MB_ICONERROR|MB_OK);

		CoTaskMemFree(pidlDirectory);
		return;
	}
	TCHAR szNewFolderName[MAX_PATH*10];
	if (SUCCEEDED(CreateNewFolder(m_CurrentDirectory,szNewFolderName,SIZEOF_ARRAY(szNewFolderName))))
	{
		m_bSelectingItems=true;
		NListView::SelectAllItems(m_hActiveListView,false);
		m_bSelectingItems=false;
		UpdateWindowStates();
		SetFocus(m_hActiveListView);

		LPITEMIDLIST pidlItem=NULL;
		GetIdlFromParsingName(szNewFolderName,&pidlItem);
		m_pActiveShellBrowser->QueueRename((LPITEMIDLIST)pidlItem);
		CoTaskMemFree(pidlItem);
	}
	else
		MessageBox(m_hContainer,_T("The folder could not be created"),PPE_PROGRAM_NAME,MB_ICONERROR|MB_OK);
}

void Explorerplusplus::OnAppCommand(WPARAM wParam,LPARAM lParam)
{
	switch (GET_APPCOMMAND_LPARAM(lParam))
	{
	case APPCOMMAND_BROWSER_BACKWARD:
		// This will cancel any menu that may be shown at the moment
		SendMessage(m_hContainer,WM_CANCELMODE,0,0);
		BrowseFolder(EMPTY_STRING,SBSP_NAVIGATEBACK|SBSP_SAMEBROWSER);
		break;

	case APPCOMMAND_BROWSER_FORWARD:
		SendMessage(m_hContainer,WM_CANCELMODE,0,0);
		BrowseFolder(EMPTY_STRING,SBSP_NAVIGATEFORWARD|SBSP_SAMEBROWSER);
		break;

	case APPCOMMAND_BROWSER_REFRESH:
		SendMessage(m_hContainer,WM_CANCELMODE,0,0);
		OnRefresh();
		break;

	case APPCOMMAND_CLOSE:
		SendMessage(m_hContainer,WM_CANCELMODE,0,0);
		CloseTab(TabCtrl_GetCurSel(m_hTabCtrl));
		break;

	case APPCOMMAND_COPY:
		OnCopy(true);
		break;

	case APPCOMMAND_CUT:
		OnCopy(false);
		break;

	case APPCOMMAND_PASTE:
		OnPaste();
		break;

	case APPCOMMAND_UNDO:
		m_FileActionHandler.Undo();
		break;
	}
}

void Explorerplusplus::OnRefresh(void)
{
	if (GetFocus()==m_hTreeView)
		m_pMyTreeView->RefreshSelectedNode();
	else
		RefreshCurrentTab();
}

void Explorerplusplus::ToggleFilterStatus(void)
{
	ApplyFilterToActiveTab(!m_pActiveShellBrowser->m_bApplyFilter);
}

void Explorerplusplus::ApplyFilterToActiveTab(bool bFilterStatus)
{
	/* Stop the selection notifications caused by rebuilding the list from refreshing the status bar and toolbars. */
	m_bSelectingItems=true;
	m_pActiveShellBrowser->ApplyFilter(bFilterStatus);
	m_nSelected=0;
	m_bSelectingItems=false;

	/* Set the focus back to the first item, as is done when a folder is refreshed. */
	ListView_SetItemState(m_hActiveListView,0,LVIS_FOCUSED,LVIS_FOCUSED);
	UpdateWindowStates();
}

void Explorerplusplus::OnIdaRClick(void)
{
	HWND hFocus=GetFocus();
	if (hFocus==m_hActiveListView)
	{
		POINT ptMenuOrigin={0,0};
		if (ListView_GetSelectedCount(m_hActiveListView)==0)
			GetCursorPos(&ptMenuOrigin);
		else
		{
			int iItem=ListView_GetNextItem(m_hActiveListView,-1,LVNI_FOCUSED);
			if (iItem!=-1)
			{
				POINT ptItem;
				ListView_GetItemPosition(m_hActiveListView,iItem,&ptItem);
				ClientToScreen(m_hActiveListView,&ptItem);
				ptMenuOrigin.x=ptItem.x+15;
				ptMenuOrigin.y=ptItem.y+15;
			}
		}
		OnListViewRClick(m_hActiveListView,&ptMenuOrigin);
	}
	else if (hFocus==m_hTreeView)
	{
		HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView);
		RECT rcItem;
		TreeView_GetItemRect(m_hTreeView,hSelection,&rcItem,TRUE);
		POINT ptOrigin;
		ptOrigin.x=rcItem.left;
		ptOrigin.y=rcItem.top;
		ClientToScreen(m_hTreeView,&ptOrigin);
		ptOrigin.y+=(rcItem.bottom-rcItem.top)/2;
		if (hSelection)
			OnTreeViewRightClick((WPARAM)hSelection,(LPARAM)&ptOrigin);
	}
}

void Explorerplusplus::ShowMainRebarBand(HWND hwnd,BOOL bShow)
{
	int nBands=(UINT)SendMessage(m_hMainRebar,RB_GETBANDCOUNT,0,0);
	REBARBANDINFO rbi;
	rbi.cbSize=sizeof(rbi);
	rbi.fMask=RBBIM_CHILD;
	for (int i=0; i<nBands; i++)
	{
		if (SendMessage(m_hMainRebar,RB_GETBANDINFO,i,(LPARAM)&rbi) && hwnd==rbi.hwndChild)
		{
			SendMessage(m_hMainRebar,RB_SHOWBAND,i,bShow);
			return;
		}
	}
}

LRESULT Explorerplusplus::OnCustomDraw(LPARAM lParam)
{
	NMLVCUSTOMDRAW *pnmlvcd=(NMLVCUSTOMDRAW *)lParam;
	if (pnmlvcd->nmcd.hdr.hwndFrom==m_hActiveListView)
	{
		NMCUSTOMDRAW *pnmcd=&pnmlvcd->nmcd;
		switch (pnmcd->dwDrawStage)
		{
			case CDDS_PREPAINT:
				return CDRF_NOTIFYITEMDRAW;
			break;

			case CDDS_ITEMPREPAINT|CDDS_SUBITEM:
			{
				if (pnmlvcd->iSubItem!=0)
				{
					pnmlvcd->clrTextBk=(COLORREF)0xff000000;
					return CDRF_NOTIFYITEMDRAW;
				}

				DWORD dwAttributes=m_pActiveShellBrowser->QueryFileAttributes((int)(pnmcd->dwItemSpec));
				TCHAR szFileName[MAX_PATH];
				if (m_pActiveShellBrowser->HasFileSystemPath((int)(pnmcd->dwItemSpec)))
				{
					m_pActiveShellBrowser->QueryFullItemName((int)(pnmcd->dwItemSpec),szFileName);
					PathStripPath(szFileName);
				}
				else
				{
					/* The parsing name of an item without a path (for example on a phone) does not end in its name. */
					m_pActiveShellBrowser->QueryDisplayName((int)(pnmcd->dwItemSpec),SIZEOF_ARRAY(szFileName),szFileName);
				}

				for each (auto ColorRule in m_ColorRuleList)
				{
					bool bMatchFileName=false, bMatchAttributes=false;
					if (ColorRule.strFilterPattern.size() || ColorRule.dwFilterAttributes)
					{ // Avoid matching empty rules
						if (!ColorRule.strFilterPattern.size() || CheckWildcardMatch(ColorRule.strFilterPattern.c_str(),szFileName,false,false))
							bMatchFileName=true;
						DWORD dwAttrib=(ColorRule.dwFilterAttributes & ~FILE_ATTRIBUTE_VIRTUAL);
						if (!dwAttrib || (dwAttrib & dwAttributes))
							bMatchAttributes=true;
						/* Items inside a device are content, so they are not virtual items. */
						if (bMatchAttributes && (ColorRule.dwFilterAttributes & FILE_ATTRIBUTE_VIRTUAL) &&
							  (m_pActiveShellBrowser->IsFileReal((int)(pnmcd->dwItemSpec)) || m_pActiveShellBrowser->IsDeviceItem((int)(pnmcd->dwItemSpec))))
							bMatchAttributes=false;
					}
					if (bMatchFileName && bMatchAttributes)
					{
						pnmlvcd->clrText=ColorRule.fgColor;
						pnmlvcd->clrTextBk=ColorRule.bgColor;
						return CDRF_NOTIFYITEMDRAW;
					}
				}
			}
			break;
		}
		return CDRF_NOTIFYITEMDRAW;
	}
	return 0;
}

void Explorerplusplus::NavigateUp(void)
{
	TCHAR szDirectory[MAX_PATH];
	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(szDirectory),szDirectory);
	PathStripPath(szDirectory);

	if (m_pActiveShellBrowser->IsLocationFolder())
		StringCchCopy(szDirectory,SIZEOF_ARRAY(szDirectory),m_pActiveShellBrowser->QueryLocationName().c_str());
	else if (m_pActiveShellBrowser->m_bVirtualFolder)
	{
		/* The last part of the parsing name of a folder inside a device is not the name of the folder in the list above it,
		so the name of the folder is used instead. */
		LPITEMIDLIST pidlCurrent=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
		std::wstring strName;
		if (GetDisplayName(pidlCurrent,strName,SHGDN_INFOLDER))
			StringCchCopy(szDirectory,SIZEOF_ARRAY(szDirectory),strName.c_str());
		CoTaskMemFree(pidlCurrent);
	}

	BrowseFolder(EMPTY_STRING,SBSP_PARENT|SBSP_SAMEBROWSER);
	m_pActiveShellBrowser->SelectFiles(szDirectory);
}

void Explorerplusplus::NavigateToTreeRoot(void)
{
	HTREEITEM hItem=m_pMyTreeView->GetRoot();
	LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
	BrowseFolder(pidl,SBSP_ABSOLUTE|SBSP_SAMEBROWSER);
	CoTaskMemFree(pidl);
}
