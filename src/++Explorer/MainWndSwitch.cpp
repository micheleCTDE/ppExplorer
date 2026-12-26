#include "stdafx.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "++Explorer.h"
#include "AboutDialog.h"
#include "CustomizeColorsDialog.h"
#include "DestroyFilesDialog.h"
#include "DrivesToolbar.h"
#include "FilterDialog.h"
#include "MergeFilesDialog.h"
#include "SearchDialog.h"
#include "SplitFileDialog.h"


LRESULT CALLBACK WndProcStub(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);

/* TODO: Remove once custom menu image lists have been corrected. */
extern HIMAGELIST himlMenu;

LRESULT CALLBACK WndProcStub(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	Explorerplusplus *pContainer=NULL;
	if (Msg==WM_NCCREATE)
	{
		// Create a new Explorerplusplus object to assign to this window
		pContainer=new Explorerplusplus(hwnd);
		if (!pContainer)
		{
			PostQuitMessage(0);
			return 0;
		}
		// Store the Explorerplusplus object pointer into the extra window bytes for this window
		SetWindowLongPtr(hwnd,GWLP_USERDATA,(LONG_PTR)pContainer);
	}
	else
		pContainer=(Explorerplusplus*)GetWindowLongPtr(hwnd,GWLP_USERDATA);

	if (pContainer)
		return pContainer->WindowProcedure(hwnd,Msg,wParam,lParam);
	else
		return DefWindowProc(hwnd,Msg,wParam,lParam);
}

std::shared_ptr<HistoryEntry_t> Explorerplusplus::QueryTypedDeviceFolder(const std::wstring &strInput) const
{
	class CStringSink : public NStorage::IStringSink
	{
	public:

		std::wstring m_strValue;

		void OnString(LPCWSTR pszString) override
		{
			m_strValue=pszString;
		}
	};

	NStorage::IStorageProvider *pProvider=m_PhoneDriver.GetProvider();

	if (!pProvider)
		return nullptr;

	CStringSink Parsed;

	if (FAILED(pProvider->Parse(strInput.c_str(),&Parsed)))
		return nullptr;

	NStorage::Location_t Location={pProvider->GetId(),Parsed.m_strValue};
	std::wstring strName;

	/* Only folders can be opened on a phone so far. */
	if (!QueryDeviceFolder(pProvider,Location,&strName,NULL))
		return nullptr;

	return std::make_shared<HistoryEntry_t>(Location,strName);
}

LRESULT CALLBACK Explorerplusplus::WindowProcedure(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	switch (Msg)
	{
		case WM_CREATE:
			OnWindowCreate();
		break;

		case WM_SETFOCUS:
			OnSetFocus();
			return 0;
		break;

		case CBN_KEYDOWN:
			if (wParam==VK_RETURN)
			{
				// The address is read into a string rather than a MAX_PATH buffer, so that long paths are not cut off.
				std::wstring strPath(GetWindowTextLength(m_hAddressBar)+1,_T('\0'));
				GetWindowText(m_hAddressBar,&strPath[0],(int)strPath.size());

				if (m_pActiveShellBrowser->m_bVirtualFolder && lstrcmp(strPath.c_str(),m_strAddressBarTitle.c_str())==0)
				{
					/* Nothing was changed, and the name of a folder inside a device cannot always be parsed back, so stay here. */
					Edit_SetModify(m_hAddressBar,FALSE);
					SetFocus(m_hActiveListView);
					break;
				}
				LPITEMIDLIST pidlCurrent=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
				std::wstring strCurrentDirectory;
				GetDisplayName(pidlCurrent,strCurrentDirectory,SHGDN_FORPARSING);
				CoTaskMemFree(pidlCurrent);
				std::wstring strFullFilePath;
				DecodePath(strPath.c_str(),strCurrentDirectory.c_str(),strFullFilePath);

				LPITEMIDLIST pidl=NULL;
				std::shared_ptr<HistoryEntry_t> pDeviceFolder;

				/* In a folder of a phone, a relative path is one inside that folder. */
				if (m_pActiveShellBrowser->IsLocationFolder() && PathIsRelative(strPath.c_str()) &&
					strPath.find_first_of(_T(":%"))==std::wstring::npos)
				{
					std::wstring strJoined=m_pActiveShellBrowser->QueryCurrentLocation().strPath+_T("\\")+strPath.c_str();
					TCHAR szCanonical[MAX_PATH];

					/* Removes any "." and ".." parts. */
					if (strJoined.size()<MAX_PATH && PathCanonicalize(szCanonical,strJoined.c_str()))
						strJoined=szCanonical;

					pDeviceFolder=QueryTypedDeviceFolder(strJoined);
				}

				/* Disks come before phones, so that a phone can never take the place of a path on disk. */
				if (!pDeviceFolder && FAILED(GetIdlFromParsingName(strFullFilePath.c_str(),&pidl)))
				{
					pDeviceFolder=QueryTypedDeviceFolder(strPath.c_str());

					/* A path shown for a folder inside a device cannot be parsed by the shell, so it is looked up by name. */
					if (!pDeviceFolder)
						GetIdlFromAddressBarName(strPath.c_str(),&pidl);
				}

				if (pDeviceFolder || pidl)
				{
					Edit_SetModify(m_hAddressBar,FALSE);
					HandleAddressBarTitle();
					SetFocus(m_hActiveListView);

					if (pDeviceFolder)
						BrowsePlace(*pDeviceFolder,SBSP_SAMEBROWSER|SBSP_ABSOLUTE);
					else
						OpenItem(pidl,false);

					CoTaskMemFree(pidl);
				}
				else
				{
					/* Keep the typed text, selected, so it can be corrected. */
					MessageBeep(MB_ICONWARNING);
					Edit_SetSel(m_hAddressBar,0,-1);
				}
			}
		break;

		case WM_USER_ISADDRESSBARKEY:
			{
				const MSG *pmsg=(const MSG *)lParam;
				BOOL bCtrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
				BOOL bShift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
				BOOL bAlt=(GetKeyState(VK_MENU)&0x8000)!=0;

				if (pmsg->hwnd!=m_hAddressBar || (pmsg->message!=WM_KEYDOWN && pmsg->message!=WM_SYSKEYDOWN))
					return FALSE;

				/* Accelerators that would act on the file list or navigation while the
				user is typing in the location bar. Everything else is left to the
				accelerator table. */
				switch (pmsg->wParam)
				{
					case 'A':		/* Ctrl+A, Ctrl+Shift+A */
						return (bCtrl && !bAlt) ? TRUE : FALSE;

					case 'Z':		/* Ctrl+Z */
						return (bCtrl && !bShift && !bAlt) ? TRUE : FALSE;

					case 'T':		/* Ctrl+T */
						return (bCtrl && !bShift && !bAlt) ? TRUE : FALSE;

					case 'V':		/* Ctrl+Shift+V */
						return (bCtrl && bShift && !bAlt) ? TRUE : FALSE;

					case VK_LEFT:	/* Ctrl+Left */
					case VK_RIGHT:	/* Ctrl+Right */
						return (bCtrl && !bShift && !bAlt) ? TRUE : FALSE;

					case VK_F2:
					case VK_APPS:
						return (!bCtrl && !bShift && !bAlt) ? TRUE : FALSE;

					case VK_F10:	/* Shift+F10 */
						return (!bCtrl && bShift && !bAlt) ? TRUE : FALSE;
				}

				return FALSE;
			}
			break;

		case WM_USER_ISTABWHEEL:
			{
				const MSG *pmsg=(const MSG *)lParam;

				/* Ctrl+wheel over the tab bar switches tabs. Wheel messages go to the focused
				window, and some windows (e.g. the holder window) do not forward them to
				OnMouseWheel. Intercept them here, before they are dispatched. */
				if (pmsg->message!=WM_MOUSEWHEEL || !CtrlIsPressed())
					return FALSE;
				if (WindowFromPoint(pmsg->pt)!=m_hTabCtrl)
					return FALSE;

				OnMouseWheel(MOUSEWHEEL_SOURCE_OTHER,pmsg->wParam,pmsg->lParam);
				return TRUE;
			}
		break;

		case WM_INITMENU:
			m_pCustomMenu->OnInitMenu(wParam);
			SetProgramMenuItemStates((HMENU)wParam);
		break;

		case WM_MEASUREITEM:
			{
				MEASUREITEMSTRUCT	*pMeasureItem=(MEASUREITEMSTRUCT *)lParam;
				if (pMeasureItem->CtlType==ODT_MENU)
					return m_pCustomMenu->OnMeasureItem(wParam,lParam);
				else
					return TRUE;
			}
		break;

		case WM_DRAWITEM:
			return OnDrawItem(wParam,lParam);
		break;

		case WM_DEVICECHANGE:
			OnDeviceChange(wParam,lParam);
		break;

		case WM_TIMER:
			if (wParam==PORTABLE_DEVICE_TIMER_ID)
			{
				KillTimer(hwnd,PORTABLE_DEVICE_TIMER_ID);
				OnPortableDeviceChanged();
				return 0;
			}
		break;

		case WM_USER_UPDATEWINDOWS:
			UpdateWindowStates();
		break;

		case WM_USER_ENUMBATCH:
			if (m_bTabsMap[(int)wParam])
				m_pShellBrowser[wParam]->OnEnumerationBatch();
		break;

		case WM_USER_THUMBNAILREADY:
			if (m_bTabsMap[(int)wParam])
				m_pShellBrowser[wParam]->OnThumbnailReady((ThumbnailResult_t *)lParam);
			else
				CShellBrowser::DiscardThumbnail((ThumbnailResult_t *)lParam);
		break;

		case WM_USER_DEVICESPACE:
			OnDeviceSpace(lParam);
		break;

		case WM_USER_STORAGECHANGE:
			OnStorageChange(lParam);
		break;

		case WM_USER_FILESADDED:
			if (m_bTabsMap[(int)wParam])
				m_pShellBrowser[wParam]->DirectoryAltered();
		break;

		case WM_USER_TREEVIEW_GAINEDFOCUS:
			m_hLastActiveWindow=m_hTreeView;
		break;

		case WM_USER_TREEVIEW_DROPPED:
			/* Items dropped on a device in the tree view are not reported by the device, so the list is read again. */
			RefreshCurrentTab();
		break;

		case WM_USER_DEVICEDROPPED:
			/* Items dropped on a folder of a device in the list are not reported by the device, so the node of the folder in the tree is
			refreshed, and the list is read again. The pidl was allocated by the drop target. */
			m_pMyTreeView->RefreshItemByPidl((LPITEMIDLIST)wParam);
			CoTaskMemFree((LPITEMIDLIST)wParam);
			RefreshCurrentTab();
		break;

		case WM_USER_NEWITEMINSERTED:
			if ((int)lParam!=-1)
				NListView::EditItemLabel(m_hActiveListView,(int)lParam);
		break;

		case WM_USER_GETCOLUMNNAMEINDEX:
			return LookupColumnNameStringIndex((int)wParam);
		break;

		case WM_USER_REFRESHTAB:
			if (m_bTabsMap[(int)wParam])
			{
				if ((int)wParam==m_iCurrTabId)
					RefreshTab((int)wParam);
				else
				{
					/* The tab is not the active one, so only its contents are reloaded. */
					m_pShellBrowser[wParam]->Refresh();
				}
			}
		break;

		case WM_USER_SELECTINGITEMS:
			m_bSelectingItems=(wParam!=0);
			if (!m_bSelectingItems && (int)lParam==m_iCurrTabId)
			{
				HandleStatusText();
				UpdateMainTBButtonStates();
			}
		break;

		case WM_USER_PASTEDFILES:
			{
				std::list<std::wstring> *pPastedFileList=(std::list<std::wstring> *)lParam;
				if (!(m_pActiveShellBrowser->m_NumFilesSelected+m_pActiveShellBrowser->m_NumFoldersSelected))
					m_pActiveShellBrowser->SelectItems(*pPastedFileList);
				delete pPastedFileList;
			}
		break;

		case WM_USER_DIRECTORYMODIFIED:
			if ((int)wParam==m_iCurrTabId)
				HandleStatusText();
		break;

		case WM_USER_ASSOCCHANGED:
			RefreshAllTabs();
			m_pMyTreeView->RefreshAllIcons();
		break;

		case WM_USER_HOLDERRESIZED:
			{
				m_TreeViewWidth=(int)lParam+TREEVIEW_DRAG_OFFSET;
				RECT rc;
				GetClientRect(m_hContainer,&rc);
				SendMessage(m_hContainer,WM_SIZE,SIZE_RESTORED,(LPARAM)MAKELPARAM(rc.right,rc.bottom));
			}
		break;

		case WM_COPYDATA:
			{
				COPYDATASTRUCT *pcds=(COPYDATASTRUCT*)lParam;
				if (pcds->lpData)
					BrowseFolder((TCHAR *)pcds->lpData,SBSP_ABSOLUTE,true,true);
				else
					CreateNewDefaultTab();
			}
		break;

		case WM_CHANGECBCHAIN:
			OnChangeCBChain(wParam,lParam);
		break;

		case WM_DRAWCLIPBOARD:
			OnDrawClipboard();
		break;

		case WM_APPCOMMAND:
			OnAppCommand(wParam,lParam);
		break;

		case WM_MENUCOMMAND:
			OnMenuCommand(wParam,lParam);
		break;

		case WM_COMMAND:
			return CommandHandler(hwnd,Msg,wParam,lParam);
		break;

		case WM_NOTIFY:
			return NotifyHandler(hwnd,Msg,wParam,lParam);
		break;

		case WM_SIZE:
			return OnSize(LOWORD(lParam),HIWORD(lParam));
		break;

		case WM_CLOSE:
			return OnClose();
		break;

		case WM_DESTROY:
			return OnDestroy();
		break;
	}
	return DefWindowProc(hwnd,Msg,wParam,lParam);
}

void Explorerplusplus::InitializeMenus(void)
{
	HMENU hMenu=GetMenu(m_hContainer);

	// Loop through each of the top level menus, setting all sub menus to owner drawn. Don't set top-level parent menus to owner drawn
	int nTopLevelMenus=GetMenuItemCount(hMenu);
	for (int i=0; i<nTopLevelMenus; i++)
		SetMenuOwnerDraw(GetSubMenu(hMenu,i));

	himlMenu=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP	hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himlMenu,hBitmap,NULL);

	/* <---- Main menu ----> */
	SetMenuItemBitmap(hMenu,IDM_FILE_NEWTAB,SHELLIMAGES_NEWTAB);
	SetMenuItemBitmap(hMenu,IDM_FILE_SHOWCOMMANDPROMPT,SHELLIMAGES_CMD);
	SetMenuItemBitmap(hMenu,IDM_FILE_DELETE,SHELLIMAGES_DELETE);
	SetMenuItemBitmap(hMenu,IDM_FILE_RENAME,SHELLIMAGES_RENAME);
	SetMenuItemBitmap(hMenu,IDM_FILE_PROPERTIES,SHELLIMAGES_PROPERTIES);
	SetMenuItemBitmap(hMenu,IDM_EDIT_UNDO,SHELLIMAGES_UNDO);
	SetMenuItemBitmap(hMenu,IDM_EDIT_PASTESHORTCUT,SHELLIMAGES_PASTESHORTCUT);
	SetMenuItemBitmap(hMenu,IDM_ACTIONS_NEWFOLDER,SHELLIMAGES_NEWFOLDER);
	SetMenuItemBitmap(hMenu,IDM_FILTER_CHANGEFILTER,SHELLIMAGES_FILTER);
	SetMenuItemBitmap(hMenu,IDM_BOOKMARKS_BOOKMARKTHISTAB,SHELLIMAGES_ADDFAV);
	SetMenuItemBitmap(hMenu,IDM_BOOKMARKS_ORGANIZEBOOKMARKS,SHELLIMAGES_FAV);
	SetMenuItemBitmap(hMenu,IDM_TOOLS_SEARCH,SHELLIMAGES_SEARCH);
	SetMenuItemBitmap(hMenu,IDM_TOOLS_CUSTOMIZECOLORS,SHELLIMAGES_CUSTOMIZECOLORS);
	SetMenuItemBitmap(hMenu,IDM_TOOLS_OPTIONS,SHELLIMAGES_OPTIONS);

	/* <---- Tab right click menu ----> */
	SetMenuOwnerDraw(m_hTabRightClickMenu);
	SetMenuItemBitmap(m_hTabRightClickMenu,IDM_FILE_NEWTAB,SHELLIMAGES_NEWTAB);

	/* <---- Toolbar right click menu ----> */
	SetMenuOwnerDraw(m_hToolbarRightClickMenu);

	/* <--- Bookmarks right click menu ----> */
	SetMenuOwnerDraw(m_hBookmarksRightClickMenu);
	SetMenuItemBitmap(m_hBookmarksRightClickMenu,IDM_BT_DELETE,SHELLIMAGES_DELETE);
	SetMenuItemBitmap(m_hBookmarksRightClickMenu,IDM_BT_PROPERTIES,SHELLIMAGES_PROPERTIES);

	/* <---- Application toolbar right click menu ----> */
	SetMenuOwnerDraw(m_hApplicationRightClickMenu);
	SetMenuItemBitmap(m_hApplicationRightClickMenu,IDM_APP_DELETE,SHELLIMAGES_DELETE);
	SetMenuItemBitmap(m_hApplicationRightClickMenu,IDM_APP_PROPERTIES,SHELLIMAGES_PROPERTIES);

	/* CCustomMenu will handle the drawing of all owner drawn menus. */
	m_pCustomMenu=new CCustomMenu(m_hContainer,hMenu,himlMenu);

	SetGoMenuName(hMenu,IDM_GO_CONTROLPANEL,CSIDL_CONTROLS);
	SetGoMenuName(hMenu,IDM_GO_PRINTERS,CSIDL_PRINTERS);
	SetGoMenuName(hMenu,IDM_GO_MYNETWORKPLACES,CSIDL_NETWORK);
	SetGoMenuName(hMenu,IDM_GO_NETWORKCONNECTIONS,CSIDL_CONNECTIONS);

	DeleteObject(hBitmap);
}

void Explorerplusplus::OnMenuCommand(WPARAM wParam,LPARAM lParam)
{
	UINT uMenuID=GetMenuItemID((HMENU)lParam,(int)wParam);
	if (uMenuID>=MENU_BOOKMARK_STARTID && uMenuID<=MENU_BOOKMARK_ENDID)
	{
		TCHAR szDirectory[MAX_PATH];
		GetBookmarkMenuItemDirectory((HMENU)lParam,uMenuID,szDirectory,SIZEOF_ARRAY(szDirectory));
		BrowseFolder(szDirectory,SBSP_ABSOLUTE);
	}
}

LRESULT CALLBACK Explorerplusplus::CommandHandler(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	if (!HIWORD(wParam) && LOWORD(wParam)>=MENU_BOOKMARK_STARTID && LOWORD(wParam)<=MENU_BOOKMARK_ENDID)
	{
		TCHAR szDirectory[MAX_PATH];
		GetBookmarkMenuItemDirectory(m_hBookmarksMenu,LOWORD(wParam),szDirectory,SIZEOF_ARRAY(szDirectory));
		ExpandAndBrowsePath(szDirectory,false,false);
	}
	else if (LOWORD(wParam)>=TOOLBAR_BOOKMARK_START && LOWORD(wParam)<=TOOLBAR_BOOKMARK_END)
		OnBookmarksToolbarCommand(wParam,lParam);
	else if (LOWORD(wParam)>=TOOLBAR_DRIVES_ID_START && LOWORD(wParam)<TOOLBAR_DRIVES_ID_END)
		m_pDrivesToolbar->OnCommand(wParam,lParam);
	else if (LOWORD(wParam)>=TOOLBAR_APPLICATIONS_ID_START && LOWORD(wParam)<TOOLBAR_APPLICATIONS_ID_END)
		OnApplicationToolbarCommand(wParam,lParam);

	if (IsCommandTargetInDevice() && NeedsShellFolder(LOWORD(wParam)))
		return 0;

	switch (LOWORD(wParam))
	{
		case IDM_FILE_NEWTAB:
			CreateNewDefaultTab();
		break;

		case IDM_FILE_CLOSETAB:
			CloseTab(TabCtrl_GetCurSel(m_hTabCtrl));
		break;

		case IDM_FILE_SAVESETTINGS:
			SaveAllSettings();
		break;

		case IDM_FILE_SAVEDIRECTORYLISTING:
			if (GetFileNameFromUser(m_hContainer,_T("Directory Listing.txt"),m_CurrentDirectory))
				NFileOperations::SaveDirectoryListing(m_CurrentDirectory,_T("Directory Listing.txt"));
		break;

		case TOOLBAR_SHOWCOMMANDPROMPT:
		case IDM_FILE_SHOWCOMMANDPROMPT:
			StartCommandPrompt(m_CurrentDirectory);
		break;

		case IDM_FILE_COPYFOLDERPATH:
			if (m_pActiveShellBrowser->IsLocationFolder())
				CopyTextToClipboard(m_pActiveShellBrowser->QueryLocationDisplayPath());
			else
				CopyTextToClipboard(m_CurrentDirectory);
		break;

		case IDM_FILE_COPYITEMPATH:
			OnCopyItemPath();
		break;

		case IDM_FILE_COPYUNIVERSALFILEPATHS:
			OnCopyUniversalPaths();
		break;

		case IDM_FILE_SETFILEATTRIBUTES:
			OnSetFileAttributes();
		break;

		case IDM_FILE_DELETE:
			OnFileDelete();
		break;

		case IDM_FILE_RENAME:
		case IDA_FILE_RENAME:
			OnFileRename(wParam);
		break;

		case IDM_FILE_PROPERTIES:
		case IDM_RCLICK_PROPERTIES:
			OnShowFileProperties();
		break;

		case IDM_FILE_EXIT:
			SendMessage(hwnd,WM_CLOSE,0,0);
		break;

		case IDM_EDIT_UNDO:
			m_FileActionHandler.Undo();
		break;

		case IDM_EDIT_PASTE:
			OnPaste();
		break;

		case IDM_EDIT_PASTESHORTCUT:
			PasteLinksToClipboardFiles(m_CurrentDirectory);
		break;

		case IDM_EDIT_PASTEHARDLINK:
			PasteHardLinks(m_CurrentDirectory);
		break;

		case IDM_EDIT_SELECTALL:
		case IDM_EDIT_SELECTNONE:
		case IDM_EDIT_INVERTSELECTION:
		case IDM_EDIT_SELECTALLSAMETYPE:
			m_bSelectingItems=true;
			if (LOWORD(wParam)==IDM_EDIT_SELECTALL)
				NListView::SelectAllItems(m_hActiveListView,true);
			else if (LOWORD(wParam)==IDM_EDIT_SELECTNONE)
				NListView::SelectAllItems(m_hActiveListView,false);
			else if (LOWORD(wParam)==IDM_EDIT_INVERTSELECTION)
				NListView::InvertSelection(m_hActiveListView);
			else if (LOWORD(wParam)==IDM_EDIT_SELECTALLSAMETYPE)
				HighlightSimilarFiles(m_hActiveListView);
			m_bSelectingItems=false;
			UpdateWindowStates();
			SetFocus(m_hActiveListView);
		break;

		case IDM_EDIT_WILDCARDSELECTION:
			CFilterDialog::GetClassInstance(g_hLanguageModule,IDD_FILTER,hwnd,this,CFilterDialog::SM_SELECT).ShowModalDialog();
		break;

		case IDM_EDIT_WILDCARDDESELECT:
			CFilterDialog::GetClassInstance(g_hLanguageModule,IDD_FILTER,hwnd,this,CFilterDialog::SM_DESELECT).ShowModalDialog();
		break;

		case IDM_VIEW_FOLDERS:
			m_bShowFolders=!m_bShowFolders;
			ShowWindow(m_hHolder,(m_bShowFolders ? SW_SHOW : SW_HIDE));
			ShowWindow(m_hTreeView,(m_bShowFolders ? SW_SHOW : SW_HIDE));
			ResizeWindows();
		break;

		case IDM_TOOLBARS_MAINTOOLBAR:
			m_bShowMainToolbar=!m_bShowMainToolbar;
			ShowMainRebarBand(m_hMainToolbar,m_bShowMainToolbar);
			AdjustFolderPanePosition();
			ResizeWindows();
		break;

		case IDM_TOOLBARS_ADDRESSBAR:
			m_bShowAddressBar=!m_bShowAddressBar;
			ShowMainRebarBand(m_hAddressBar,m_bShowAddressBar);
			AdjustFolderPanePosition();
			ResizeWindows();
		break;

		case IDM_TOOLBARS_BOOKMARKSTOOLBAR:
			m_bShowBookmarksToolbar=!m_bShowBookmarksToolbar;
			ShowMainRebarBand(m_hBookmarksToolbar,m_bShowBookmarksToolbar);
			AdjustFolderPanePosition();
			ResizeWindows();
		break;

		case IDM_TOOLBARS_DRIVES:
			m_bShowDrivesToolbar=!m_bShowDrivesToolbar;
			ShowMainRebarBand(m_pDrivesToolbar->GetHWND(),m_bShowDrivesToolbar);
			AdjustFolderPanePosition();
			ResizeWindows();
		break;

		case IDM_TOOLBARS_APPLICATIONTOOLBAR:
			m_bShowApplicationToolbar=!m_bShowApplicationToolbar;
			ShowMainRebarBand(m_hApplicationToolbar,m_bShowApplicationToolbar);
			AdjustFolderPanePosition();
			ResizeWindows();
		break;

		case IDM_TOOLBARS_LOCKTOOLBARS:
			OnLockToolbars();
		break;

		case IDM_FILTER_CHANGEFILTER:
			if (!m_pActiveShellBrowser->m_bApplyFilter)
				ToggleFilterStatus();  // Reapply last filter if the folder is not filtered
			else
				CFilterDialog::GetClassInstance(g_hLanguageModule,IDD_FILTER,hwnd,this,CFilterDialog::SM_FILTER).ShowModalDialog();
		break;

		case IDM_FILTER_APPLYFILTER:
			if (!m_pActiveShellBrowser->m_bApplyFilter)
				CFilterDialog::GetClassInstance(g_hLanguageModule,IDD_FILTER,hwnd,this,CFilterDialog::SM_FILTER).ShowModalDialog();
			else
				ToggleFilterStatus();  // If the folder is already filtered, remove the filter
		break;

		case TOOLBAR_APPLYFILTER:
			if (m_pActiveShellBrowser->m_bApplyFilter)
				ToggleFilterStatus();		// If the folder is already filtered, remove the filter
			else
			{
				/* If the folder is not filtered, 
				- open the "set filter" dialog if CTRL is not pressed
				- reapply the last filter is CTRL is pressed */
				if (!CtrlIsPressed())
					CFilterDialog::GetClassInstance(g_hLanguageModule,IDD_FILTER,hwnd,this,CFilterDialog::SM_FILTER).ShowModalDialog();
				else
					ToggleFilterStatus();
			}
		break;

		case IDM_VIEW_REFRESH:
			OnRefresh();
		break;

		case IDM_VIEW_SAVECOLUMNLAYOUTASDEFAULT:
		{
			// Dump the columns from the current tab, and save them as the default columns for the appropriate folder type.
			std::list<Column_t> ActiveColumnList;
			m_pActiveShellBrowser->ExportCurrentColumns(ActiveColumnList);
			LPITEMIDLIST pidl,pidlDrives,pidlControls,pidlPrinters,pidlConnections,pidlNetwork;
			pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
			SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives);
			SHGetFolderLocation(NULL,CSIDL_CONTROLS,NULL,0,&pidlControls);
			SHGetFolderLocation(NULL,CSIDL_PRINTERS,NULL,0,&pidlPrinters);
			SHGetFolderLocation(NULL,CSIDL_CONNECTIONS,NULL,0,&pidlConnections);
			SHGetFolderLocation(NULL,CSIDL_NETWORK,NULL,0,&pidlNetwork);

			IShellFolder *pShellFolder;
			SHGetDesktopFolder(&pShellFolder);
			if (pShellFolder->CompareIDs(SHCIDS_CANONICALONLY,pidl,pidlDrives)==0)
				m_MyComputerColumnList=ActiveColumnList;
			else if (pShellFolder->CompareIDs(SHCIDS_CANONICALONLY,pidl,pidlPrinters)==0)
				m_PrintersColumnList=ActiveColumnList;
			else if (pShellFolder->CompareIDs(SHCIDS_CANONICALONLY,pidl,pidlControls)==0 ||
							 pShellFolder->CompareIDs(SHCIDS_CANONICALONLY,pidl,pidlNetwork)==0 ||
							 pShellFolder->CompareIDs(SHCIDS_CANONICALONLY,pidl,pidlConnections)==0)
				m_OthersColumnList=ActiveColumnList;
			else
				m_RealFolderColumnList=ActiveColumnList;

			pShellFolder->Release();
			CoTaskMemFree(pidl);
		}
		break;

		case IDM_ACTIONS_NEWFOLDER:
			OnCreateNewFolder();
		break;

		case IDM_ACTIONS_MERGEFILES:
		{
			TCHAR szCurrentDirectory[MAX_PATH];
			m_pActiveShellBrowser->QueryCurrentDirectory(MAX_PATH,szCurrentDirectory);
			std::list<std::wstring>	FullFilenameList;
			int iItem=-1;
			while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
			{
				TCHAR szFullFilename[MAX_PATH];
				m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);
				FullFilenameList.push_back(szFullFilename);
			}
			CMergeFilesDialog::GetClassInstance(g_hLanguageModule,IDD_MERGEFILES,m_hContainer,szCurrentDirectory,FullFilenameList).ShowModalDialog();
		}
		break;

		case IDM_ACTIONS_SPLITFILE:
		{
			int iSelected=ListView_GetNextItem(m_hActiveListView,-1,LVNI_SELECTED);
			if (iSelected!=-1)
			{
				TCHAR szFullFilename[MAX_PATH];
				m_pActiveShellBrowser->QueryFullItemName(iSelected,szFullFilename);
				CSplitFileDialog::GetClassInstance(g_hLanguageModule,IDD_SPLITFILE,hwnd,szFullFilename).ShowModalDialog();
			}
		}
		break;

		case IDM_ACTIONS_DESTROYFILES:
		{
			std::list<std::wstring>	FullFilenameList;
			int iItem=-1;
			while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
			{
				TCHAR szFullFilename[MAX_PATH];
				m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);
				FullFilenameList.push_back(szFullFilename);
			}
			CDestroyFilesDialog::GetClassInstance(g_hLanguageModule,IDD_DESTROYFILES,m_hContainer,FullFilenameList).ShowModalDialog();
		}
		break;

		case IDM_GO_BACK:
		case TOOLBAR_BACK:
			BrowseFolder(EMPTY_STRING,SBSP_NAVIGATEBACK|SBSP_SAMEBROWSER);
		break;

		case IDM_GO_FORWARD:
		case TOOLBAR_FORWARD:
			BrowseFolder(EMPTY_STRING,SBSP_NAVIGATEFORWARD|SBSP_SAMEBROWSER);
		break;

		case IDM_GO_CONTROLPANEL:
			GotoFolder(CSIDL_CONTROLS);
		break;

		case IDM_GO_PRINTERS:
			GotoFolder(CSIDL_PRINTERS);
		break;

		case IDM_GO_MYNETWORKPLACES:
			GotoFolder(CSIDL_NETWORK);
		break;

		case IDM_GO_NETWORKCONNECTIONS:
			GotoFolder(CSIDL_CONNECTIONS);
		break;

		case IDM_BOOKMARKS_BOOKMARKTHISTAB:
		{
			AddBookmarkInfo_t abi;
			abi.pContainer=(void *)this;
			abi.pParentBookmark=NULL;
			abi.pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
			DialogBoxParam(g_hLanguageModule,MAKEINTRESOURCE(IDD_ADD_BOOKMARK),hwnd,BookmarkTabDlgProcStub,(LPARAM)&abi);
			CoTaskMemFree(abi.pidlDirectory);
			/* It's possible the dialog may have been cancelled or closed, but that the bookmarks
			menu still needsto be updated. This is the case when (for example), a new bookmark 
			folder is created, and the dialog is cancelled. */
			InsertBookmarksIntoMenu();
		}
		break;

		case IDM_BOOKMARKS_ORGANIZEBOOKMARKS:
			DialogBoxParam(g_hLanguageModule,MAKEINTRESOURCE(IDD_ORGANIZE_BOOKMARKS),m_hContainer,OrganizeBookmarksStub,(LPARAM)this);
		break;

		case IDM_TOOLS_MAPNETWORKDRIVE:
			WNetConnectionDialog(m_hContainer, RESOURCETYPE_DISK);
		break;

		case IDM_TOOLS_DISCONNECTNETWORKDRIVE:
			WNetDisconnectDialog(m_hContainer, RESOURCETYPE_DISK);
		break;

		case IDM_TOOLS_SEARCH:
    {
			TCHAR szCurrentDirectory[MAX_PATH];
			m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(szCurrentDirectory),szCurrentDirectory);
			CSearchDialog &sd=CSearchDialog::GetClassInstance();
			sd.SetSearchDirectory(szCurrentDirectory);
			if (sd.m_hDlg)
			{
				ShowWindow(sd.m_hDlg,SW_SHOW);
				SetFocus(sd.m_hDlg);
			}
			else
				CSearchDialog::GetClassInstance(g_hLanguageModule,IDD_SEARCH,hwnd,this).ShowModelessDialog();
		}
		break;

		case IDM_TOOLS_CUSTOMIZECOLORS:
		{
			CCustomizeColorsDialog::GetClassInstance(g_hLanguageModule,IDD_CUSTOMIZECOLORS,hwnd,&m_ColorRuleList).ShowModalDialog();
			// Causes the active listview to redraw (therefore applying any updated color schemes)
			InvalidateRect(m_hActiveListView,NULL,FALSE);
		}
		break;

		case IDM_TOOLS_OPTIONS:
			if (!g_hwndOptions)
				OnShowOptions();
			else
				SetFocus(g_hwndOptions);
		break;

		case IDM_HELP_ABOUT:
			CAboutDialog::GetClassInstance(g_hLanguageModule,IDD_ABOUT,hwnd).ShowModalDialog();
		break;

		case IDA_NEXTTAB:
			SelectAdjacentTab(true);
		break;

		case IDA_PREVIOUSTAB:
			SelectAdjacentTab(false);
		break;

		case IDA_ADDRESSBAR:
			if (m_bShowAddressBar)
			{
				SetFocus(m_hAddressBar);
				Edit_SetSel(m_hAddressBar,0,-1);
			}
		break;

		case IDA_PREVIOUSWINDOW:
			OnPreviousWindow();
		break;

		case IDA_NEXTWINDOW:
			OnNextWindow();
		break;

		case IDA_RCLICK:
			OnIdaRClick();
		break;

		case IDA_TAB_DUPLICATETAB:
			OnDuplicateTab(m_iCurrTabNum);
		break;

		case IDM_VIEW_THUMBNAILS:
		case TOOLBAR_THUMBNAILS:
			if (m_pShellBrowser[m_iCurrTabId]->m_ViewMode==VM_DETAILS)
				m_pShellBrowser[m_iCurrTabId]->SetCurrentViewMode(VM_THUMBNAILS);
			else
				m_pShellBrowser[m_iCurrTabId]->SetCurrentViewMode(VM_DETAILS);
			SendMessage(m_hMainToolbar,TB_CHECKBUTTON,(WPARAM)TOOLBAR_THUMBNAILS,(LPARAM)(m_pActiveShellBrowser->m_ViewMode==VM_THUMBNAILS));
		break;

		case IDM_BT_OPEN:
			BookmarkToolbarOpenItem(m_iSelectedRClick,false);
		break;

		case IDM_BT_OPENINNEWTAB:
			BookmarkToolbarOpenItem(m_iSelectedRClick,true);
		break;

		case IDM_BT_DELETE:
			BookmarkToolbarDeleteItem(m_iSelectedRClick);
		break;

		case IDM_BT_PROPERTIES:
			BookmarkToolbarShowItemProperties(m_iSelectedRClick);
		break;

		case IDM_BT_NEWBOOKMARK:
			BookmarkToolbarNewBookmark(m_iSelectedRClick);
		break;

		case IDM_BT_NEWFOLDER:
			BookmarkToolbarNewFolder(m_iSelectedRClick);
		break;

		case IDM_APP_OPEN:
			ApplicationToolbarOpenItem(m_iSelectedRClick,EMPTY_STRING);
		break;

		case IDM_APP_NEW:
			ApplicationToolbarNewButton();
		break;

		case IDM_APP_ADD_SEP:
		{
			ApplicationButton_t *pab=ApplicationToolbarAddItem(APP_TB_SEPARATOR_NAME,EMPTY_STRING,EMPTY_STRING,false);
			ApplicationToolbarAddButtonToToolbar(pab);
		}
		break;

		case IDM_APP_DELETE:
			ApplicationToolbarDeleteItem(m_iSelectedRClick);
		break;

		case IDM_APP_PROPERTIES:
			ApplicationToolbarShowItemProperties(m_iSelectedRClick);
		break;
	}
	return 1;
}

LRESULT CALLBACK Explorerplusplus::NotifyHandler(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	NMHDR *nmhdr;
	nmhdr=(NMHDR *)lParam;

	switch (nmhdr->code)
	{
		case NM_CLICK:
			if (!m_bSelectionFromNowhere)
				OnListViewDoubleClick(&((NMITEMACTIVATE *)lParam)->hdr);
			break;

		case NM_DBLCLK:
			OnListViewDoubleClick(nmhdr);
			break;

		case NM_RCLICK:
			OnRightClick(nmhdr);
			break;

		case NM_CUSTOMDRAW:
			return OnCustomDraw(lParam);
			break;

		case LVN_KEYDOWN:
			return OnListViewKeyDown(lParam);
			break;

		case LVN_ITEMCHANGED:
			OnListViewItemChanged(lParam);
			break;

		case LVN_BEGINDRAG:
			OnListViewBeginDrag(lParam,DRAG_TYPE_LEFTCLICK);
			break;

		case LVN_BEGINLABELEDIT:
			return OnListViewBeginLabelEdit(lParam);
			break;

		case LVN_ENDLABELEDIT:
			return OnListViewEndLabelEdit(lParam);
			break;

		case LVN_GETDISPINFO:
			OnListViewGetDisplayInfo(lParam);
			break;

		case LVN_COLUMNCLICK:
			OnListViewColumnClick(lParam);
			break;

		case TBN_DROPDOWN:
			OnTbnDropDown(lParam);
			break;

		case TBN_GETINFOTIP:
			OnTBGetInfoTip(lParam);
			break;

		case RBN_BEGINDRAG:
			SendMessage(m_hMainRebar,RB_DRAGMOVE,0,-1);
			return 0;
			break;

		case RBN_HEIGHTCHANGE:
			/* The listview and treeview may
			need to be moved to accommodate the new
			rebar size. */
			AdjustFolderPanePosition();
			ResizeWindows();
			break;

		case RBN_CHEVRONPUSHED:
			{
				NMREBARCHEVRON *pnmrc=NULL;
				HWND hToolbar=NULL;
				HMENU hMenu;
				HIMAGELIST himlBackup;
				HIMAGELIST himlSmall;
				MENUITEMINFO mii;
				TCHAR szText[512];
				TBBUTTON tbButton;
				RECT rcToolbar;
				RECT rcButton;
				RECT rcIntersect;
				LRESULT lResult;
				BOOL bIntersect;
				int iMenu=0;
				int nButtons;
				int i=0;

				hMenu=CreatePopupMenu();

				pnmrc=(NMREBARCHEVRON *)lParam;

				himlBackup=himlMenu;

				Shell_GetImageLists(NULL,&himlSmall);

				switch (pnmrc->wID)
				{
				case ID_MAINTOOLBAR:
					hToolbar=m_hMainToolbar;
					break;

				case ID_BOOKMARKSTOOLBAR:
					hToolbar=m_hBookmarksToolbar;
					break;

				case ID_DRIVESTOOLBAR:
					hToolbar=m_pDrivesToolbar->GetHWND();
					himlMenu=himlSmall;
					break;

				case ID_APPLICATIONSTOOLBAR:
					hToolbar=m_hApplicationToolbar;
					himlMenu=himlSmall;
					break;
				}

				nButtons=(int)SendMessage(hToolbar,TB_BUTTONCOUNT,0,0);

				GetClientRect(hToolbar,&rcToolbar);

				for (i=0; i<nButtons; i++)
				{
					lResult=SendMessage(hToolbar,TB_GETITEMRECT,i,(LPARAM)&rcButton);

					if (lResult)
					{
						bIntersect=IntersectRect(&rcIntersect,&rcToolbar,&rcButton);

						if (!bIntersect || rcButton.right>rcToolbar.right)
						{
							SendMessage(hToolbar,TB_GETBUTTON,i,(LPARAM)&tbButton);

							if (tbButton.fsStyle & BTNS_SEP)
							{
								mii.cbSize=sizeof(mii);
								mii.fMask=MIIM_FTYPE;
								mii.fType=MFT_SEPARATOR;
								InsertMenuItem(hMenu,i,TRUE,&mii);
							}
							else
							{
								if (IS_INTRESOURCE(tbButton.iString))
								{
									SendMessage(hToolbar,TB_GETSTRING,MAKEWPARAM(SIZEOF_ARRAY(szText),
										tbButton.iString),(LPARAM)szText);
								}
								else
								{
									StringCchCopy(szText,SIZEOF_ARRAY(szText),(LPCWSTR)tbButton.iString);
								}

								HMENU hSubMenu=NULL;
								UINT fMask;

								fMask=MIIM_ID|MIIM_STRING;
								hSubMenu=NULL;

								switch (pnmrc->wID)
								{
								case ID_MAINTOOLBAR:
									{
										switch (tbButton.idCommand)
										{
										case TOOLBAR_BACK:
											hSubMenu=CreateRebarHistoryMenu(TRUE);
											fMask |= MIIM_SUBMENU;
											break;

										case TOOLBAR_FORWARD:
											hSubMenu=CreateRebarHistoryMenu(FALSE);
											fMask |= MIIM_SUBMENU;
											break;
										}
									}
									break;

								case ID_BOOKMARKSTOOLBAR:
									{
										Bookmark_t	Bookmark;
										int iIndex=(int)SendMessage(m_hBookmarksToolbar,TB_COMMANDTOINDEX,tbButton.idCommand,0);
										if (iIndex!=-1)
										{
											SendMessage(m_hBookmarksToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton);

											m_Bookmark.RetrieveBookmark((void *)tbButton.dwData,&Bookmark);

											if (Bookmark.Type==BOOKMARK_TYPE_FOLDER)
											{
												Bookmark_t	ChildBookmark;

												hSubMenu=CreateMenu();
												m_hBookmarksMenu=CreateMenu();

												MENUINFO mi;
												mi.cbSize=sizeof(MENUINFO);
												mi.fMask=MIM_STYLE;
												mi.dwStyle=MNS_NOTIFYBYPOS;
												SetMenuInfo(hSubMenu,&mi);

												if (m_Bookmark.GetChild(&Bookmark,&ChildBookmark))
												{
													InsertBookmarksIntoMenuInternal(hSubMenu,&ChildBookmark,0,MENU_BOOKMARK_STARTID);
													InsertBookmarksIntoMenuInternal(m_hBookmarksMenu,&ChildBookmark,0,MENU_BOOKMARK_STARTID);
												}
												else
												{
													InsertBookmarksIntoMenuInternal(hSubMenu,NULL,0,MENU_BOOKMARK_STARTID);
													InsertBookmarksIntoMenuInternal(m_hBookmarksMenu,NULL,0,MENU_BOOKMARK_STARTID);
												}

												SetMenuOwnerDraw(hSubMenu);

												fMask |= MIIM_SUBMENU;
											}
										}
									}
									break;
								}

								mii.cbSize=sizeof(mii);
								mii.fMask=fMask;
								mii.wID=tbButton.idCommand;
								mii.hSubMenu=hSubMenu;
								mii.dwTypeData=szText;
								InsertMenuItem(hMenu,iMenu,TRUE,&mii);

								SetMenuItemOwnerDrawn(hMenu,iMenu);
								SetMenuItemBitmap(hMenu,tbButton.idCommand,tbButton.iBitmap);	
							}
							iMenu++;
						}
					}
				}

				POINT ptMenu;
				ptMenu.x=pnmrc->rc.left;
				ptMenu.y=pnmrc->rc.bottom;
				ClientToScreen(m_hMainRebar,&ptMenu);
				int iCmd=TrackPopupMenu(hMenu,TPM_LEFTALIGN|TPM_RETURNCMD,ptMenu.x,ptMenu.y,0,m_hMainRebar,NULL);
				if (iCmd!=0)
				{
					// We'll handle the back and forward buttons in place, and send the rest of the messages back to the main window
					if ((iCmd>=ID_REBAR_MENU_BACK_START && iCmd<=ID_REBAR_MENU_BACK_END) ||
						  (iCmd>=ID_REBAR_MENU_FORWARD_START &&	iCmd<=ID_REBAR_MENU_FORWARD_END))
					{
						if (iCmd>=ID_REBAR_MENU_BACK_START && iCmd<=ID_REBAR_MENU_BACK_END)
							iCmd=-(iCmd-ID_REBAR_MENU_BACK_START);
						else
							iCmd=iCmd-ID_REBAR_MENU_FORWARD_START;
						std::shared_ptr<HistoryEntry_t> pPlace=m_pActiveShellBrowser->m_pHistoryManager->RetrievePath(iCmd);
						if (pPlace)
							BrowsePlace(*pPlace,SBSP_ABSOLUTE|SBSP_WRITENOHISTORY);
					}
					else
						SendMessage(m_hContainer,WM_COMMAND,MAKEWPARAM(iCmd,0),0);
				}
				DestroyMenu(hMenu);
				himlMenu=himlBackup;
			}
			break;
	}
	return 0;
}