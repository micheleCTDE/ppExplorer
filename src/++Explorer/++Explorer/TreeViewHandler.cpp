/******************************************************************
 *
 * Project: ++Explorer
 * File: TreeViewHandler.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles messages asscoiated with the main
 * treeview control.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "++Explorer.h"
#include "SetFileAttributesDialog.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/FileContextMenuManager.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"

#define TREEVIEW_FOLDER_OPEN_DELAY	500

LRESULT CALLBACK TreeViewEditProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

/* Used to keep track of which item was selected in
the treeview control. */
HTREEITEM	g_NewSelectionItem;

LRESULT CALLBACK TreeViewSubclassStub(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus *)dwRefData;
	return pContainer->TreeViewSubclass(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewSubclass(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch(uMsg)
	{
	case WM_SETFOCUS:
		HandleToolbarItemStates();
		break;

	case WM_MBUTTONUP:
		{
			TVHITTESTINFO tvht=m_pMyTreeView->GetHitItem();
			if (tvht.hItem)
			{
				LPITEMIDLIST pidl = m_pMyTreeView->BuildPath(tvht.hItem);
				BrowseFolder(pidl,SBSP_ABSOLUTE,FALSE,FALSE,FALSE);
				CoTaskMemFree(pidl);
				m_pMyTreeView->ToggleNode(tvht.hItem);
			}
			else
				m_pMyTreeView->ToggleSelectedNode();
		}
		break;

	case WM_MOUSEWHEEL:
		if(OnMouseWheel(MOUSEWHEEL_SOURCE_TREEVIEW,wParam,lParam))
		{
			return 0;
		}
		break;

	case WM_LBUTTONDBLCLK:
		{
			TVHITTESTINFO tvht=m_pMyTreeView->GetHitItem();
			if (tvht.hItem)
			{
				/* If it is the desktop item, toggle the desktop status manually to force
				a refresh of the tree (for some reasons, the default behaviour on the Desktop
				does not refresh the Desktop children */
				if (!TreeView_GetParent(m_hTreeView,tvht.hItem))
				{
					m_pMyTreeView->ToggleSelectedNode();
					return 0;
				}
			}
		}
		break;
	}

	return DefSubclassProc(hwnd,uMsg,wParam,lParam);
}

void Explorerplusplus::OnTreeViewFileRename(void)
{
	SetFocus(m_hTreeView);
	HTREEITEM  hItem = TreeView_GetSelection(m_hTreeView);
	TreeView_EditLabel(m_hTreeView,hItem);
}

void Explorerplusplus::OnTreeViewFileDelete(void)
{
	HTREEITEM		hItem, hParentItem;
	LPITEMIDLIST	pidl = NULL;
	HRESULT			hr;

	hItem		= TreeView_GetSelection(m_hTreeView);
	hParentItem = TreeView_GetParent(m_hTreeView,hItem); 

	// Select the parent item to release the lock and allow deletion
	TreeView_Select(m_hTreeView,hParentItem,TVGN_CARET);

	if(hItem != NULL)
	{
		pidl = m_pMyTreeView->BuildPath(hItem);
		hr = ExecuteActionFromContextMenu(pidl,NULL,0,_T("delete"),CMIC_MASK_SHIFT_DOWN);

		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewClick()
{
	TVHITTESTINFO tvht=m_pMyTreeView->GetHitItem();
	if (tvht.hItem && (GetKeyState(VK_MENU) & 0x80) )
	{
		// Alt key pressed
		LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(tvht.hItem);
		ShowMultipleFileProperties(pidl,NULL,0);
		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewRightClick(WPARAM wParam,LPARAM lParam)
{ 
	LPITEMIDLIST pidl = NULL;
	POINT *ppt = NULL;
	HTREEITEM hItem;
	HTREEITEM hPrevItem;
	IShellFolder *pShellParentFolder = NULL;
	LPITEMIDLIST pidlRelative = NULL;
	HRESULT hr;

	hItem=(HTREEITEM)wParam;
	ppt=(POINT *)lParam;

	m_bTreeViewRightClick=TRUE;

	hPrevItem = TreeView_GetSelection(m_hTreeView);
	TreeView_SelectItem(m_hTreeView,hItem);
	pidl = m_pMyTreeView->BuildPath(hItem);

	hr = SHBindToParent(pidl,IID_IShellFolder,(void **)&pShellParentFolder,
	(LPCITEMIDLIST *)&pidlRelative);

	if(SUCCEEDED(hr))
	{
		HTREEITEM hParent=TreeView_GetParent(m_hTreeView,hItem);
		/* If we right-click on the "Desktop" item in the treeview, there is no parent. In such case,
		   use "Desktop" as parent item as well, to allow the context menu to be shown. */
		if (!hParent)
			hParent=hItem;

		if (hParent)
		{
			LPITEMIDLIST pidlParent=m_pMyTreeView->BuildPath(hParent);
			if (pidlParent)
			{
				m_bTreeViewOpenInNewTab=FALSE;
				std::list<LPITEMIDLIST> pidlList;
				pidlList.push_back(pidlRelative);
				CFileContextMenuManager fcmm(m_hContainer,pidlParent,pidlList);
				DWORD dwFrom=FROM_TREEVIEW;
				fcmm.ShowMenu(this,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,ppt,
											(DWORD_PTR)(&dwFrom),TRUE,GetKeyState(VK_SHIFT) & 0x80);
				CoTaskMemFree(pidlParent);
			}
		}
		pShellParentFolder->Release();
	}

	/* Don't switch back to the previous folder if the folder that was right-clicked was opened in
	a new tab (i.e. can just keep the selection the same). */
	if(!m_bTreeViewOpenInNewTab)
		TreeView_SelectItem(m_hTreeView,hPrevItem);

	m_bTreeViewRightClick=FALSE;
	CoTaskMemFree(pidl);
}

// Shows the properties dialog for the currently selected treeview item
void Explorerplusplus::OnTreeViewShowFileProperties(void)
{
	HTREEITEM hItem = TreeView_GetSelection(m_hTreeView);
	LPITEMIDLIST pidlDirectory = m_pMyTreeView->BuildPath(hItem);
	ShowMultipleFileProperties(pidlDirectory,NULL,0);
	CoTaskMemFree(pidlDirectory);
}

BOOL Explorerplusplus::OnTreeViewItemExpanding(LPARAM lParam)
{
	NMHDR *nmhdr=(NMHDR *)lParam;
	NMTREEVIEW *pnmtv=(LPNMTREEVIEW)lParam;
	TVITEM *tvItem=&pnmtv->itemNew;
	HTREEITEM *pItem=&tvItem->hItem;

	if(TreeView_GetParent(nmhdr->hwndFrom,*pItem) == NULL)
	{
		return FALSE;
	}

	if(pnmtv->action == TVE_EXPAND)
	{
		LPITEMIDLIST pidl	= NULL;

		pidl = m_pMyTreeView->BuildPath(tvItem->hItem);
		m_pMyTreeView->AddDirectory(tvItem->hItem,pidl);

		CoTaskMemFree(pidl);
	}
	else
	{
		HTREEITEM hSelection = TreeView_GetSelection(m_hTreeView);

		if(hSelection != NULL)
		{
			/* We may collapse multiple levels (not just the parent folder), so we need 
			to search up the tree for the parent item. */
			HTREEITEM hItem = hSelection;

			do 
			{
				hItem = TreeView_GetParent(m_hTreeView,hItem);
			} while (hItem != tvItem->hItem && hItem != NULL);

			if(hItem == tvItem->hItem)
			{
				LPITEMIDLIST pidl	= NULL;

				pidl = m_pMyTreeView->BuildPath(tvItem->hItem);
				BrowseFolder(pidl,SBSP_SAMEBROWSER);

				CoTaskMemFree(pidl);
			}
		}

		m_pMyTreeView->EraseItems(tvItem->hItem);

		SendMessage(nmhdr->hwndFrom,TVM_EXPAND,
		(WPARAM)TVE_COLLAPSE|TVE_COLLAPSERESET,
		(LPARAM)tvItem->hItem);
	}

	return FALSE;
}

void Explorerplusplus::OnTreeViewCopyItemPath(void)
{
	HTREEITEM		hItem;
	LPITEMIDLIST	pidl;
	TCHAR			szFullFileName[MAX_PATH];

	hItem = TreeView_GetSelection(m_hTreeView);

	if(hItem != NULL)
	{
		pidl = m_pMyTreeView->BuildPath(hItem);

		GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);

		CopyTextToClipboard(szFullFileName);

		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewCopyUniversalPaths(void)
{
	HTREEITEM		hItem;
	LPITEMIDLIST	pidl;
	TCHAR			szFullFileName[MAX_PATH];
	UNIVERSAL_NAME_INFO	uni;
	DWORD			dwBufferSize;
	DWORD			dwRet;

	hItem = TreeView_GetSelection(m_hTreeView);

	if(hItem != NULL)
	{
		pidl = m_pMyTreeView->BuildPath(hItem);

		GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);

		dwBufferSize = sizeof(uni);
		dwRet = WNetGetUniversalName(szFullFileName,UNIVERSAL_NAME_INFO_LEVEL,
			(void **)&uni,&dwBufferSize);

		if(dwRet == NO_ERROR)
			CopyTextToClipboard(uni.lpUniversalName);
		else
			CopyTextToClipboard(szFullFileName);

		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewCopy(BOOL bCopy)
{
	IDataObject		*pClipboardDataObject = NULL;
	HTREEITEM		hItem;
	TVITEM			tvItem;
	HRESULT			hr;

	hItem = TreeView_GetSelection(m_hTreeView);

	if(hItem != NULL)
	{
		LPITEMIDLIST pidl = m_pMyTreeView->BuildPath(hItem);

		std::list<std::wstring> FileNameList;
		TCHAR szFullFileName[MAX_PATH];

		GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);

		std::wstring stringFileName(szFullFileName);
		FileNameList.push_back(stringFileName);

		if(bCopy)
		{
			hr = CopyFiles(FileNameList,&pClipboardDataObject);
		}
		else
		{
			hr = CutFiles(FileNameList,&pClipboardDataObject);

			if(SUCCEEDED(hr))
			{
				m_hCutTreeViewItem = hItem;
				m_iCutTabInternal = m_iCurrTabId;

				tvItem.mask			= TVIF_HANDLE|TVIF_STATE;
				tvItem.hItem		= hItem;
				tvItem.state		= TVIS_CUT;
				tvItem.stateMask	= TVIS_CUT;
				TreeView_SetItem(m_hTreeView,&tvItem);
			}
		}

		if(SUCCEEDED(hr))
		{
			m_pClipboardDataObject = pClipboardDataObject;
		}

		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewHolderWindowTimer(void)
{
	LPITEMIDLIST	pidlDirectory = NULL;
	LPITEMIDLIST	pidlCurrentDirectory = NULL;

	pidlDirectory = m_pMyTreeView->BuildPath(g_NewSelectionItem);

	pidlCurrentDirectory = m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

	if (!m_bSelectingTreeViewDirectory && !m_bTreeViewRightClick && !CompareIdls(pidlDirectory,pidlCurrentDirectory))
		BrowseFolder(pidlDirectory,SBSP_SAMEBROWSER);

	CoTaskMemFree(pidlDirectory);

	KillTimer(m_hHolder,0);
}

void Explorerplusplus::OnTreeViewSelChanged(LPARAM lParam)
{
	NMTREEVIEW	*pnmtv = NULL;
	TVITEM		*tvItem = NULL;

	/* Check whether the selection was changed because a new directory
	was browsed to, or if the treeview control is involved in a
	drag and drop operation. */
	if (!m_bSelectingTreeViewDirectory && !m_bTreeViewRightClick && !m_pMyTreeView->QueryDragging())
	{
			pnmtv = (LPNMTREEVIEW)lParam;

			tvItem = &pnmtv->itemNew;

			g_NewSelectionItem = tvItem->hItem;

			// The treeview delay is disabled. For simplicity, just set a timer of length 0
			SetTimer(m_hHolder,0,0,NULL);
	}
	else
	{
		m_bSelectingTreeViewDirectory=false;
	}
}

int Explorerplusplus::OnTreeViewBeginLabelEdit(LPARAM lParam)
{
	HWND		  hEdit;
	NMTVDISPINFO *pdi	= NULL;
	LPITEMIDLIST  pidl	= NULL;

	if(!IsRenamePossible())
		return TRUE;

	pdi	  = (NMTVDISPINFO *)lParam;
	pidl  = m_pMyTreeView->BuildPath(pdi->item.hItem);

	hEdit = TreeView_GetEditControl(m_hTreeView);

	/* Subclass the edit window */
	SetWindowSubclass(hEdit,TreeViewEditProcStub,0,(DWORD_PTR)this);

	/* Save the old filename, in the case that the file
	needs to be renamed. */
	GetDisplayName(pidl,m_OldTreeViewFileName,SHGDN_FORPARSING);

	m_bTreeViewRenaming = TRUE;
	m_bRenamingBeginRename = TRUE;
	
	return FALSE;
}

int Explorerplusplus::OnTreeViewEndLabelEdit(LPARAM lParam)
{
	NMTVDISPINFO	*pdi = NULL;
	TCHAR			NewFileName[MAX_PATH];

	pdi = (NMTVDISPINFO *)lParam;

	m_bTreeViewRenaming = FALSE;

	/* No text was entered, so simply notify
	the control to revert to the previous text. */
	if(pdi->item.pszText == NULL)
		return FALSE;

	/* Build the new filename from the text entered
	and the parent directory component of the old
	filename. */
	StringCchCopy(NewFileName,SIZEOF_ARRAY(NewFileName),m_OldTreeViewFileName);
	PathRemoveFileSpec(NewFileName);

	// Remove leading and trailing spaces in new filename
	std::wstring wText = pdi->item.pszText;
	TrimString(wText,_T(" "));

	BOOL bRes = PathAppend(NewFileName,wText.c_str());

	if(!bRes)
	{
		return FALSE;
	}

	CFileActionHandler::RenamedItem_t RenamedItem;
	RenamedItem.strOldFilename = m_OldTreeViewFileName;
	RenamedItem.strNewFilename = NewFileName;

	std::list<CFileActionHandler::RenamedItem_t> RenamedItemList;
	RenamedItemList.push_back(RenamedItem);
	m_FileActionHandler.RenameFiles(RenamedItemList);

	return TRUE;
}

LRESULT Explorerplusplus::OnTreeViewKeyDown(LPARAM lParam)
{
	NMTVKEYDOWN	*nmtvkd = NULL;

	nmtvkd = (NMTVKEYDOWN *)lParam;

	switch(nmtvkd->wVKey)
	{
	case VK_DELETE:
		OnTreeViewFileDelete();
		break;

	case 'C':
		if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
			OnTreeViewCopy(TRUE);
		break;

	case 'V':
		if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
			OnTreeViewPaste();
		break;

	case 'X':
		if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
			OnTreeViewCopy(FALSE);
		break;
	}

	/* If the ctrl key is down, this key sequence
	is likely a modifier. Stop any other pressed
	key from been used in an incremental search. */
	if(GetKeyState(VK_CONTROL) & 0x80)
		return 1;

	return 0;
}

LRESULT CALLBACK TreeViewHolderProcStub(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer = (Explorerplusplus *)dwRefData;

	return pContainer->TreeViewHolderProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewHolderProc(HWND hwnd,
UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch(msg)
	{
	case WM_NOTIFY:
		return TreeViewHolderWindowNotifyHandler(lParam);
		break;

	case WM_TIMER:
		OnTreeViewHolderWindowTimer();
		break;
	}

	return DefSubclassProc(hwnd,msg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewHolderWindowNotifyHandler(LPARAM lParam)
{
	switch(((LPNMHDR)lParam)->code)
	{
	case TVN_ITEMEXPANDING:
		return OnTreeViewItemExpanding(lParam);
		break;

	case TVN_SELCHANGED:
		OnTreeViewSelChanged(lParam);
		break;

	case TVN_BEGINLABELEDIT:
		OnTreeViewBeginLabelEdit(lParam);
		break;

	case TVN_ENDLABELEDIT:
		OnTreeViewEndLabelEdit(lParam);
		break;

	case TVN_KEYDOWN:
		return OnTreeViewKeyDown(lParam);
		break;

	case TVN_BEGINDRAG:
		/* Forward the message to the treeview for it to handle. */
		SendMessage(m_hTreeView,WM_NOTIFY,0,lParam);
		break;

	case TVN_GETDISPINFO:
		SendMessage(m_hTreeView,WM_NOTIFY,0,lParam);
		break;

	case NM_CLICK:
		OnTreeViewClick();
		break;

	case NM_RCLICK:
		TVHITTESTINFO tvht=m_pMyTreeView->GetHitItem();
		if (tvht.hItem)
			OnTreeViewRightClick((WPARAM)tvht.hItem,(LPARAM)&tvht.pt);
		break;
	}

	return 0;
}

void Explorerplusplus::OnTreeViewSetFileAttributes(void)
{
	HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
	if (!hItem)
		return;

	std::list<SetFileAttributesInfo_t> sfaiList;
	SetFileAttributesInfo_t sfai;

	LPITEMIDLIST pidlItem=m_pMyTreeView->BuildPath(hItem);
	if (GetDisplayName(pidlItem,sfai.szFullFileName,SHGDN_FORPARSING))
	{
		HANDLE hFindFile=FindFirstFile(sfai.szFullFileName,&sfai.wfd);
		if (hFindFile!=INVALID_HANDLE_VALUE)
		{
			FindClose(hFindFile);
			sfaiList.push_back(sfai);
			CSetFileAttributesDialog SetFileAttributesDialog(g_hLanguageModule,
							IDD_SETFILEATTRIBUTES,m_hContainer,sfaiList);
			SetFileAttributesDialog.ShowModalDialog();
		}
	}

	CoTaskMemFree(pidlItem);
}

void Explorerplusplus::OnTreeViewPaste(void)
{
	HTREEITEM hItem;
	LPITEMIDLIST pidl = NULL;
	TCHAR szFullFileName[MAX_PATH + 1];

	hItem = TreeView_GetSelection(m_hTreeView);

	if(hItem != NULL)
	{
		IDataObject *pClipboardObject = NULL;

		HRESULT hr = OleGetClipboard(&pClipboardObject);

		if(hr == S_OK)
		{
			CDropHandler *pDropHandler = CDropHandler::CreateNew();

			pidl = m_pMyTreeView->BuildPath(hItem);

			assert(pidl != NULL);

			GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);

			/* Name must be double NULL terminated. */
			szFullFileName[lstrlen(szFullFileName) + 1] = '\0';

			pDropHandler->CopyClipboardData(pClipboardObject,
						m_hTreeView,szFullFileName,NULL);

			CoTaskMemFree(pidl);

			pDropHandler->Release();
			pClipboardObject->Release();
		}
	}
}

LRESULT CALLBACK TreeViewEditProcStub(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer = (Explorerplusplus *)dwRefData;

	return pContainer->TreeViewEditProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewEditProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	switch(Msg)
	{
	/* Can't pick up tab and return keys properly
	(blocked by edit control using WM_GETDLGMESSAGE).
	So, send custom message instead. */
	case WM_USER_KEYDOWN:
		m_bRenamingBeginRename = FALSE;
		switch(wParam)
		{
		case VK_F2:
			{
				/* Using F2 cycles between:
				   1) file name only
				   2) file name + extension 
				   3) file extension only */

				TCHAR szFileName[MAX_PATH];
				BOOL bExtensionFound = FALSE;
				int i;

				SendMessage(hwnd,WM_GETTEXT,
					(WPARAM)SIZEOF_ARRAY(szFileName),
					(LPARAM)szFileName);

				for(i = lstrlen(szFileName) - 1;i >= 0;i--)
				{
					if(szFileName[i] == '.')
					{
						bExtensionFound = TRUE;
						break;
					}
				}

				if(bExtensionFound)
				{
					if(m_RenamingEditingStage == TREEVIEW_RENAME_FILENAME)
					{
						m_RenamingEditingStage = TREEVIEW_RENAME_ENTIRE;
						SendMessage(hwnd,EM_SETSEL,0,-1);
					}
					else if(m_RenamingEditingStage == TREEVIEW_RENAME_EXTENSION)
					{
						m_RenamingEditingStage = TREEVIEW_RENAME_FILENAME;
						SendMessage(hwnd,EM_SETSEL,0,i);
					}
					else if(m_RenamingEditingStage == TREEVIEW_RENAME_ENTIRE)
					{
						m_RenamingEditingStage = TREEVIEW_RENAME_EXTENSION;
						SendMessage(hwnd,EM_SETSEL,i + 1,lstrlen(szFileName));
					}
				}
			}
			break;
		}
		break;

	case EM_SETSEL:
		{
			if(m_bRenamingBeginRename)
			{
				TCHAR	szFileName[MAX_PATH];
				BOOL	bExtensionFound = FALSE;
				int		i;

				SendMessage(hwnd,WM_GETTEXT,
					(WPARAM)SIZEOF_ARRAY(szFileName),
					(LPARAM)szFileName);

				for(i = lstrlen(szFileName) - 1;i >= 0;i--)
				{
					if(szFileName[i] == '.')
					{
						bExtensionFound = TRUE;
						break;
					}
				}

				/* (wParam represents the lower bound; lParam
				    the upper bound. Modify them so that all the
				    items text is selected, except for any extension) */
				m_RenamingEditingStage = TREEVIEW_RENAME_FILENAME;
	
				if(bExtensionFound)
				{
					wParam = 0;
					lParam = i;
				}
			}
		}
		break;
	}

	return DefSubclassProc(hwnd,Msg,wParam,lParam);
}

void Explorerplusplus::HandleTreeViewSelection(void)
{
	TCHAR	szDirectory[MAX_PATH];
	LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	GetDisplayName(pidlDirectory,szDirectory,SHGDN_FORPARSING);

	bool bNetworkPath=false;
	if (PathIsUNC(szDirectory))
	{
		bNetworkPath=true;
	}
	else
	{
		TCHAR	szRoot[MAX_PATH];
		PathStripToRoot(szRoot);
		UINT uDriveType=GetDriveType(szRoot);
		bNetworkPath=(uDriveType==DRIVE_REMOTE);
	}

	// Do not automatically sync the treeview with network or UNC paths, unless the user has chosen to do so
	if (!bNetworkPath || m_bSynchronizeTreeviewUNCPath)
	{
		HTREEITEM hItem=m_pMyTreeView->LocateItem(pidlDirectory);
		if (hItem)
		{
			// The only case to handle is when the treeview selection is changed by browsing using the listview
			if (TreeView_GetSelection(m_hTreeView)!=hItem)
				m_bSelectingTreeViewDirectory=true;

			SendMessage(m_hTreeView,TVM_SELECTITEM,(WPARAM)TVGN_CARET,(LPARAM)hItem);
		}
	}

	CoTaskMemFree(pidlDirectory);
}

