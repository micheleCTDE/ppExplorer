#include "stdafx.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "++Explorer.h"
#include "++Explorer_internal.h"
#include "DrivesToolbar.h"

// Small toolbar image sizes
#define TB_IMAGE_SIZE_X	16
#define TB_IMAGE_SIZE_Y	16
#define NUM_TBBUTTONS		 5


#define MainTBStyles				WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|TBSTYLE_TOOLTIPS|TBSTYLE_LIST|TBSTYLE_TRANSPARENT|TBSTYLE_FLAT|CCS_NODIVIDER|CCS_NORESIZE
#define MainTBExStyles			TBSTYLE_EX_MIXEDBUTTONS|TBSTYLE_EX_DRAWDDARROWS|TBSTYLE_EX_DOUBLEBUFFER|TBSTYLE_EX_HIDECLIPPEDBUTTONS
#define BookmarkTBStyles		WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|WS_CLIPCHILDREN|TBSTYLE_TOOLTIPS|TBSTYLE_LIST|TBSTYLE_TRANSPARENT|TBSTYLE_FLAT|CCS_NODIVIDER|CCS_NORESIZE
#define BookmarkExTBStyles	TBSTYLE_EX_MIXEDBUTTONS|TBSTYLE_EX_DRAWDDARROWS|TBSTYLE_EX_DOUBLEBUFFER
//#define BookmarkExTBStyles	TBSTYLE_EX_DOUBLEBUFFER|TBSTYLE_EX_HIDECLIPPEDBUTTONS
#define RebarStyles					WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_CLIPSIBLINGS|WS_BORDER|CCS_NODIVIDER|CCS_TOP|CCS_NOPARENTALIGN|RBS_BANDBORDERS|RBS_VARHEIGHT
#define TVStyles						WS_CHILD|WS_VISIBLE|TVS_SHOWSELALWAYS|TVS_HASBUTTONS|TVS_EDITLABELS|TVS_HASLINES|TVS_TRACKSELECT

LRESULT CALLBACK EditSubclassStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);
LRESULT CALLBACK RebarSubclassStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);


void Explorerplusplus::CreateFolderControls(void)
{
	UINT uStyle=WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN;
	if (m_bShowFolders)
		uStyle|=WS_VISIBLE;
	m_hHolder=CreateHolderWindow(m_hContainer,uStyle);
	SetWindowSubclass(m_hHolder,TreeViewHolderProcStub,0,(DWORD_PTR)this);
	m_hTreeView=CreateWindow(WC_TREEVIEW,EMPTY_STRING,TVStyles,0,0,0,0,m_hHolder,NULL,GetModuleHandle(0),NULL);
	HIMAGELIST SmallIcons;
	Shell_GetImageLists(NULL,&SmallIcons);
	TreeView_SetImageList(m_hTreeView,SmallIcons,TVSIL_NORMAL);
	SetWindowTheme(m_hTreeView,_T("Explorer"),NULL);
	SetWindowLongPtr(m_hTreeView,GWL_EXSTYLE,WS_EX_CLIENTEDGE);
	m_pMyTreeView=new CMyTreeView(m_hTreeView,m_hHolder,m_pDirMon,m_hTreeViewIconThread);
	m_pMyTreeView->SetDeviceProvider(m_PhoneDriver.GetProvider());
	/* Now, subclass the treeview again. This is needed for messages such as WM_MOUSEWHEEL, which need to be intercepted before they
	reach the window procedure provided by CMyTreeView. */
	SetWindowSubclass(m_hTreeView,TreeViewSubclassStub,1,(DWORD_PTR)this);
}

void Explorerplusplus::CreateMainControls(void)
{
	SIZE	sz;
	RECT	rc;
	DWORD	ToolbarSize;

	// Create and subclass the main rebar control
	m_hMainRebar=CreateWindowEx(0,REBARCLASSNAME,EMPTY_STRING,RebarStyles,0,0,0,0,m_hContainer,NULL,GetModuleHandle(0),NULL);
	SetWindowSubclass(m_hMainRebar,RebarSubclassStub,0,(DWORD_PTR)this);

	for (int i=0; i<NUM_MAIN_TOOLBARS; i++)
	{
		switch (m_ToolbarInformation[i].wID)
		{
		case ID_MAINTOOLBAR:
			CreateMainToolbar();
			ToolbarSize=(DWORD)SendMessage(m_hMainToolbar,TB_GETBUTTONSIZE,0,0);
			m_ToolbarInformation[i].cyMinChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyMaxChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyChild=HIWORD(ToolbarSize);
			SendMessage(m_hMainToolbar,TB_GETMAXSIZE,0,(LPARAM)&sz);
			if (m_ToolbarInformation[i].cx==0)
				m_ToolbarInformation[i].cx=sz.cx;
			m_ToolbarInformation[i].cxIdeal=sz.cx;
			m_ToolbarInformation[i].hwndChild=m_hMainToolbar;
			break;

		case ID_ADDRESSTOOLBAR:
			CreateAddressBar();
			GetWindowRect(m_hAddressBar,&rc);
			m_ToolbarInformation[i].cyMinChild=GetRectHeight(&rc);
			m_ToolbarInformation[i].hwndChild=m_hAddressBar;
			break;

		case ID_BOOKMARKSTOOLBAR:
			CreateBookmarksToolbar();
			ToolbarSize=(DWORD)SendMessage(m_hBookmarksToolbar,TB_GETBUTTONSIZE,0,0);
			m_ToolbarInformation[i].cyMinChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyMaxChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyChild=HIWORD(ToolbarSize);
			SendMessage(m_hBookmarksToolbar,TB_GETMAXSIZE,0,(LPARAM)&sz);
			if (m_ToolbarInformation[i].cx==0)
				m_ToolbarInformation[i].cx=sz.cx;
			m_ToolbarInformation[i].cxIdeal=sz.cx;
			m_ToolbarInformation[i].hwndChild=m_hBookmarksToolbar;
			break;

		case ID_DRIVESTOOLBAR:
			m_pDrivesToolbar=new CDrivesToolbar(m_hMainRebar,BookmarkTBStyles,TBSTYLE_EX_DOUBLEBUFFER|TBSTYLE_EX_HIDECLIPPEDBUTTONS,
																					TOOLBAR_DRIVES_ID_START,TOOLBAR_DRIVES_ID_END,this);
			ToolbarSize=(DWORD)SendMessage(m_pDrivesToolbar->GetHWND(),TB_GETBUTTONSIZE,0,0);
			m_ToolbarInformation[i].cyMinChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyMaxChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyChild=HIWORD(ToolbarSize);
			SendMessage(m_pDrivesToolbar->GetHWND(),TB_GETMAXSIZE,0,(LPARAM)&sz);

			if (m_ToolbarInformation[i].cx==0)
				m_ToolbarInformation[i].cx=sz.cx;

			m_ToolbarInformation[i].cxIdeal=sz.cx;
			m_ToolbarInformation[i].hwndChild=m_pDrivesToolbar->GetHWND();
			break;

		case ID_APPLICATIONSTOOLBAR:
			CreateApplicationToolbar();
			ToolbarSize=(DWORD)SendMessage(m_hApplicationToolbar,TB_GETBUTTONSIZE,0,0);
			m_ToolbarInformation[i].cyMinChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyMaxChild=HIWORD(ToolbarSize);
			m_ToolbarInformation[i].cyChild=HIWORD(ToolbarSize);
			SendMessage(m_hApplicationToolbar,TB_GETMAXSIZE,0,(LPARAM)&sz);

			if (m_ToolbarInformation[i].cx==0)
				m_ToolbarInformation[i].cx=sz.cx;

			m_ToolbarInformation[i].cxIdeal=sz.cx;
			m_ToolbarInformation[i].hwndChild=m_hApplicationToolbar;
			break;
		}

		m_ToolbarInformation[i].cbSize=sizeof(REBARBANDINFO);
		SendMessage(m_hMainRebar,RB_INSERTBAND,(WPARAM)-1,(LPARAM)&m_ToolbarInformation[i]);
	}
}

void Explorerplusplus::CreateMainToolbar(void)
{
	m_hMainToolbar=CreateWindow(TOOLBARCLASSNAME,EMPTY_STRING,MainTBStyles,0,0,0,0,m_hMainRebar,NULL,GetModuleHandle(NULL),NULL);
	SendMessage(m_hMainToolbar,TB_SETEXTENDEDSTYLE,0,MainTBExStyles);	
	SendMessage(m_hMainToolbar,TB_SETBITMAPSIZE,0,MAKELONG(TB_IMAGE_SIZE_X,TB_IMAGE_SIZE_Y));	
	SendMessage(m_hMainToolbar,TB_BUTTONSTRUCTSIZE,(WPARAM)sizeof(TBBUTTON),0);
	m_himlToolbarSmall=ImageList_Create(TB_IMAGE_SIZE_X,TB_IMAGE_SIZE_Y,ILC_COLOR32|ILC_MASK,0,47);
	HBITMAP hb=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(m_himlToolbarSmall,hb,NULL);
	DeleteObject(hb);
	SendMessage(m_hMainToolbar,TB_SETIMAGELIST,0,(LPARAM)m_himlToolbarSmall);
	// Button strings
	SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)_T("Apply filter"));
  SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)_T("Thumbnails"));
  SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)_T("Show Command Prompt"));
  SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)_T("Back"));
  SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)_T("Forward"));
	// Buttons
	int tbButtonNames[NUM_TBBUTTONS]={TOOLBAR_APPLYFILTER,TOOLBAR_THUMBNAILS,TOOLBAR_SHOWCOMMANDPROMPT,TOOLBAR_BACK,TOOLBAR_FORWARD};
	BYTE tbButtonStyles[NUM_TBBUTTONS]={0,0,0,BTNS_DROPDOWN,BTNS_DROPDOWN};
	int tbButtonImages[NUM_TBBUTTONS]={SHELLIMAGES_FILTER,SHELLIMAGES_THUMBNAILS,SHELLIMAGES_CMD,SHELLIMAGES_BACK,SHELLIMAGES_FORWARD};
	TBBUTTON tbButtons[NUM_TBBUTTONS];
	for (int iIndex=0; iIndex<NUM_TBBUTTONS; iIndex++)
	{
		tbButtons[iIndex].iBitmap=tbButtonImages[iIndex];
		tbButtons[iIndex].idCommand=tbButtonNames[iIndex];
		tbButtons[iIndex].fsState=TBSTATE_ENABLED;
		tbButtons[iIndex].fsStyle=BTNS_BUTTON|BTNS_AUTOSIZE|tbButtonStyles[iIndex];
		tbButtons[iIndex].dwData=0;
		tbButtons[iIndex].iString=(INT_PTR)(tbButtonNames[iIndex]-TOOLBAR_BACK);
	}
	SendMessage(m_hMainToolbar,TB_ADDBUTTONS,(WPARAM)NUM_TBBUTTONS,(LPARAM)tbButtons);
}

void Explorerplusplus::CreateAddressBar(void)
{
	HDC hdc=GetDC(m_hContainer);
	int iHeight=MulDiv(20,GetDeviceCaps(hdc,LOGPIXELSY),96);
	ReleaseDC(m_hContainer,hdc);

	m_hAddressBar=CreateWindowEx(WS_EX_TOOLWINDOW,WC_EDIT,EMPTY_STRING,WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL|ES_LEFT,
															 0,0,0,iHeight,m_hMainRebar,NULL,GetModuleHandle(0),NULL);
	HFONT hfDefault=(HFONT)(GetStockObject(DEFAULT_GUI_FONT));
	SendMessage(m_hAddressBar,WM_SETFONT,(WPARAM)hfDefault, MAKELPARAM(FALSE, 0));
	SHAutoComplete(m_hAddressBar,SHACF_FILESYSTEM|SHACF_AUTOSUGGEST_FORCE_ON|SHACF_AUTOAPPEND_FORCE_OFF);
	SetWindowSubclass(m_hAddressBar,EditSubclassStub,0,(DWORD_PTR)this);
}

void Explorerplusplus::CreateBookmarksToolbar(void)
{
	m_hBookmarksToolbar=CreateWindow(TOOLBARCLASSNAME,EMPTY_STRING,BookmarkTBStyles,0,0,0,0,m_hMainRebar,NULL,GetModuleHandle(NULL),NULL);
	SendMessage(m_hBookmarksToolbar,TB_SETEXTENDEDSTYLE,0,BookmarkExTBStyles);	
	SetWindowSubclass(m_hBookmarksToolbar,BookmarksToolbarSubclassStub,0,(DWORD_PTR)this);
	SendMessage(m_hBookmarksToolbar,TB_SETBITMAPSIZE,0,MAKELONG(16,16));
	SendMessage(m_hBookmarksToolbar,TB_BUTTONSTRUCTSIZE,(WPARAM)sizeof(TBBUTTON),0);
	CBookmarkToolbarDrop *pbtd=new CBookmarkToolbarDrop(this);
	RegisterDragDrop(m_hBookmarksToolbar,pbtd);
}

LRESULT CALLBACK EditSubclassStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus *)dwRefData;
	return pContainer->EditSubclass(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::EditSubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch (msg)
	{
		case WM_KEYDOWN:
			switch (wParam)
			{
				case VK_RETURN:
					SendMessage(m_hContainer,CBN_KEYDOWN,VK_RETURN,0);
					return 0;
					break;

				case VK_ESCAPE:
					Edit_SetModify(hwnd,FALSE);
					HandleAddressBarTitle();
					SetFocus(m_hLastActiveWindow);
					return 0;
					break;

				case 'A':
					if ((GetKeyState(VK_CONTROL)&0x8000) && !(GetKeyState(VK_SHIFT)&0x8000) && !(GetKeyState(VK_MENU)&0x8000))
					{
						Edit_SetSel(hwnd,0,-1);
						return 0;
					}
					break;
			}
			break;

		case WM_CHAR:
			if (wParam==0x01 || wParam==VK_RETURN || wParam==VK_ESCAPE)
			{
				return 0;
			}
			break;

		case WM_SETFOCUS:
			UpdateMainTBButtonStates();
			break;

		case WM_MOUSEWHEEL:
			if (OnMouseWheel(MOUSEWHEEL_SOURCE_OTHER,wParam,lParam))
			{
				return 0;
			}
			break;
	}

	return DefSubclassProc(hwnd,msg,wParam,lParam);
}

LRESULT CALLBACK RebarSubclassStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,
																	 UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus *)dwRefData;

	return pContainer->RebarSubclass(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::RebarSubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch (msg)
	{
		case WM_INITMENU:
			SendMessage(m_hContainer,WM_INITMENU,wParam,lParam);
			break;

		case WM_MENUSELECT:
			SendMessage(m_hContainer,WM_MENUSELECT,wParam,lParam);
			break;
	
		case WM_NOTIFY:
			switch (((LPNMHDR)lParam)->code)
			{
				case NM_RCLICK:
				{
					LPNMMOUSE pnmm=(LPNMMOUSE)lParam;
					LPNMHDR pnmh=&pnmm->hdr;
					if (pnmh->hwndFrom==m_hBookmarksToolbar)
					{
						if (pnmm->dwItemSpec!=-1)
						{
							int iItem=(int)SendMessage(m_hBookmarksToolbar,TB_COMMANDTOINDEX,pnmm->dwItemSpec,0);
							OnBookmarksToolbarRClick(iItem);
						}
						else
							OnMainToolbarRClick();
					}
					else if (pnmh->hwndFrom==m_hApplicationToolbar)
					{
						if (pnmm->dwItemSpec!=-1)
						{
							int iItem=(int)SendMessage(m_hApplicationToolbar,TB_COMMANDTOINDEX,pnmm->dwItemSpec,0);
							m_iSelectedRClick=iItem;
							SetFocus(m_hApplicationToolbar);
							DWORD dwPos=GetMessagePos();
							POINT ptCursor;
							ptCursor.x=GET_X_LPARAM(dwPos);
							ptCursor.y=GET_Y_LPARAM(dwPos);
							TrackPopupMenu(m_hApplicationRightClickMenu,TPM_LEFTALIGN,ptCursor.x,ptCursor.y,0,m_hMainRebar,NULL);
						}
						else
							OnApplicationToolbarRClick();
					}
					else if (!m_pDrivesToolbar->HandleRClick(pnmh,pnmm))
						OnMainToolbarRClick();
				}
				return TRUE;
			}
			break;
	}
	return DefSubclassProc(hwnd,msg,wParam,lParam);
}

void Explorerplusplus::SetStatusBarParts(int width)
{
	int Parts[3];
	Parts[0]=(int)(0.50*width);
	Parts[1]=(int)(0.75*width);
	Parts[2]=width;
	SendMessage(m_hStatusBar,SB_SETPARTS,3,(LPARAM)Parts);
}

void Explorerplusplus::ResizeWindows(void)
{
	RECT rc;

	GetClientRect(m_hContainer,&rc);
	SendMessage(m_hContainer,WM_SIZE,
	SIZE_RESTORED,(LPARAM)MAKELPARAM(rc.right,rc.bottom));
}

void Explorerplusplus::SetListViewInitialPosition(HWND hListView)
{
	RECT			rc;
	int				MainWindowWidth;
	int				MainWindowHeight;
	int				IndentBottom=0;
	int				IndentTop=0;
	int				IndentLeft=0;
	int				iIndentRebar=0;

	GetClientRect(m_hContainer,&rc);

	MainWindowWidth=GetRectWidth(&rc);
	MainWindowHeight=GetRectHeight(&rc);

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
	SetWindowPos(hListView,NULL,IndentLeft,IndentTop,MainWindowWidth-IndentLeft,MainWindowHeight-IndentBottom-IndentTop,SWP_HIDEWINDOW|SWP_NOZORDER);
}

void Explorerplusplus::OnTBGetInfoTip(LPARAM lParam)
{
	NMTBGETINFOTIP *ptbgit=(NMTBGETINFOTIP*)lParam;
	StringCchCopy(ptbgit->pszText,ptbgit->cchTextMax,EMPTY_STRING);
	if (ptbgit->iItem>=TOOLBAR_APPLICATIONS_ID_START && ptbgit->iItem<=TOOLBAR_APPLICATIONS_ID_END)
	{
		int iIndex=(int)SendMessage(m_hApplicationToolbar,TB_COMMANDTOINDEX,ptbgit->iItem,0);
		if (iIndex!=-1)
		{
			TBBUTTON tbButton;
			if (SendMessage(m_hApplicationToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton))
			{
				ApplicationButton_t *pab=(ApplicationButton_t *)tbButton.dwData;
				StringCchPrintf(ptbgit->pszText,ptbgit->cchTextMax,_T("%s\n%s\n%s"),pab->szName,pab->szCommand,pab->szParameters);
			}
		}
	}
	else if (ptbgit->iItem>=TOOLBAR_BOOKMARK_START && ptbgit->iItem<=TOOLBAR_BOOKMARK_END)
	{
		int iIndex=(int)SendMessage(m_hBookmarksToolbar,TB_COMMANDTOINDEX,ptbgit->iItem,0);
		if (iIndex!=-1)
		{
			TBBUTTON tbButton;
			Bookmark_t Bookmark;
			SendMessage(m_hBookmarksToolbar,TB_GETBUTTON,iIndex,(LPARAM)&tbButton);
			m_Bookmark.RetrieveBookmark((void *)tbButton.dwData,&Bookmark);
		  if (Bookmark.Type==BOOKMARK_TYPE_BOOKMARK)
				StringCchPrintf(ptbgit->pszText,ptbgit->cchTextMax,_T("%s\n%s"),Bookmark.szItemName,Bookmark.szLocation);
		}
	}
	else if (ptbgit->iItem>=TOOLBAR_DRIVES_ID_START && ptbgit->iItem<=TOOLBAR_DRIVES_ID_END)
		m_pDrivesToolbar->OnGetInfoTip(ptbgit);
}
