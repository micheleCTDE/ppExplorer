/******************************************************************
 *
 * Project: ++Explorer
 * File: ++Explorer.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Main file for the Explorerplusplus class.
*****************************************************************/

#include "stdafx.h"
#include "++Explorer.h"
#include "../Helper/ShellHelper.h"


CRITICAL_SECTION	g_csDirMonCallback;

/* IUnknown interface members. */
HRESULT __stdcall Explorerplusplus::QueryInterface(REFIID iid, void **ppvObject)
{
	*ppvObject=NULL;
	return E_NOINTERFACE;
}

ULONG __stdcall Explorerplusplus::AddRef(void)
{
	return ++m_iRefCount;
}

ULONG __stdcall Explorerplusplus::Release(void)
{
	m_iRefCount--;
	
	if(m_iRefCount == 0)
	{
		delete this;
		return 0;
	}

	return m_iRefCount;
}

Explorerplusplus::Explorerplusplus(HWND hwnd)
{
	m_iRefCount						=1;
	m_hContainer					=hwnd;
	m_iCurrTabNum					=-1;
	m_iCurrTabId					=-1;
	m_nSelected						=0;
	m_iMaxArrangeMenuItem	=0;
	m_bCountingUp					=FALSE;
	m_bCountingDown				=FALSE;
	m_bInverted						=FALSE;
	m_bSelectionFromNowhere=FALSE;
	m_bSelectingTreeViewDirectory=FALSE;
	m_bTreeViewRightClick	=FALSE;
	m_bTabBeenDragged			=FALSE;
	m_bSavePreferencesToXMLFile=FALSE;
	m_bListViewRenaming		=FALSE;
	m_bTreeViewRenaming		=FALSE;
	m_bDragging						=FALSE;
	m_bDragCancelled			=FALSE;
	m_bDragAllowed				=FALSE;
	m_pActiveShellBrowser	=NULL;
	g_hwndSearch					=NULL;
	g_hwndOptions					=NULL;
	m_ListViewMButtonItem	=-1;
	m_nDrivesInToolbar		=0;
	m_zDeltaTotal					=0;

	/* Dialog states. */
	m_bAddBookmarkDlgStateSaved=FALSE;
	m_bOrganizeBookmarksDlgStateSaved=FALSE;

	m_bBlockNext=FALSE;

	SetDefaultValues();
	SetAllDefaultColumns();

	InitializeTabMap();

	/* Default folder (i.e. My Computer). */
	GetVirtualFolderParsingPath(CSIDL_DESKTOP,m_DefaultTabDirectoryStatic);
	GetVirtualFolderParsingPath(CSIDL_DRIVES,m_DefaultTabDirectory);

	InitializeMainToolbars();
	InitializeApplicationToolbar();

	InitializeCriticalSection(&g_csDirMonCallback);

	m_pClipboardDataObject=NULL;
	m_iCutTabInternal=0;
	m_hCutTreeViewItem=NULL;

	/* View modes. */
	OSVERSIONINFO VersionInfo;
	ViewMode_t ViewMode;

	VersionInfo.dwOSVersionInfoSize=sizeof(OSVERSIONINFO);

	if (GetVersionEx(&VersionInfo)!=0)
	{
		m_dwMajorVersion = VersionInfo.dwMajorVersion;
		m_dwMinorVersion = VersionInfo.dwMinorVersion;

		if(VersionInfo.dwMajorVersion >= WINDOWS_VISTA_SEVEN_MAJORVERSION)
		{
			ViewMode.uViewMode = VM_EXTRALARGEICONS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_LARGEICONS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_ICONS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_SMALLICONS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_LIST;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_DETAILS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_THUMBNAILS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_TILES;
			m_ViewModes.push_back(ViewMode);
		}
		else
		{
			ViewMode.uViewMode = VM_THUMBNAILS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_TILES;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_ICONS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_SMALLICONS;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_LIST;
			m_ViewModes.push_back(ViewMode);

			ViewMode.uViewMode = VM_DETAILS;
			m_ViewModes.push_back(ViewMode);
		}
	}
}

Explorerplusplus::~Explorerplusplus()
{
	m_pDirMon->Release();
}

void Explorerplusplus::InitializeMainToolbars(void)
{
	m_ToolbarInformation[0].wID			= ID_MAINTOOLBAR;
	m_ToolbarInformation[0].fMask		= RBBIM_ID|RBBIM_CHILD|RBBIM_CHILDSIZE|RBBIM_SIZE|RBBIM_IDEALSIZE|RBBIM_STYLE;
	m_ToolbarInformation[0].fStyle		= RBBS_BREAK|RBBS_USECHEVRON;
	m_ToolbarInformation[0].cx			= 0;
	m_ToolbarInformation[0].cxIdeal		= 0;
	m_ToolbarInformation[0].cxMinChild	= 0;
	m_ToolbarInformation[0].cyIntegral	= 0;
	m_ToolbarInformation[0].cxHeader	= 0;
	m_ToolbarInformation[0].lpText		= NULL;

	m_ToolbarInformation[1].wID			= ID_ADDRESSTOOLBAR;
	m_ToolbarInformation[1].fMask		= RBBIM_ID|RBBIM_CHILD|RBBIM_CHILDSIZE|RBBIM_SIZE|RBBIM_STYLE|RBBIM_TEXT;
	m_ToolbarInformation[1].fStyle		= RBBS_BREAK;
	m_ToolbarInformation[1].cx			= 0;
	m_ToolbarInformation[1].cxIdeal		= 0;
	m_ToolbarInformation[1].cxMinChild	= 0;
	m_ToolbarInformation[1].cyIntegral	= 0;
	m_ToolbarInformation[1].cxHeader	= 0;
	m_ToolbarInformation[1].lpText		= NULL;

	m_ToolbarInformation[2].wID			= ID_BOOKMARKSTOOLBAR;
	m_ToolbarInformation[2].fMask		= RBBIM_ID|RBBIM_CHILD|RBBIM_CHILDSIZE|RBBIM_SIZE|RBBIM_IDEALSIZE|RBBIM_STYLE;
	m_ToolbarInformation[2].fStyle		= RBBS_BREAK|RBBS_USECHEVRON;
	m_ToolbarInformation[2].cx			= 0;
	m_ToolbarInformation[2].cxIdeal		= 0;
	m_ToolbarInformation[2].cxMinChild	= 0;
	m_ToolbarInformation[2].cyIntegral	= 0;
	m_ToolbarInformation[2].cxHeader	= 0;
	m_ToolbarInformation[2].lpText		= NULL;

	m_ToolbarInformation[3].wID			= ID_DRIVESTOOLBAR;
	m_ToolbarInformation[3].fMask		= RBBIM_ID|RBBIM_CHILD|RBBIM_CHILDSIZE|RBBIM_SIZE|RBBIM_IDEALSIZE|RBBIM_STYLE;
	m_ToolbarInformation[3].fStyle		= RBBS_BREAK|RBBS_USECHEVRON;
	m_ToolbarInformation[3].cx			= 0;
	m_ToolbarInformation[3].cxIdeal		= 0;
	m_ToolbarInformation[3].cxMinChild	= 0;
	m_ToolbarInformation[3].cyIntegral	= 0;
	m_ToolbarInformation[3].cxHeader	= 0;
	m_ToolbarInformation[3].lpText		= NULL;

	m_ToolbarInformation[4].wID			= ID_APPLICATIONSTOOLBAR;
	m_ToolbarInformation[4].fMask		= RBBIM_ID|RBBIM_CHILD|RBBIM_CHILDSIZE|RBBIM_SIZE|RBBIM_IDEALSIZE|RBBIM_STYLE;
	m_ToolbarInformation[4].fStyle		= RBBS_BREAK|RBBS_USECHEVRON;
	m_ToolbarInformation[4].cx			= 0;
	m_ToolbarInformation[4].cxIdeal		= 0;
	m_ToolbarInformation[4].cxMinChild	= 0;
	m_ToolbarInformation[4].cyIntegral	= 0;
	m_ToolbarInformation[4].cxHeader	= 0;
	m_ToolbarInformation[4].lpText		= NULL;
}

void Explorerplusplus::SetDefaultValues(void)
{
	/* User options. */
	m_bStickySelection=TRUE;
	m_bUnlockFolders=TRUE;
	m_ReplaceExplorerMode=REPLACEEXPLORER_NONE;
	m_bOneClickActivate=FALSE;
	m_OneClickActivateHoverTime=DEFAULT_LISTVIEW_HOVER_TIME;
	m_DoubleClickTab=0;
	m_MiddleClickTab=0;
	m_DoubleClickBar=0;
	m_MiddleClickBar=0;
	m_bSynchronizeTreeviewUNCPath=FALSE;

	/* Window states. */
	m_bShowFolders						=TRUE;
	m_bShowAddressBar					=TRUE;
	m_bShowMainToolbar				=TRUE;
	m_bShowBookmarksToolbar		=FALSE;
	m_bShowDrivesToolbar			=TRUE;
	m_bShowApplicationToolbar	=FALSE;
	m_bLockToolbars						=TRUE;
	m_TreeViewWidth						=DEFAULT_TREEVIEW_WIDTH;
}

HMENU Explorerplusplus::CreateRebarHistoryMenu(BOOL bBack)
{
	HMENU hSubMenu = NULL;
	std::list<LPITEMIDLIST> lHistory;
	std::list<LPITEMIDLIST>::iterator itr;
	MENUITEMINFO mii;
	TCHAR szDisplayName[MAX_PATH];
	int iBase;
	int i = 0;

	if(bBack)
	{
		m_pActiveShellBrowser->GetBackHistory(&lHistory);

		iBase = ID_REBAR_MENU_BACK_START;
	}
	else
	{
		m_pActiveShellBrowser->GetForwardHistory(&lHistory);

		iBase = ID_REBAR_MENU_FORWARD_START;
	}

	if(lHistory.size() > 0)
	{
		hSubMenu = CreateMenu();

		for(itr = lHistory.begin();itr != lHistory.end();itr++)
		{
			GetDisplayName(*itr,szDisplayName,SHGDN_INFOLDER);

			mii.cbSize		= sizeof(mii);
			mii.fMask		= MIIM_ID|MIIM_STRING;
			mii.wID			= iBase + i + 1;
			mii.dwTypeData	= szDisplayName;
			InsertMenuItem(hSubMenu,i,TRUE,&mii);

			i++;

			CoTaskMemFree(*itr);
		}

		lHistory.clear();

		SetMenuOwnerDraw(hSubMenu);
	}

	return hSubMenu;
}

Explorerplusplus::CLoadSaveRegistry::CLoadSaveRegistry(Explorerplusplus *pContainer)
{
	m_iRefCount = 1;

	m_pContainer = pContainer;
}

Explorerplusplus::CLoadSaveRegistry::~CLoadSaveRegistry()
{

}

/* IUnknown interface members. */
HRESULT __stdcall Explorerplusplus::CLoadSaveRegistry::QueryInterface(REFIID iid, void **ppvObject)
{
	*ppvObject=NULL;
	return E_NOINTERFACE;
}

ULONG __stdcall Explorerplusplus::CLoadSaveRegistry::AddRef(void)
{
	return ++m_iRefCount;
}

ULONG __stdcall Explorerplusplus::CLoadSaveRegistry::Release(void)
{
	m_iRefCount--;
	
	if(m_iRefCount == 0)
	{
		delete this;
		return 0;
	}

	return m_iRefCount;
}
