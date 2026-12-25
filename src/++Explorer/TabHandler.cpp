#include "stdafx.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "++Explorer.h"

#define DEFAULT_LISTVIEW_HOVER_TIME		150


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

HRESULT Explorerplusplus::CreateNewTab(TCHAR *TabDirectory,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex)
{
	TCHAR szExpandedPath[MAX_PATH];
	if (lstrcmp(TabDirectory,EMPTY_STRING)!=0)
	{
		// Expand the path (in the event that it contains embedded environment variables)
		if (!MyExpandEnvironmentStrings(TabDirectory,szExpandedPath,SIZEOF_ARRAY(szExpandedPath)))
			StringCchCopy(szExpandedPath,SIZEOF_ARRAY(szExpandedPath),TabDirectory);
	}
	else
		GetVirtualFolderParsingPath(CSIDL_DESKTOP,szExpandedPath);	// Browse to desktop

	LPITEMIDLIST pidl;
	if (!SUCCEEDED(GetIdlFromParsingName(szExpandedPath,&pidl)))
		return E_FAIL;
	HRESULT hr=CreateNewTab(pidl,pSettings,bSwitchToNewTab,pTabObjectIndex);
	CoTaskMemFree(pidl);
	return hr;
}

HRESULT Explorerplusplus::CreateNewTab(LPITEMIDLIST pidlDirectory,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex)
{
	if (!CheckIdl(pidlDirectory) || !IsIdlDirectory(pidlDirectory))
		return E_FAIL;

	return CreateTab(pidlDirectory,NULL,pSettings,bSwitchToNewTab,pTabObjectIndex);
}

HRESULT Explorerplusplus::CreateLocationTab(const HistoryEntry_t &Place,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex)
{
	/* Checked first, so that no empty tab is left behind if the device is gone. */
	if (!QueryDeviceFolder(m_PhoneDriver.GetProvider(),Place.Location,NULL,NULL))
		return E_FAIL;

	return CreateTab(NULL,&Place,pSettings,bSwitchToNewTab,pTabObjectIndex);
}

HRESULT Explorerplusplus::CreateTab(LPITEMIDLIST pidlDirectory,const HistoryEntry_t *pPlace,InitialSettings_t *pSettings,
	BOOL bSwitchToNewTab,int *pTabObjectIndex)
{
	int iNewTabNum=TabCtrl_GetItemCount(m_hTabCtrl);
	int iTabId=GenerateUniqueTabId();
	if (iTabId==-1)
		return E_FAIL;

	m_hListView[iTabId]=CreateListView(m_hContainer,ListViewStyles);
	if (!m_hListView[iTabId])
		return E_FAIL;

	// One click activate + hover time
	DWORD dwExtendedStyle=ListView_GetExtendedListViewStyle(m_hListView[iTabId]);
	dwExtendedStyle|=LVS_EX_TRACKSELECT|LVS_EX_ONECLICKACTIVATE|LVS_EX_UNDERLINEHOT;
	ListView_SetExtendedListViewStyle(m_hListView[iTabId],dwExtendedStyle);
	ListView_SetHoverTime(m_hListView[iTabId],DEFAULT_LISTVIEW_HOVER_TIME);
	
	SetListViewInitialPosition(m_hListView[iTabId]);

	// If no explicit settings are specified, use the global ones
	InitialSettings_t is;
	if (!pSettings)
	{
		pSettings=&is;
		is.bSortAscending=TRUE;
		is.SortMode=CM_NAME;
		is.ThumbnailSize=128;
		is.ViewMode=VM_DETAILS;
		is.bApplyFilter=false;
		is.bFilterCaseSensitive=false;
		is.bFilterUseRegex=false;
		is.bFilterUseStarPattern=true;
		StringCchCopy(is.szFilterPattern,SIZEOF_ARRAY(is.szFilterPattern),EMPTY_STRING);
		is.RealFolderColumnList=m_RealFolderColumnList;
		is.MyComputerColumnList=m_MyComputerColumnList;
		is.PrintersColumnList=m_PrintersColumnList;
		is.OthersColumnList=m_OthersColumnList;
	}

	m_pShellBrowser[iTabId]=new CShellBrowser(m_hContainer,m_hListView[iTabId],pSettings,m_hIconThread);
	m_pShellBrowser[iTabId]->SetDeviceProvider(m_PhoneDriver.GetProvider());

	if (pSettings->bApplyFilter)
		ListView_SetBkColor(m_hListView[iTabId],RGB(0,255,0));

	ListViewInfo_t *plvi=(ListViewInfo_t *)malloc(sizeof(ListViewInfo_t));
	plvi->pContainer=this;
	plvi->iObjectIndex=iTabId;
	SetWindowLongPtr(m_hListView[iTabId],GWLP_USERDATA,(LONG_PTR)plvi);

	/* Subclass the window. */
	DefaultListViewProc=(WNDPROC)SetWindowLongPtr(m_hListView[iTabId],GWLP_WNDPROC,(LONG_PTR)ListViewSubclassProcStub);

	m_pShellBrowser[iTabId]->m_ID=iTabId;
	m_pShellBrowser[iTabId]->m_hResourceModule=g_hLanguageModule;

	/* Browse folder sends a message back to the main window, which
	attempts to contact the new tab (needs to be created before browsing the folder). */
	InsertNewTab(pidlDirectory,iNewTabNum,iTabId);
	if (bSwitchToNewTab)
		SelectTab(iNewTabNum,false);

	UINT uFlags=SBSP_ABSOLUTE;
	HRESULT hr=pPlace ? m_pShellBrowser[iTabId]->BrowsePlace(*pPlace,uFlags) : m_pShellBrowser[iTabId]->BrowseFolder(pidlDirectory,uFlags);
	if (hr!=S_OK)
		return E_FAIL;

	/* A folder of a device driver only gives the tab its name and icon once it is open. */
	if (m_pShellBrowser[iTabId]->IsLocationFolder())
	{
		HandleTabText(iNewTabNum,iTabId);
		SetTabIcon(iNewTabNum,iTabId,NULL);
	}

	if (bSwitchToNewTab)
	{
		m_pShellBrowser[iTabId]->QueryCurrentDirectory(MAX_PATH,m_CurrentDirectory);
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
	closedTabInfo.pPlace=m_pShellBrowser[iTabId]->QueryCurrentPlace();
	m_ClosedTabs.push(closedTabInfo);
	SetMenuItem_Enable(m_hTabRightClickMenu,IDM_TAB_REOPENTAB,TRUE);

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
	HRESULT hr=m_pShellBrowser[iTabId]->Refresh();
	if (SUCCEEDED(hr))
		OnDirChanged(iTabId);
}

LRESULT CALLBACK TabSubclassProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus*)dwRefData;
	return pContainer->TabSubclassProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TabSubclassProc(HWND hTab,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch (msg)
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
				if ((HWND)lParam!=hTab)
					ReleaseCapture();

				m_bTabBeenDragged=FALSE;
			}
			break;

		case WM_LBUTTONDBLCLK:
			{
				TCHITTESTINFO	htInfo;
				htInfo.pt.x=LOWORD(lParam);
				htInfo.pt.y=HIWORD(lParam);
				int iTabHit=TabCtrl_HitTest(m_hTabCtrl,&htInfo);
				if (iTabHit!=-1)
					ProcessTabCommand(IDM_TAB_DUPLICATETAB,iTabHit);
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
	info.pt.x=LOWORD(lParam);
	info.pt.y=HIWORD(lParam);

	ItemNum=TabCtrl_HitTest(m_hTabCtrl,&info);

	if (info.flags!=TCHT_NOWHERE)
	{
		/* Save the bounds of the dragged tab. */
		TabCtrl_GetItemRect(m_hTabCtrl,ItemNum,&m_rcDraggedTab);

		/* Capture mouse movement exclusively until
		the mouse button is released. */
		SetCapture(m_hTabCtrl);

		m_bTabBeenDragged=TRUE;
	}
}

void Explorerplusplus::OnTabCtrlLButtonUp(void)
{
	if (GetCapture()==m_hTabCtrl)
		ReleaseCapture();

	m_bTabBeenDragged=FALSE;
}

void Explorerplusplus::OnTabCtrlMouseMove(WPARAM wParam,LPARAM lParam)
{
	/* Is a tab currently been dragged? */
	if (m_bTabBeenDragged)
	{
		TCHITTESTINFO HitTestInfo;
		POINT MousePos;
		int iSwap;
		int iSelected;

		/* Dragged tab. */
		iSelected=TabCtrl_GetCurFocus(m_hTabCtrl);

		MousePos.x=LOWORD(lParam);
		MousePos.y=HIWORD(lParam);

		HitTestInfo.pt=MousePos;

		iSwap=TabCtrl_HitTest(m_hTabCtrl,&HitTestInfo);

		/* Check:
		- If the cursor is over an item.
		- If the cursor is not over the dragged item itself.
		- If the cursor has passed to the left of the dragged tab, or
		- If the cursor has passed to the right of the dragged tab. */
		if (HitTestInfo.flags!=TCHT_NOWHERE &&
			iSwap!=iSelected &&
			(MousePos.x<m_rcDraggedTab.left ||
			MousePos.x>m_rcDraggedTab.right))
		{
			RECT rcSwap;

			TabCtrl_GetItemRect(m_hTabCtrl,iSwap,&rcSwap);

			/* These values need to be adjusted, since
			tabs are adjusted whenever the dragged tab
			passes a boundary, not when the cursor is
			released. */
			if (MousePos.x>m_rcDraggedTab.right)
			{
				/* Cursor has gone past the right edge of
				the dragged tab. */
				m_rcDraggedTab.left=m_rcDraggedTab.right;
				m_rcDraggedTab.right=rcSwap.right;
			}
			else
			{
				/* Cursor has gone past the left edge of
				the dragged tab. */
				m_rcDraggedTab.right=m_rcDraggedTab.left;
				m_rcDraggedTab.left=rcSwap.left;
			}

			// Swap the dragged tab with the tab the cursor finished up on
			TabCtrl_SwapItems(m_hTabCtrl,iSelected,iSwap);

			/* The index of the selected tab has now changed
			(but the actual tab/browser selected remains the
			same). */
			m_iCurrTabNum=iSwap;
			TabCtrl_SetCurFocus(m_hTabCtrl,iSwap);
		}
	}
}

void Explorerplusplus::OnTabCtrlRButtonUp(WPARAM wParam,LPARAM lParam)
{
	POINT ptCursor;
	ptCursor.x=LOWORD(lParam);
	ptCursor.y=HIWORD(lParam);
	TCHITTESTINFO tcHitTest;
	tcHitTest.pt=ptCursor;
	int iTabHit=TabCtrl_HitTest(m_hTabCtrl,&tcHitTest);
	if (tcHitTest.flags!=TCHT_NOWHERE)
	{
		ClientToScreen(m_hTabCtrl,&ptCursor);
		m_iTabMenuItem=iTabHit;
		if (m_ClosedTabs.size()==0)
			SetMenuItem_Enable(m_hTabRightClickMenu,IDM_TAB_REOPENTAB,FALSE);
		UINT Command=TrackPopupMenu(m_hTabRightClickMenu,TPM_LEFTALIGN | TPM_RIGHTBUTTON | TPM_VERTICAL | TPM_RETURNCMD,
																ptCursor.x,ptCursor.y,0,m_hTabCtrl,NULL);
		ProcessTabCommand(Command,iTabHit);
	}
}

void Explorerplusplus::ProcessTabCommand(UINT uMenuID,int iTabHit)
{
	switch (uMenuID)
	{
		case IDM_TAB_NEWTAB:
			CreateNewDefaultTab();
		break;

		case IDM_TAB_DUPLICATETAB:
			OnDuplicateTab(iTabHit);
		break;

		case IDM_TAB_REOPENTAB:
			ReopenClosedTab();
		break;

		case IDM_TAB_OPENPARENTINNEWTAB:
			OpenParentInNewTab(iTabHit);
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
	CreateTabBacking();  // The tab backing will hold the tab window

	m_hTabCtrl=CreateWindowEx(0,WC_TABCONTROL,EMPTY_STRING,TabCtrlStyles,0,0,0,0,m_hTabBacking,NULL,GetModuleHandle(0),NULL);
	HFONT hFont=CreateFont(15,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,PROOF_QUALITY,FF_DONTCARE,NULL);
	SendMessage(m_hTabCtrl,WM_SETFONT,(WPARAM)hFont,(LPARAM)MAKELPARAM(TRUE,0));

	HIMAGELIST himlSmall=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,100);
	AddDefaultTabIcons(himlSmall);
	TabCtrl_SetImageList(m_hTabCtrl,himlSmall);

	/* Initialize the drag source helper, and use it to initialize the drop target helper. */
	if (SUCCEEDED(CoCreateInstance(CLSID_DragDropHelper,NULL,CLSCTX_INPROC_SERVER,IID_IDragSourceHelper,(LPVOID *)&m_pDragSourceHelper)))
		if (SUCCEEDED(m_pDragSourceHelper->QueryInterface(IID_IDropTargetHelper,(LPVOID *)&m_pDropTargetHelper)))
			RegisterDragDrop(m_hTabCtrl,this);  // Indicate that the tab control supports the dropping of items

	SetWindowSubclass(m_hTabCtrl,TabSubclassProcStub,0,(DWORD_PTR)this);
}

void Explorerplusplus::AddDefaultTabIcons(HIMAGELIST himlTab)
{
	HIMAGELIST himlTemp=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himlTemp,hBitmap,NULL);
	ICONINFO IconInfo;
	GetIconInfo(ImageList_GetIcon(himlTemp,SHELLIMAGES_LOCK,ILD_TRANSPARENT),&IconInfo);
	ImageList_Add(himlTab,IconInfo.hbmColor,IconInfo.hbmMask);
	DeleteObject(IconInfo.hbmColor);
	DeleteObject(IconInfo.hbmMask);
	ImageList_Destroy(himlTemp);
}

void Explorerplusplus::InsertNewTab(LPITEMIDLIST pidlDirectory,int iNewTabIndex,int iTabId)
{
	TCHAR szTabName[MAX_PATH]=EMPTY_STRING, szExpandedTabText[MAX_PATH];
	
	GetDisplayName(pidlDirectory,szTabName,SHGDN_INFOLDER);
	ReplaceCharacterWithString(szTabName,szExpandedTabText,SIZEOF_ARRAY(szExpandedTabText),'&',_T("&&"));

	TCITEM tcItem;
	tcItem.mask   =TCIF_TEXT|TCIF_PARAM;
	tcItem.pszText=szExpandedTabText;
	tcItem.lParam =iTabId;
	SendMessage(m_hTabCtrl,TCM_INSERTITEM,(WPARAM)iNewTabIndex,(LPARAM)&tcItem);
	if (pidlDirectory)
		SetTabIcon(iNewTabIndex,iTabId,pidlDirectory);
}

void Explorerplusplus::OnDuplicateTab(const int iTab)
{
	TCITEM tcItem;
	tcItem.mask=TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);
	DuplicateTab((int)tcItem.lParam);
}

BOOL Explorerplusplus::OnMouseWheel(MousewheelSource_t MousewheelSource,WPARAM wParam,LPARAM lParam)
{
	short zDelta=GET_WHEEL_DELTA_WPARAM(wParam);
	m_zDeltaTotal+=zDelta;
	DWORD dwCursorPos=GetMessagePos();
	POINTS pts=MAKEPOINTS(dwCursorPos);
	POINT pt={pts.x,pts.y};
	HWND hwnd=WindowFromPoint(pt);
	BOOL bMessageHandled=FALSE;
	/* Normally, mouse wheel messages will be sent to the window with focus. We want to be able to
	scroll windows even if they do not have focus, so we'll capture the mouse wheel message and
	and forward it to the window currently underneath the mouse. */
	if (hwnd==m_hActiveListView)
	{
		if (CtrlIsPressed() && (m_pActiveShellBrowser->m_ViewMode==VM_THUMBNAILS))
		{
			m_pActiveShellBrowser->m_ThumbnailSize+=16*zDelta/WHEEL_DELTA;
			if (m_pActiveShellBrowser->m_ThumbnailSize<32)
				m_pActiveShellBrowser->m_ThumbnailSize=32;
			m_pActiveShellBrowser->RefreshThumbnails();
		}
		else if (ShiftIsPressed())
		{
			if (m_zDeltaTotal<0)
			{
				for (int i=0; i<abs(m_zDeltaTotal/WHEEL_DELTA); i++)
					BrowseFolder(EMPTY_STRING,SBSP_NAVIGATEBACK|SBSP_SAMEBROWSER);
			}
			else
			{
				for (int i=0; i<abs(m_zDeltaTotal/WHEEL_DELTA); i++)
					BrowseFolder(EMPTY_STRING,SBSP_NAVIGATEFORWARD|SBSP_SAMEBROWSER);
			}
		}
		else if (AltIsPressed())
		{
			m_pMyTreeView->SelectItemRelativePos(-zDelta/WHEEL_DELTA);
			bMessageHandled=TRUE;
		}
		else
		{
			if (MousewheelSource!=MOUSEWHEEL_SOURCE_LISTVIEW)
			{
				bMessageHandled=TRUE;
				SendMessage(m_hActiveListView,WM_MOUSEWHEEL,wParam,lParam);
			}
		}
	}
	else if (hwnd==m_hTreeView)
	{
		if (AltIsPressed())
		{
			bMessageHandled=TRUE;
			m_pMyTreeView->SelectItemRelativePos(-zDelta/WHEEL_DELTA);
		}
		else if (MousewheelSource!=MOUSEWHEEL_SOURCE_TREEVIEW)
		{
			bMessageHandled=TRUE;
			SendMessage(m_hTreeView,WM_MOUSEWHEEL,wParam,lParam);
		}
	}
	else if (hwnd==m_hTabCtrl)
	{
		bMessageHandled=TRUE;
		// Mouse wheel on tab control
		if (CtrlIsPressed())
		{
			// If CTRL is pressed, switch to next/previous tab
			if (zDelta<0)
				SelectAdjacentTab(true);
			else
				SelectAdjacentTab(false);
		}
		else
		{
			HWND hUpDown=FindWindowEx(m_hTabCtrl,NULL,UPDOWN_CLASS,NULL);
			if (hUpDown)
			{
				BOOL bSuccess;
				int iPos=(int)(SendMessage(hUpDown,UDM_GETPOS32,0,(LPARAM)(&bSuccess)));
				if (bSuccess)
				{
					int iScrollPos=iPos;
					int iLow;
					int iHigh;

					/* To avoid any error with scrolling, refresh the updown control range. This is necessary because at startup, the high
					value is not set until we do something (i.e. clicking, refreshing, changing directory...) since the call to 
					"FindWindowEx(m_hTabCtrl,NULL,UPDOWN_CLASS,NULL);" in "HandleTabCtrlRange" return a NULL handle. */
					HandleTabCtrlRange();
					SendMessage(hUpDown,UDM_GETRANGE32,(WPARAM)(&iLow),(LPARAM)(&iHigh));
					if (m_zDeltaTotal<0)
					{
						if (iScrollPos<iHigh)
							iScrollPos++;
					}
					else
					{
						if (iScrollPos>iLow)
							iScrollPos--;
					}
					SendMessage(m_hTabCtrl,WM_HSCROLL,MAKEWPARAM(SB_THUMBPOSITION,iScrollPos),NULL);
				}
			}
		}
	}
	if (abs(m_zDeltaTotal)>=WHEEL_DELTA)
		m_zDeltaTotal=m_zDeltaTotal % WHEEL_DELTA;

	return bMessageHandled;
}

void Explorerplusplus::DuplicateTab(int iTabInternal)
{
	BrowsePlace(*m_pShellBrowser[iTabInternal]->QueryCurrentPlace(),SBSP_ABSOLUTE,true,false);
}

void Explorerplusplus::OpenParentInNewTab(const int iTab)
{
	TCITEM tcItem;
	tcItem.mask=TCIF_PARAM;
	TabCtrl_GetItem(m_hTabCtrl,iTab,&tcItem);
	std::shared_ptr<HistoryEntry_t> pParent=m_pShellBrowser[(int)(tcItem.lParam)]->QueryParentPlace();
	if (pParent)
		BrowsePlace(*pParent,SBSP_ABSOLUTE,true,true);
}

void Explorerplusplus::ReopenClosedTab(void)
{
	if (m_ClosedTabs.size()>0)
	{
		ClosedTabInfo_t closedTab=m_ClosedTabs.top();
		m_ClosedTabs.pop();
		BrowsePlace(*closedTab.pPlace,SBSP_ABSOLUTE,true,true);
	}
	if (m_ClosedTabs.size()==0)
		SetMenuItem_Enable(m_hTabRightClickMenu,IDM_TAB_REOPENTAB,FALSE);
}

void Explorerplusplus::CreateNewDefaultTab(void)
{
	HTREEITEM hItem=m_pMyTreeView->GetRoot();
	LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
	BrowseFolder(pidl,SBSP_ABSOLUTE,true,true);
	CoTaskMemFree(pidl);
}

void Explorerplusplus::RestoreTabs()
{
	int nTabsCreated=LoadTabSettings();
	if (nTabsCreated==0)
	{
		if (CreateNewTab(EMPTY_STRING,NULL,TRUE,NULL)==S_OK)
			nTabsCreated++;
		else
			return;
	}
	for (int i=0; i<nTabsCreated; i++)
	{
		TC_ITEM tcItem;
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
		HandleDirectoryMonitoring((int)tcItem.lParam);
	}
	if (m_iLastSelectedTab<0 || m_iLastSelectedTab>=TabCtrl_GetItemCount(m_hTabCtrl))
		m_iLastSelectedTab=0;
	SelectTab(m_iLastSelectedTab,true);
}

void Explorerplusplus::SetTabIcon(int iIndex,int iTabId,LPITEMIDLIST pidlDirectory)
{
	SHFILEINFO shfi;
	ZeroMemory(&shfi,sizeof(shfi));
	if (pidlDirectory)
		SHGetFileInfo((LPCTSTR)pidlDirectory,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_ICON|SHGFI_SMALLICON);
	else if (m_pShellBrowser[iTabId]->IsLocationFolder())
	{
		/* The phone itself, or a folder in it. */
		bool bDevice=(m_pShellBrowser[iTabId]->QueryCurrentLocation().strPath.find(_T('\\'))==std::wstring::npos);
		SHSTOCKICONINFO sii={sizeof(sii)};
		if (SUCCEEDED(SHGetStockIconInfo(bDevice ? SIID_DEVICECELLPHONE : SIID_FOLDER,SHGSI_ICON|SHGSI_SMALLICON,&sii)))
			shfi.hIcon=sii.hIcon;
	}
	if (!shfi.hIcon)
		return;
	ICONINFO IconInfo;
	GetIconInfo(shfi.hIcon,&IconInfo);
	int iImage=ImageList_Add(TabCtrl_GetImageList(m_hTabCtrl),IconInfo.hbmColor,IconInfo.hbmMask);
	DestroyIcon(shfi.hIcon);
	// Get the index of the current image. This image	will be removed after the new image is set
	TCITEM tcItem;
	tcItem.mask=TCIF_IMAGE;
	TabCtrl_GetItem(m_hTabCtrl,iIndex,&tcItem);
	int iRemoveImage=tcItem.iImage;
	// Set the new image
	tcItem.mask=TCIF_IMAGE;
	tcItem.iImage=iImage;
	TabCtrl_SetItem(m_hTabCtrl,iIndex,&tcItem);
	// Remove the old image
	if (iRemoveImage)
		TabCtrl_RemoveImage(m_hTabCtrl,iRemoveImage);
}