#include "stdafx.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "++Explorer.h"

extern std::list<std::wstring> g_TabDirs;

DWORD ListViewStyles=WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|WS_CLIPCHILDREN|
										 LVS_ICON|LVS_EDITLABELS|LVS_SHOWSELALWAYS|LVS_SHAREIMAGELISTS|
										 LVS_AUTOARRANGE|WS_TABSTOP|LVS_ALIGNTOP;

UINT TabCtrlStyles=WS_VISIBLE|WS_CHILD|TCS_FOCUSNEVER|TCS_SINGLELINE|
									 TCS_TOOLTIPS|WS_CLIPSIBLINGS|WS_CLIPCHILDREN;

extern LRESULT CALLBACK	ListViewSubclassProcStub(HWND ListView,UINT msg,WPARAM wParam,LPARAM lParam);
extern LRESULT(CALLBACK *DefaultListViewProc)(HWND,UINT,WPARAM,LPARAM);

void Explorerplusplus::InitializeTabMap(void)
{
	for (int i=0; i<MAX_TABS; i++)
		m_bTabsMap[i]=false;
}

void Explorerplusplus::ReleaseTabId(const int iTabId)
{
	m_bTabsMap[iTabId]=false;
}

int Explorerplusplus::GenerateUniqueTabId(void)
{
	for (int i=0; i<MAX_TABS; i++)
	{
		if (!m_bTabsMap[i])
		{
			m_bTabsMap[i]=true;
			return i;
		}
	}
	return -1;
}

HRESULT Explorerplusplus::CreateNewTab(TCHAR *TabDirectory,InitialSettings_t *pSettings,
											BOOL bSwitchToNewTab,int *pTabObjectIndex)
{
	// Expand the path (in the event that it contains embedded environment variables)
	TCHAR szExpandedPath[MAX_PATH];
	BOOL bRet=MyExpandEnvironmentStrings(TabDirectory,szExpandedPath,SIZEOF_ARRAY(szExpandedPath));
	if (!bRet)
	{
		StringCchCopy(szExpandedPath,SIZEOF_ARRAY(szExpandedPath),TabDirectory);
	}

	LPITEMIDLIST pidl;
	if (!SUCCEEDED(GetIdlFromParsingName(szExpandedPath,&pidl)))
		return E_FAIL;

	HRESULT hr=CreateNewTab(pidl,pSettings,bSwitchToNewTab,pTabObjectIndex);
	CoTaskMemFree(pidl);
	return hr;
}

HRESULT Explorerplusplus::CreateNewTab(LPITEMIDLIST pidlDirectory,InitialSettings_t *pSettings,
											BOOL bSwitchToNewTab,int *pTabObjectIndex)
{
	if (!CheckIdl(pidlDirectory) || !IsIdlDirectory(pidlDirectory))
		return E_FAIL;

	int iNewTabNum=TabCtrl_GetItemCount(m_hTabCtrl);
	int iTabId=GenerateUniqueTabId();
	if (iTabId==-1)
		return E_FAIL;

	m_hListView[iTabId]=CreateListView(m_hContainer,ListViewStyles);
	if (!m_hListView[iTabId])
		return E_FAIL;

	NListView::ActivateOneClickSelect(m_hListView[iTabId],m_bOneClickActivate,m_OneClickActivateHoverTime);
	SetListViewInitialPosition(m_hListView[iTabId]);

	// If no explicit settings are specified, use the global ones
	InitialSettings_t is;
	if (!pSettings)
	{
		// These settings are program-wide
		is.bSortAscending			 =TRUE;
		is.bAutoArrange				 =true;
		is.SortMode						 =FSM_NAME;
		is.ViewMode						 =VM_DETAILS;
		is.bApplyFilter				 =FALSE;
		is.bFilterCaseSensitive=false;
		is.bFilterUseRegex		 =false;
		is.bFilterUseStarFilenamePattern=true;
		StringCchCopy(is.szFilterPattern,SIZEOF_ARRAY(is.szFilterPattern),EMPTY_STRING);

		is.pControlPanelColumnList			=&m_ControlPanelColumnList;
		is.pMyComputerColumnList				=&m_MyComputerColumnList;
		is.pMyNetworkPlacesColumnList		=&m_MyNetworkPlacesColumnList;
		is.pNetworkConnectionsColumnList=&m_NetworkConnectionsColumnList;
		is.pPrintersColumnList					=&m_PrintersColumnList;
		is.pRealFolderColumnList				=&m_RealFolderColumnList;

		pSettings=&is;
	}

	m_pShellBrowser[iTabId]=CShellBrowser::CreateNew(m_hContainer,m_hListView[iTabId],pSettings,m_hIconThread);

	if(pSettings->bApplyFilter)
		NListView::SetBackgroundImage(m_hListView[iTabId],IDB_FILTERINGAPPLIED);

	ListViewInfo_t *plvi=(ListViewInfo_t *)malloc(sizeof(ListViewInfo_t));
	plvi->pContainer=this;
	plvi->iObjectIndex=iTabId;
	SetWindowLongPtr(m_hListView[iTabId],GWLP_USERDATA,(LONG_PTR)plvi);

	/* Subclass the window. */
	DefaultListViewProc=(WNDPROC)SetWindowLongPtr(m_hListView[iTabId],GWLP_WNDPROC,(LONG_PTR)ListViewSubclassProcStub);

	m_pShellBrowser[iTabId]->m_ID=iTabId;
	m_pShellBrowser[iTabId]->SetResourceModule(g_hLanguageModule);

	/* Browse folder sends a message back to the main window, which
	attempts to contact the new tab (needs to be created before browsing the folder). */
	InsertNewTab(pidlDirectory,iNewTabNum,iTabId);
	if (bSwitchToNewTab)
		SelectTab(iNewTabNum,false);

	UINT uFlags=SBSP_ABSOLUTE;
	HRESULT hr=m_pShellBrowser[iTabId]->BrowseFolder(pidlDirectory,uFlags);
	if (hr!=S_OK)
		return E_FAIL;

	if (bSwitchToNewTab)
	{
		m_pShellBrowser[iTabId]->QueryCurrentDirectory(MAX_PATH,m_CurrentDirectory);
		UpdateArrangeMenuItems();
		UpdateWindowStates();
	}

	if (pTabObjectIndex)
		*pTabObjectIndex=iTabId;

	return S_OK;
}

void Explorerplusplus::SelectTab(const int iTabNum, const bool bUpdateState)
{
	if (m_iCurrTabId>=0)
	{
		ShowWindow(m_hActiveListView,SW_HIDE);		// Hide old listview
		m_TabIdHistory.remove(m_iCurrTabId);			// Bring previous selected tab id to the
		m_TabIdHistory.push_front(m_iCurrTabId);	// front of the list
	}
	// Select new tab
	m_iCurrTabNum=iTabNum;
	TabCtrl_SetCurSel(m_hTabCtrl,m_iCurrTabNum);
	TCITEM tcItem;
	tcItem.mask=TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,m_iCurrTabNum,&tcItem);
	m_iCurrTabId=(int)tcItem.lParam;
	m_hActiveListView=m_hListView[m_iCurrTabId];
	m_pActiveShellBrowser=m_pShellBrowser[m_iCurrTabId];
	m_nSelected=m_pActiveShellBrowser->m_NumFilesSelected+m_pActiveShellBrowser->m_NumFoldersSelected;

	if (bUpdateState)
	{
		m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(m_CurrentDirectory),m_CurrentDirectory);
		SetCurrentDirectory(m_CurrentDirectory);
		UpdateArrangeMenuItems();
		UpdateWindowStates();
	}

	ShowWindow(m_hActiveListView,SW_SHOW);		// Show the new listview
	SetFocus(m_hActiveListView);
}

void Explorerplusplus::RefreshAllTabs(void)
{
	int NumTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	for (int i=0; i<NumTabs; i++)
	{
		TCITEM tcItem;
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
		RefreshTab((int)tcItem.lParam);
	}
}

void Explorerplusplus::SelectAdjacentTab(const bool bNextTab)
{
	int nTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	if (bNextTab)
	{ // Forward
		m_iCurrTabNum++;
		if (m_iCurrTabNum>=nTabs)
			m_iCurrTabNum=0;
	}
	else
	{ // Back
		m_iCurrTabNum--;
		if (m_iCurrTabNum<0)
			m_iCurrTabNum=nTabs-1;
	}
	SelectTab(m_iCurrTabNum,true);
}

void Explorerplusplus::CloseTab(const int TabNum)
{
	int nTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	if (nTabs==1)
		return;

	TCITEM tcItem;
	tcItem.mask=TCIF_IMAGE|TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,TabNum,&tcItem);
	int iRemoveImage=tcItem.iImage;
	int iTabId=(int)tcItem.lParam;

	// Closed tab stack history
	ClosedTabInfo_t closedTabInfo;
	m_pShellBrowser[iTabId]->QueryCurrentDirectory(MAX_PATH,closedTabInfo.szDirectory);
	m_ClosedTabs.push(closedTabInfo);
	lEnableMenuItem(m_hTabRightClickMenu,IDM_TAB_REOPENTAB,TRUE);

	m_pDirMon->StopDirectoryMonitor(m_pShellBrowser[iTabId]->GetDirMonitorId());
	m_pShellBrowser[iTabId]->SetTerminationStatus();
	DestroyWindow(m_hListView[iTabId]);
	m_pShellBrowser[iTabId]->Release();
	m_pShellBrowser[iTabId]=NULL;

	TabCtrl_DeleteItem(m_hTabCtrl,TabNum);
	TabCtrl_RemoveImage(m_hTabCtrl,iRemoveImage);	
	nTabs--;

	EnterCriticalSection(&g_csDirMonCallback);
	ReleaseTabId(iTabId);
	LeaveCriticalSection(&g_csDirMonCallback);

	// Remove the tab being closed from history list, if present
	m_TabIdHistory.remove(iTabId);		
	if (TabNum==m_iCurrTabNum)
	{
		// Active tab being close
		int iPrevTabNum=0;
		if (m_TabIdHistory.size()>=1)
		{
			int iPrevTabId=m_TabIdHistory.front();
			m_TabIdHistory.pop_front();

			for (int i=0; i<nTabs; i++)
			{
				tcItem.mask=TCIF_PARAM;
				TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
				if ((int)tcItem.lParam==iPrevTabId)
				{
					iPrevTabNum=i;
					break;
				}
			}
		}
		m_iCurrTabId=-1;  // Invalidate current tab id before calling "SelectTab"
		SelectTab(iPrevTabNum,true);
	}
	return;
}

void Explorerplusplus::RefreshTab(int iTabId)
{
	LPITEMIDLIST pidlDirectory = NULL;
	HRESULT hr;

	pidlDirectory = m_pShellBrowser[iTabId]->QueryCurrentDirectoryIdl();

	hr = m_pShellBrowser[iTabId]->BrowseFolder(pidlDirectory,
		SBSP_SAMEBROWSER|SBSP_ABSOLUTE|SBSP_WRITENOHISTORY);

	if(SUCCEEDED(hr))
		OnDirChanged(iTabId);

	CoTaskMemFree(pidlDirectory);
}

void Explorerplusplus::RefreshCurrentTab()
{
	RefreshTab(m_iCurrTabId);
}

LRESULT CALLBACK TabSubclassProcStub(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer = (Explorerplusplus *)dwRefData;

	return pContainer->TabSubclassProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TabSubclassProc(HWND hTab,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch(msg)
	{
		case WM_INITMENU:
			SendMessage(m_hContainer,WM_INITMENU,wParam,lParam);
			break;

		case WM_MENUSELECT:
			SendMessage(m_hContainer,WM_MENUSELECT,wParam,lParam);
			break;

		case WM_MEASUREITEM:
			SendMessage(m_hContainer,WM_MEASUREITEM,wParam,lParam);
			break;

		case WM_DRAWITEM:
			SendMessage(m_hContainer,WM_DRAWITEM,wParam,lParam);
			break;

		case WM_LBUTTONDOWN:
			OnTabCtrlLButtonDown(wParam,lParam);
			break;

		case WM_LBUTTONUP:
			OnTabCtrlLButtonUp();
			break;

		case WM_MOUSEMOVE:
			OnTabCtrlMouseMove(wParam,lParam);
			break;

		case WM_MBUTTONUP:
			OnTabMClick(wParam,lParam);
			break;

		case WM_RBUTTONUP:
			OnTabCtrlRButtonUp(wParam,lParam);
			break;

		case WM_CAPTURECHANGED:
			{
				if((HWND)lParam != hTab)
					ReleaseCapture();

				m_bTabBeenDragged = FALSE;
			}
			break;

		case WM_LBUTTONDBLCLK:
			{
				TCHITTESTINFO	htInfo;
				htInfo.pt.x=LOWORD(lParam);
				htInfo.pt.y=HIWORD(lParam);
				int iTabHit=TabCtrl_HitTest(m_hTabCtrl,&htInfo);
				if (iTabHit!=-1)
				{
					ProcessTabCommand(m_DoubleClickTab,iTabHit);
				}
			}
			break;
	}

	return DefSubclassProc(hTab,msg,wParam,lParam);
}

void Explorerplusplus::OnTabCtrlLButtonDown(WPARAM wParam,LPARAM lParam)
{
	TCHITTESTINFO info;
	int ItemNum;

	/* The cursor position will be tested to see if
	there is a tab beneath it. */
	info.pt.x	= LOWORD(lParam);
	info.pt.y	= HIWORD(lParam);

	ItemNum = TabCtrl_HitTest(m_hTabCtrl,&info);

	if(info.flags != TCHT_NOWHERE)
	{
		/* Save the bounds of the dragged tab. */
		TabCtrl_GetItemRect(m_hTabCtrl,ItemNum,&m_rcDraggedTab);

		/* Capture mouse movement exclusively until
		the mouse button is released. */
		SetCapture(m_hTabCtrl);

		m_bTabBeenDragged = TRUE;
	}
}

void Explorerplusplus::OnTabCtrlLButtonUp(void)
{
	if(GetCapture() == m_hTabCtrl)
		ReleaseCapture();

	m_bTabBeenDragged = FALSE;
}

void Explorerplusplus::OnTabCtrlMouseMove(WPARAM wParam,LPARAM lParam)
{
	/* Is a tab currently been dragged? */
	if(m_bTabBeenDragged)
	{
		TCHITTESTINFO HitTestInfo;
		POINT MousePos;
		int iSwap;
		int iSelected;

		/* Dragged tab. */
		iSelected = TabCtrl_GetCurFocus(m_hTabCtrl);

		MousePos.x	= LOWORD(lParam);
		MousePos.y	= HIWORD(lParam);

		HitTestInfo.pt		= MousePos;

		iSwap = TabCtrl_HitTest(m_hTabCtrl,&HitTestInfo);

		/* Check:
		- If the cursor is over an item.
		- If the cursor is not over the dragged item itself.
		- If the cursor has passed to the left of the dragged tab, or
		- If the cursor has passed to the right of the dragged tab. */
		if(HitTestInfo.flags != TCHT_NOWHERE &&
			iSwap != iSelected &&
			(MousePos.x < m_rcDraggedTab.left ||
			MousePos.x > m_rcDraggedTab.right))
		{
			RECT rcSwap;

			TabCtrl_GetItemRect(m_hTabCtrl,iSwap,&rcSwap);

			/* These values need to be adjusted, since
			tabs are adjusted whenever the dragged tab
			passes a boundary, not when the cursor is
			released. */
			if(MousePos.x > m_rcDraggedTab.right)
			{
				/* Cursor has gone past the right edge of
				the dragged tab. */
				m_rcDraggedTab.left		= m_rcDraggedTab.right;
				m_rcDraggedTab.right	= rcSwap.right;
			}
			else
			{
				/* Cursor has gone past the left edge of
				the dragged tab. */
				m_rcDraggedTab.right	= m_rcDraggedTab.left;
				m_rcDraggedTab.left		= rcSwap.left;
			}

			// Swap the dragged tab with the tab the cursor finished up on
			TabCtrl_SwapItems(m_hTabCtrl,iSelected,iSwap);

			/* The index of the selected tab has now changed
			(but the actual tab/browser selected remains the
			same). */
			m_iCurrTabNum = iSwap;
			TabCtrl_SetCurFocus(m_hTabCtrl,iSwap);
		}
	}
}

void Explorerplusplus::OnTabCtrlRButtonUp(WPARAM wParam,LPARAM lParam)
{
	TCHITTESTINFO tcHitTest;
	POINT ptCursor;
	int iTabHit;

	ptCursor.x	= LOWORD(lParam);
	ptCursor.y	= HIWORD(lParam);

	tcHitTest.pt = ptCursor;

	iTabHit = TabCtrl_HitTest(m_hTabCtrl,&tcHitTest);

	if(tcHitTest.flags != TCHT_NOWHERE)
	{
		UINT Command;

		ClientToScreen(m_hTabCtrl,&ptCursor);

		m_iTabMenuItem = iTabHit;

		if (m_ClosedTabs.size() == 0)
			lEnableMenuItem(m_hTabRightClickMenu,IDM_TAB_REOPENTAB,FALSE);

		Command = TrackPopupMenu(m_hTabRightClickMenu,
						TPM_LEFTALIGN | TPM_RIGHTBUTTON | TPM_VERTICAL | TPM_RETURNCMD,
						ptCursor.x,ptCursor.y,0,m_hTabCtrl,NULL);

		ProcessTabCommand(Command,iTabHit);
	}
}

void Explorerplusplus::ProcessTabCommand(UINT uMenuID,int iTabHit)
{
	switch(uMenuID)
	{
		case IDM_TAB_NEWTAB:
			CreateNewTab();
			break;

		case IDM_TAB_DUPLICATETAB:
			OnDuplicateTab(iTabHit);
			break;

		case IDM_TAB_REOPENTAB:
			ReopenClosedTab();
			break;

		case IDM_TAB_DUPLICATETONEWWINDOW:
			DuplicateTabToNewWindow(iTabHit);
			break;

		case IDM_TAB_MOVETONEWWINDOW:
			MoveTabToNewWindow(iTabHit);
			break;

		case IDM_TAB_OPENPARENTINNEWTAB:
			OpenParentInNewTab(iTabHit);
			break;

		case IDM_TAB_REFRESH:
			OnRefreshTab(iTabHit);
			break;

		case IDM_TAB_REFRESHALL:
			RefreshAllTabs();
			break;

		case IDM_TAB_CLOSETAB:
			CloseTab(iTabHit);
			break;

		default:
			/* Send the resulting command back to the main window for processing. */
			SendMessage(m_hContainer,WM_COMMAND,MAKEWPARAM(uMenuID,iTabHit),0);
			break;
	}
}

void Explorerplusplus::InitializeTabs(void)
{
	HIMAGELIST	himlSmall;
	TCHAR		szTabCloseTip[64];
	HRESULT		hr;

	// The tab backing will hold the tab window
	CreateTabBacking();

	m_hTabCtrl=CreateWindowEx(0,WC_TABCONTROL,EMPTY_STRING,TabCtrlStyles,0,0,0,0,m_hTabBacking,NULL,GetModuleHandle(0),NULL);
	HFONT hFont=CreateFont(15,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
												 PROOF_QUALITY,FF_DONTCARE,NULL);
	SendMessage(m_hTabCtrl,WM_SETFONT,(WPARAM)hFont,(LPARAM)MAKELPARAM(TRUE,0));

	himlSmall = ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,100);
	AddDefaultTabIcons(himlSmall);
	TabCtrl_SetImageList(m_hTabCtrl,himlSmall);

	/* Initialize the drag source helper, and use it to initialize the drop target helper. */
	hr = CoCreateInstance(CLSID_DragDropHelper,NULL,CLSCTX_INPROC_SERVER,
	IID_IDragSourceHelper,(LPVOID *)&m_pDragSourceHelper);

	if(SUCCEEDED(hr))
	{
		hr = m_pDragSourceHelper->QueryInterface(IID_IDropTargetHelper,(LPVOID *)&m_pDropTargetHelper);

		if(SUCCEEDED(hr))
		{
			/* Indicate that the tab control supports the dropping of items. */
			RegisterDragDrop(m_hTabCtrl,this);
		}
	}

	/* Subclass the tab control. */
	SetWindowSubclass(m_hTabCtrl,TabSubclassProcStub,0,(DWORD_PTR)this);

	/* Create the toolbar that will appear on the tab control.
	Only contains the close buton used to close tabs. */
	LoadString(g_hLanguageModule,IDS_TAB_CLOSE_TIP,
		szTabCloseTip,SIZEOF_ARRAY(szTabCloseTip));
}

void Explorerplusplus::AddDefaultTabIcons(HIMAGELIST himlTab)
{
	HIMAGELIST himlTemp;
	HBITMAP hBitmap;
	ICONINFO IconInfo;

	himlTemp = ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);

	hBitmap = LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));

	ImageList_Add(himlTemp,hBitmap,NULL);
	GetIconInfo(ImageList_GetIcon(himlTemp,SHELLIMAGES_LOCK,
		ILD_TRANSPARENT),&IconInfo);
	ImageList_Add(himlTab,IconInfo.hbmColor,IconInfo.hbmMask);

	DeleteObject(IconInfo.hbmColor);
	DeleteObject(IconInfo.hbmMask);
	ImageList_Destroy(himlTemp);
}

void Explorerplusplus::InsertNewTab(LPITEMIDLIST pidlDirectory,int iNewTabIndex,int iTabId)
{
	TCHAR szTabName[MAX_PATH], szExpandedTabText[MAX_PATH];
	
	GetDisplayName(pidlDirectory,szTabName,SHGDN_INFOLDER);
	ReplaceCharacterWithString(szTabName,szExpandedTabText,SIZEOF_ARRAY(szExpandedTabText),'&',_T("&&"));

	TCITEM tcItem;
	tcItem.mask   =TCIF_TEXT|TCIF_PARAM;
	tcItem.pszText=szExpandedTabText;
	tcItem.lParam =iTabId;
	SendMessage(m_hTabCtrl,TCM_INSERTITEM,(WPARAM)iNewTabIndex,(LPARAM)&tcItem);

	SetTabIcon(iNewTabIndex,iTabId,pidlDirectory);
}

void Explorerplusplus::OnDuplicateTab(const int iTab)
{
	TCITEM tcItem;

	tcItem.mask = TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);

	DuplicateTab((int)tcItem.lParam);
}

void Explorerplusplus::OnRefreshTab(const int iTab)
{
	TCITEM tcItem;
	tcItem.mask = TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);
				
	RefreshTab(static_cast<int>(tcItem.lParam));
}

BOOL Explorerplusplus::OnMouseWheel(MousewheelSource_t MousewheelSource,WPARAM wParam,LPARAM lParam)
{
	short zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
	m_zDeltaTotal += zDelta;

	DWORD dwCursorPos = GetMessagePos();
	POINTS pts = MAKEPOINTS(dwCursorPos);

	POINT pt;
	pt.x = pts.x;
	pt.y = pts.y;

	HWND hwnd = WindowFromPoint(pt);

	BOOL bMessageHandled = FALSE;

	/* Normally, mouse wheel messages will be sent to the window with focus. We want to be able to
	scroll windows even if they do not have focus, so we'll capture the mouse wheel message and
	and forward it to the window currently underneath the mouse. */
	if (hwnd == m_hActiveListView)
	{
		if (wParam & MK_CONTROL)
		{
			for (int i=0; i<abs(m_zDeltaTotal/WHEEL_DELTA); i++)
			{
				CycleViewState((m_zDeltaTotal>0));
			}
		}
		else if (wParam & MK_SHIFT)
		{
			if (m_zDeltaTotal<0)
			{
				for(int i = 0;i < abs(m_zDeltaTotal / WHEEL_DELTA);i++)
				{
					OnBrowseBack();
				}
			}
			else
			{
				for(int i = 0;i < abs(m_zDeltaTotal / WHEEL_DELTA);i++)
				{
					OnBrowseForward();
				}
			}
		}
		else if(GetKeyState(VK_MENU) & 0x80)
		{
			m_pMyTreeView->SelectItemRelativePos(-zDelta / WHEEL_DELTA);
			bMessageHandled = TRUE;
		}
		else
		{
			if(MousewheelSource != MOUSEWHEEL_SOURCE_LISTVIEW)
			{
				bMessageHandled = TRUE;
				SendMessage(m_hActiveListView,WM_MOUSEWHEEL,wParam,lParam);
			}
		}
	}
	else if(hwnd == m_hTreeView)
	{
		if(GetKeyState(VK_MENU) & 0x80)
		{
			m_pMyTreeView->SelectItemRelativePos(-zDelta / WHEEL_DELTA);
			bMessageHandled = TRUE;
		}
		else if(MousewheelSource != MOUSEWHEEL_SOURCE_TREEVIEW)
		{
			bMessageHandled = TRUE;
			SendMessage(m_hTreeView,WM_MOUSEWHEEL,wParam,lParam);
		}
	}
	else if(hwnd == m_hTabCtrl)
	{
		bMessageHandled = TRUE;

		// Mouse wheel on tab control
		if (GetKeyState(VK_CONTROL) & 0x80)
		{
			// If CTRL is pressed, switch to next/previous tab
			if (zDelta<0)
				SelectAdjacentTab(true);
			else
				SelectAdjacentTab(false);
		}
		else
		{
			HWND hUpDown = FindWindowEx(m_hTabCtrl,NULL,UPDOWN_CLASS,NULL);

			if(hUpDown != NULL)
			{
				BOOL bSuccess;
				int iPos = static_cast<int>(SendMessage(hUpDown,UDM_GETPOS32,0,reinterpret_cast<LPARAM>(&bSuccess)));

				if(bSuccess)
				{
					int iScrollPos = iPos;
					int iLow;
					int iHigh;

					/* To avoid any error with scrolling, refresh the updown control range.
					This is necessary because at startup, the high value is not set until
					we do something (i.e. clicking, refreshing, changing directory...) since the
					call to "FindWindowEx(m_hTabCtrl,NULL,UPDOWN_CLASS,NULL);" in 
					"HandleTabCtrlRange" return a NULL handle. */
					HandleTabCtrlRange();

					SendMessage(hUpDown,UDM_GETRANGE32,reinterpret_cast<WPARAM>(&iLow),reinterpret_cast<LPARAM>(&iHigh));

					if(m_zDeltaTotal < 0)
					{
						if(iScrollPos < iHigh)
						{
							iScrollPos++;
						}
					}
					else
					{
						if(iScrollPos > iLow)
						{
							iScrollPos--;
						}
					}

					SendMessage(m_hTabCtrl,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,iScrollPos),NULL);
				}
			}
		}
	}

	if(abs(m_zDeltaTotal) >= WHEEL_DELTA)
	{
		m_zDeltaTotal = m_zDeltaTotal % WHEEL_DELTA;
	}

	return bMessageHandled;
}

void Explorerplusplus::DuplicateTab(int iTabInternal)
{
	TCHAR szTabDirectory[MAX_PATH];

	m_pShellBrowser[iTabInternal]->QueryCurrentDirectory(SIZEOF_ARRAY(szTabDirectory),
		szTabDirectory);

	BrowseFolder(szTabDirectory,SBSP_ABSOLUTE,TRUE,FALSE,FALSE);
}

void Explorerplusplus::OpenParentInNewTab(const int iTab)
{
	TCITEM tcItem;
	tcItem.mask = TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);

	LPITEMIDLIST pidlCurrent = m_pShellBrowser[static_cast<int>(tcItem.lParam)]->QueryCurrentDirectoryIdl();

	LPITEMIDLIST pidlParent = NULL;
	HRESULT hr = GetVirtualParentPath(pidlCurrent,&pidlParent);

	if(SUCCEEDED(hr))
	{
		BrowseFolder(pidlParent,SBSP_ABSOLUTE,TRUE,TRUE,FALSE);
		CoTaskMemFree(pidlParent);
	}

	CoTaskMemFree(pidlCurrent);
}

void Explorerplusplus::ReopenClosedTab(void)
{
	if (m_ClosedTabs.size()>0)
	{
		ClosedTabInfo_t closedTab=m_ClosedTabs.top();
		m_ClosedTabs.pop();
		BrowseFolder(closedTab.szDirectory,SBSP_ABSOLUTE,TRUE,TRUE,FALSE);
	}
	if (m_ClosedTabs.size()==0)
		lEnableMenuItem(m_hTabRightClickMenu,IDM_TAB_REOPENTAB,FALSE);
}

void Explorerplusplus::CreateNewTab(void)
{
	HRESULT hr=BrowseFolder(m_DefaultTabDirectory,SBSP_ABSOLUTE,TRUE,TRUE,FALSE);
	if (FAILED(hr))
		BrowseFolder(m_DefaultTabDirectoryStatic,SBSP_ABSOLUTE,TRUE,TRUE,FALSE);
}

void Explorerplusplus::DuplicateTabToNewWindow(const int iTab)
{
	TCITEM tcItem;

	tcItem.mask = TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);

	LPITEMIDLIST pidlDirectory = m_pShellBrowser[(int)tcItem.lParam]->QueryCurrentDirectoryIdl();
	BrowseFolder(pidlDirectory,SBSP_ABSOLUTE,TRUE,TRUE,TRUE);
}

void Explorerplusplus::MoveTabToNewWindow(const int iTab)
{
	TCITEM tcItem;
				
	tcItem.mask = TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);

	LPITEMIDLIST pidlDirectory = m_pShellBrowser[(int)tcItem.lParam]->QueryCurrentDirectoryIdl();
	BrowseFolder(pidlDirectory,SBSP_ABSOLUTE,TRUE,TRUE,TRUE);

	CloseTab(iTab);
}

HRESULT Explorerplusplus::RestoreTabs(ILoadSave *pLoadSave)
{
	HRESULT hr;
	int	nTabsCreated=0;
	if (!g_TabDirs.empty())
	{
		for each (auto strDirectory in g_TabDirs)
		{
			TCHAR	szDirectory[MAX_PATH];
			StringCchCopy(szDirectory,SIZEOF_ARRAY(szDirectory),strDirectory.c_str());

			if (lstrcmp(strDirectory.c_str(),_T(".."))==0)
			{
				// Get the parent of the current directory, and browse to it
				GetCurrentDirectory(SIZEOF_ARRAY(szDirectory),szDirectory);
				PathRemoveFileSpec(szDirectory);
			}
			else if (lstrcmp(strDirectory.c_str(),_T("."))==0)
			{
				GetCurrentDirectory(SIZEOF_ARRAY(szDirectory),szDirectory);
			}

			hr=CreateNewTab(szDirectory,NULL,TRUE,NULL);
			if (hr==S_OK)
				nTabsCreated++;
		}
	}
	else
	{
		nTabsCreated=pLoadSave->LoadPreviousTabs();
	}

	if (nTabsCreated==0)
	{
		hr=CreateNewTab(m_DefaultTabDirectory,NULL,TRUE,NULL);
		if (FAILED(hr))
			hr=CreateNewTab(m_DefaultTabDirectoryStatic,NULL,TRUE,NULL);
		if (hr==S_OK)
			nTabsCreated++;
		else
			return E_FAIL;
	}

	/* Tabs created on startup will NOT have any automatic updates. The only thing that
	needs to be done is to monitor each directory. The tab that is finally switched
	to will have an associated update of window states. */
	for (int i=0; i< nTabsCreated; i++)
	{
		TC_ITEM tcItem;
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
		HandleDirectoryMonitoring((int)tcItem.lParam);
	}

	// m_iLastSelectedTab is the tab that was selected when the	program was last closed
	if (m_iLastSelectedTab<0 || m_iLastSelectedTab>=TabCtrl_GetItemCount(m_hTabCtrl))
		m_iLastSelectedTab=0;

	SelectTab(m_iLastSelectedTab,true);
	return S_OK;
}

