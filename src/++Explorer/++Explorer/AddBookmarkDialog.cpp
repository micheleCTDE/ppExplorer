/******************************************************************
 *
 * Project: ++Explorer
 * File: AddBookmarkDialog.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles the 'Add Bookmark' dialog.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "++Explorer.h"
#include "../Helper/ShellHelper.h"

int g_iFolderSelected;

INT_PTR CALLBACK BookmarkTabDlgProcStub(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	static Explorerplusplus *pContainer = NULL;

	switch(uMsg)
	{
		case WM_INITDIALOG:
			{
				AddBookmarkInfo_t *pabi;

				pabi = (AddBookmarkInfo_t *)lParam;

				pContainer = (Explorerplusplus *)pabi->pContainer;
			}
			break;
	}

	return pContainer->BookmarkTabDlgProc(hDlg,uMsg,wParam,lParam);
}

INT_PTR CALLBACK Explorerplusplus::BookmarkTabDlgProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch(uMsg)
	{
		case WM_INITDIALOG:
			OnAddBookmarkInit(hDlg,lParam);
			break;

		case WM_COMMAND:
			switch(LOWORD(wParam))
			{
				case IDC_BOOKMARK_NEWFOLDER:
					OnAddBookmarkNewFolder(hDlg);
					break;

				case IDOK:
					OnAddBookmarkOk(hDlg);
					break;

				case IDCANCEL:
					AddBookmarkSaveState(hDlg);
					EndDialog(hDlg,0);
					break;
			}
			break;

		case WM_CLOSE:
			AddBookmarkSaveState(hDlg);
			EndDialog(hDlg,0);
			break;
	}

	return FALSE;
}

void Explorerplusplus::OnAddBookmarkInit(HWND hDlg,LPARAM lParam)
{
	AddBookmarkInfo_t	*pabi = NULL;
	Bookmark_t			ParentBookmark;
	TCHAR				szTabTitle[MAX_PATH];
	TCHAR				szDirectory[MAX_PATH];
	HWND				hName;
	HWND				hLocation;
	HWND				hCreateIn;
	DWORD				dwParsingFlags;
	int					iParentBookmark;

	pabi = (AddBookmarkInfo_t *)lParam;

	hName = GetDlgItem(hDlg,IDC_BOOKMARK_NAME);
	hLocation = GetDlgItem(hDlg,IDC_BOOKMARK_LOCATION);
	hCreateIn = GetDlgItem(hDlg,IDC_BOOKMARK_CREATEIN);

	/* No text will be set if a directory to bookmark
	has not been specified. */
	if(pabi->pidlDirectory != NULL)
	{
		/* Use the in-folder name of the directory as
		the bookmarks name. */
		GetDisplayName(pabi->pidlDirectory,szTabTitle,SHGDN_INFOLDER);

		SetWindowText(hName,szTabTitle);
		SendMessage(hName,EM_SETSEL,0,-1);

		/* Don't show full paths for virtual folders (as only the folders
		GUID will be shown). */
		if(!m_pActiveShellBrowser->m_bVirtualFolder)
			dwParsingFlags = SHGDN_FORPARSING;
		else
			dwParsingFlags = SHGDN_NORMAL;

		GetDisplayName(pabi->pidlDirectory,szDirectory,dwParsingFlags);

		SetWindowText(hLocation,szDirectory);
	}

	/* Initialize the 'Create In' control. This is where the
	bookmark will be created. */
	HIMAGELIST		himl;
	HBITMAP			hb;

	himl = ImageList_Create(16,16,ILC_COLOR32 | ILC_MASK,0,1);
	hb = LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hb,NULL);
	DeleteObject(hb);
	SendMessage(hCreateIn,CBEM_SETIMAGELIST,0,(LPARAM)himl);


	m_Bookmark.GetRoot(&ParentBookmark);

	InsertFolderItemsIntoComboBox(hCreateIn,&ParentBookmark);

	if(pabi->pParentBookmark != NULL)
		iParentBookmark = LocateBookmarkInComboBox(hCreateIn,pabi->pParentBookmark);
	else
		iParentBookmark = 0;

	// Now, select the parent bookmark from the list
	SendMessage(hCreateIn,CB_SETCURSEL,iParentBookmark,0);
	SetFocus(hName);

	if(m_bAddBookmarkDlgStateSaved)
	{
		SetWindowPos(hDlg,NULL,m_ptAddBookmark.x,
			m_ptAddBookmark.y,0,0,SWP_NOSIZE|SWP_NOZORDER);
	}
	else
	{
		CenterWindow(m_hContainer,hDlg);
	}
}

void Explorerplusplus::OnAddBookmarkOk(HWND hDlg)
{
	HWND			hEditName;
	HWND			hLocation;
	HWND			hCreateIn;
	COMBOBOXEXITEM	cbexItem;
	TCHAR			*pszBookmarkName = NULL;
	TCHAR			*pszLocation = NULL;
	UINT			ToolbarCheckState;
	int				iBufSize;
	int				iSel;

	hEditName = GetDlgItem(hDlg,IDC_BOOKMARK_NAME);
	hLocation = GetDlgItem(hDlg,IDC_BOOKMARK_LOCATION);
	hCreateIn = GetDlgItem(hDlg,IDC_BOOKMARK_CREATEIN);

	iBufSize = GetWindowTextLength(hEditName);
	pszBookmarkName = (TCHAR *)malloc((iBufSize + 1) * sizeof(TCHAR));
	if(pszBookmarkName != NULL)
	{
		SendMessage(hEditName,WM_GETTEXT,iBufSize + 1,(LPARAM)pszBookmarkName);
	}

	iBufSize = GetWindowTextLength(hLocation);
	pszLocation = (TCHAR *)malloc((iBufSize + 1) * sizeof(TCHAR));
	if(pszLocation != NULL)
	{
		SendMessage(hLocation,WM_GETTEXT,iBufSize + 1,(LPARAM)pszLocation);
	}

	iSel = (int)SendMessage(hCreateIn,CB_GETCURSEL,0,0);

	cbexItem.iItem	= iSel;
	cbexItem.mask	= CBEIF_LPARAM;
	SendMessage(hCreateIn,CBEM_GETITEM,0,(LPARAM)&cbexItem);

	ToolbarCheckState = IsDlgButtonChecked(hDlg,IDC_BOOKMARK_TOOLBAR);

	Bookmark_t NewBookmark;

	StringCchCopy(NewBookmark.szItemName,SIZEOF_ARRAY(NewBookmark.szItemName),pszBookmarkName);

	TCHAR szParsingPath[MAX_PATH];
	HRESULT hr;

	/* The item may be virtual. */
	hr = DecodeFriendlyPath(pszLocation,szParsingPath);

	if(SUCCEEDED(hr))
		StringCchCopy(NewBookmark.szLocation,SIZEOF_ARRAY(NewBookmark.szLocation),szParsingPath);
	else
		StringCchCopy(NewBookmark.szLocation,SIZEOF_ARRAY(NewBookmark.szLocation),pszLocation);

	NewBookmark.Type = BOOKMARK_TYPE_BOOKMARK;
	NewBookmark.bShowOnToolbar = (ToolbarCheckState == BST_CHECKED);
	m_Bookmark.CreateNewBookmark((void *)cbexItem.lParam,&NewBookmark);

	free(pszBookmarkName);
	free(pszLocation);

	/* If the 'Show On Bookmarks Toolbar' control
	is checked, add the bookmark to the bookmarks
	toolbar. */
	if(ToolbarCheckState == BST_CHECKED)
		InsertBookmarkIntoToolbar(&NewBookmark,GenerateUniqueBookmarkToolbarId());

	AddBookmarkSaveState(hDlg);

	EndDialog(hDlg,1);
}

void Explorerplusplus::OnAddBookmarkNewFolder(HWND hDlg)
{
	HWND	hCreateIn;

	hCreateIn = GetDlgItem(hDlg,IDC_BOOKMARK_CREATEIN);

	g_iFolderSelected = (int)SendMessage(hCreateIn,CB_GETCURSEL,0,0);

	/* Show the 'New Folder' dialog box. If the OK button was pressed
	(i.e. a new folder was created), refresh the folder list in this dialog. */
	if(DialogBoxParam(g_hLanguageModule,MAKEINTRESOURCE(IDD_NEWBOOKMARKFOLDER),
		hDlg,NewBookmarkFolderProcStub,(LPARAM)this) == 1)
	{
		Bookmark_t RootBookmark;

		/* Remove all items that are currently in the list. */
		SendMessage(hCreateIn,CB_RESETCONTENT,0,0);

		m_Bookmark.GetRoot(&RootBookmark);

		/* Now, insert the items back into the list. */
		InsertFolderItemsIntoComboBox(hCreateIn,&RootBookmark);

		/* Select the newly created folder. */
		SendMessage(hCreateIn,CB_SETCURSEL,g_iFolderSelected + 1,0);
	}
}

void Explorerplusplus::AddBookmarkSaveState(HWND hDlg)
{
	RECT rcTemp;

	GetWindowRect(hDlg,&rcTemp);
	m_ptAddBookmark.x = rcTemp.left;
	m_ptAddBookmark.y = rcTemp.top;

	m_bAddBookmarkDlgStateSaved = TRUE;
}