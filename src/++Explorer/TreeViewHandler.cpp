#include "stdafx.h"
#include "++Explorer.h"
#include "SetFileAttributesDialog.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ShellFileOperations.h"
#include "../Helper/FileContextMenuManager.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"

#define TREEVIEW_FOLDER_OPEN_DELAY	500

LRESULT CALLBACK TreeViewEditProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

// Used to keep track of which item was selected in the treeview control
HTREEITEM	g_NewSelectionItem;

/* The folder of a device driver that a node of the tree shows. NULL for any other node. */
std::shared_ptr<HistoryEntry_t> Explorerplusplus::GetTreeDevicePlace(HTREEITEM hItem) const
{
	std::wstring strPath;

	if (!m_pMyTreeView->GetDevicePath(hItem,strPath))
		return nullptr;

	TCHAR szName[MAX_PATH];
	TVITEM tvItem;
	tvItem.mask=TVIF_TEXT|TVIF_HANDLE;
	tvItem.hItem=hItem;
	tvItem.pszText=szName;
	tvItem.cchTextMax=SIZEOF_ARRAY(szName);

	if (!TreeView_GetItem(m_hTreeView,&tvItem))
		return nullptr;

	NStorage::Location_t Location={m_PhoneDriver.GetProvider()->GetId(),strPath};

	return std::make_shared<HistoryEntry_t>(Location,tvItem.pszText);
}

LRESULT CALLBACK TreeViewSubclassStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus *)dwRefData;
	return pContainer->TreeViewSubclass(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewSubclass(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch (uMsg)
	{
	case WM_SETFOCUS:
		UpdateMainTBButtonStates();
		break;

	case WM_MBUTTONUP:
		{
			TVHITTESTINFO tvht=m_pMyTreeView->GetHitItem();
			if (tvht.hItem)
			{
				auto pPlace=GetTreeDevicePlace(tvht.hItem);
				if (pPlace)
				{
					if (CtrlIsPressed())
					{
						BrowsePlace(*pPlace,SBSP_ABSOLUTE);
						m_pMyTreeView->ToggleNode(tvht.hItem);
					}
					else
						BrowsePlace(*pPlace,SBSP_ABSOLUTE,true,false);
					break;
				}
				LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(tvht.hItem);
				if (CtrlIsPressed())
				{
					BrowseFolder(pidl,SBSP_ABSOLUTE);
					m_pMyTreeView->ToggleNode(tvht.hItem);
				}
				else
					BrowseFolder(pidl,SBSP_ABSOLUTE,true,false);
				CoTaskMemFree(pidl);
			}
			else
				m_pMyTreeView->ToggleSelectedNode();
		}
		break;

	case WM_MOUSEWHEEL:
		if (OnMouseWheel(MOUSEWHEEL_SOURCE_TREEVIEW,wParam,lParam))
			return 0;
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
	HTREEITEM  hItem=TreeView_GetSelection(m_hTreeView);
	TreeView_EditLabel(m_hTreeView,hItem);
}

void Explorerplusplus::OnTreeViewFileDelete(void)
{
	HTREEITEM		hItem, hParentItem;
	LPITEMIDLIST	pidl=NULL;
	HRESULT			hr;

	hItem=TreeView_GetSelection(m_hTreeView);
	if (GetTreeDevicePlace(hItem))
		return;
	hParentItem=TreeView_GetParent(m_hTreeView,hItem);

	// Select the parent item to release the lock and allow deletion
	TreeView_Select(m_hTreeView,hParentItem,TVGN_CARET);

	if (hItem)
	{
		pidl=m_pMyTreeView->BuildPath(hItem);

		if (NShellFileOperations::IsDeletableDeviceItem(pidl))
		{
			/* The shell does not tell this program when it deletes an item inside a device, so such an item is deleted here. */
			std::list<LPITEMIDLIST> pidlList;
			pidlList.push_back(pidl);
			DeleteDeviceItems(pidlList);
		}
		else
			hr=ExecuteActionFromContextMenu(pidl,NULL,0,_T("delete"),CMIC_MASK_SHIFT_DOWN);

		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewClick()
{
	TVHITTESTINFO tvht=m_pMyTreeView->GetHitItem();
	if (tvht.hItem && AltIsPressed() && !GetTreeDevicePlace(tvht.hItem))
	{
		// Alt key pressed
		LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(tvht.hItem);
		ShowMultipleFileProperties(pidl,NULL,0);
		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewRightClick(WPARAM wParam,LPARAM lParam)
{ 
	LPITEMIDLIST pidl=NULL;
	POINT *ppt=NULL;
	HTREEITEM hItem;
	HTREEITEM hPrevItem;
	IShellFolder *pShellParentFolder=NULL;
	LPITEMIDLIST pidlRelative=NULL;
	HRESULT hr;

	hItem=(HTREEITEM)wParam;
	ppt=(POINT *)lParam;

	/* A folder of a device driver has no context menu. */
	if (GetTreeDevicePlace(hItem))
		return;

	m_bTreeViewRightClick=TRUE;

	hPrevItem=TreeView_GetSelection(m_hTreeView);
	TreeView_SelectItem(m_hTreeView,hItem);
	pidl=m_pMyTreeView->BuildPath(hItem);
	hr=SHBindToParent(pidl,IID_IShellFolder,(void **)&pShellParentFolder,(LPCITEMIDLIST *)&pidlRelative);
	if (SUCCEEDED(hr))
	{
		HTREEITEM hParent=TreeView_GetParent(m_hTreeView,hItem);
		/* If we right-click on the "Desktop" item in the treeview, there is no parent. In such case,
		   use "Desktop" as parent item as well, to allow the context menu to be shown. */
		if (!hParent)
			hParent=hItem;

		if (hParent)
		{
			m_bTreeViewOpenInNewTab=FALSE;
			CFCMIdlList idlList;
			idlList.idlParent=m_pMyTreeView->BuildPath(hParent);
			idlList.idlItems.push_back(pidlRelative);
			std::list<CFCMIdlList> idlLists;
			idlLists.push_back(idlList);
			CFileContextMenuManager fcmm(m_hContainer,idlLists);
			DWORD dwFrom=FROM_TREEVIEW;
			fcmm.ShowMenu(this,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,ppt,(DWORD_PTR)(&dwFrom),TRUE,ShiftIsPressed());
			CoTaskMemFree(idlList.idlParent);
		}
		pShellParentFolder->Release();
	}

	/* Don't switch back to the previous folder if the folder that was right-clicked was opened in
	a new tab (i.e. can just keep the selection the same). */
	if (!m_bTreeViewOpenInNewTab)
		TreeView_SelectItem(m_hTreeView,hPrevItem);

	m_bTreeViewRightClick=FALSE;
	CoTaskMemFree(pidl);
}

void Explorerplusplus::OnTreeViewShowFileProperties(void)
{
	HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
	if (GetTreeDevicePlace(hItem))
		return;
	LPITEMIDLIST pidlDirectory=m_pMyTreeView->BuildPath(hItem);
	ShowMultipleFileProperties(pidlDirectory,NULL,0);
	CoTaskMemFree(pidlDirectory);
}

BOOL Explorerplusplus::OnTreeViewItemExpanding(LPARAM lParam)
{
	NMHDR *nmhdr=(NMHDR *)lParam;
	NMTREEVIEW *pnmtv=(LPNMTREEVIEW)lParam;
	TVITEM *tvItem=&pnmtv->itemNew;
	HTREEITEM *pItem=&tvItem->hItem;
	if (!TreeView_GetParent(nmhdr->hwndFrom,*pItem))
		return FALSE;

	if (pnmtv->action==TVE_EXPAND)
	{
		LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(tvItem->hItem);
		m_pMyTreeView->AddDirectory(tvItem->hItem,pidl);
		CoTaskMemFree(pidl);
	}
	else
	{
		HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView);
		if (hSelection)
		{
			// We may collapse multiple levels (not just the parent folder), so we need to search up the tree for the parent item
			HTREEITEM hItem=hSelection;
			do 
			{
				hItem=TreeView_GetParent(m_hTreeView,hItem);
			} while (hItem!=tvItem->hItem && hItem);
			if (hItem==tvItem->hItem)
			{
				LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(tvItem->hItem);
				auto pPlace=GetTreeDevicePlace(tvItem->hItem);
				if (pPlace)
					BrowsePlace(*pPlace,SBSP_SAMEBROWSER);
				else
					BrowseFolder(pidl,SBSP_SAMEBROWSER);
				CoTaskMemFree(pidl);
			}
		}
		m_pMyTreeView->EraseItems(tvItem->hItem);
		SendMessage(nmhdr->hwndFrom,TVM_EXPAND,(WPARAM)TVE_COLLAPSE|TVE_COLLAPSERESET,(LPARAM)tvItem->hItem);
	}
	return FALSE;
}

void Explorerplusplus::OnTreeViewCopyItemPath(void)
{
	HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
	if (hItem && !GetTreeDevicePlace(hItem))
	{
		LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
		TCHAR szFullFileName[MAX_PATH];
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

	hItem=TreeView_GetSelection(m_hTreeView);

	if (hItem && !GetTreeDevicePlace(hItem))
	{
		pidl=m_pMyTreeView->BuildPath(hItem);

		GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);

		dwBufferSize=sizeof(uni);
		dwRet=WNetGetUniversalName(szFullFileName,UNIVERSAL_NAME_INFO_LEVEL,(void **)&uni,&dwBufferSize);

		if (dwRet==NO_ERROR)
			CopyTextToClipboard(uni.lpUniversalName);
		else
			CopyTextToClipboard(szFullFileName);

		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewCopy(bool bCopy)
{
	HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
	if (hItem && !GetTreeDevicePlace(hItem))
	{
		LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
		std::wstring strFileSystemPath;

		if (!GetFileSystemPath(pidl,strFileSystemPath))
		{
			/* A folder inside a device has no file system path, so the clipboard gets the shell data object of the folder in its
			parent instead. A folder can only be cut if the device allows it to be deleted, since a move leaves nothing behind. */
			if (bCopy || NShellFileOperations::IsDeletableDeviceItem(pidl))
			{
				LPITEMIDLIST pidlParent=ILClone(pidl);
				ILRemoveLastID(pidlParent);
				std::list<LPITEMIDLIST> pidlRelativeList;
				pidlRelativeList.push_back(ILClone(ILFindLastID(pidl)));

				IDataObject *pDataObject=NULL;
				HRESULT hrData=NShellFileOperations::CreateDataObjectForItems(pidlParent,pidlRelativeList,&pDataObject,!bCopy);

				if (SUCCEEDED(hrData))
				{
					hrData=OleSetClipboard(pDataObject);

					if (SUCCEEDED(hrData))
					{
						m_pClipboardDataObject=pDataObject;

						if (!bCopy)
						{
							/* Show the folder as cut, and remember where it was cut from so that the folder is refreshed after a paste. */
							ClearCutDeviceState();
							m_bCutFromDevice=true;
							m_pidlCutDeviceDirectory=ILClone(pidlParent);
							m_CutDeviceFolderList.push_back(ILClone(pidl));
							m_hCutTreeViewItem=hItem;
							m_iCutTabInternal=m_iCurrTabId;
							TVITEM tvItem;
							tvItem.mask=TVIF_HANDLE|TVIF_STATE;
							tvItem.hItem=hItem;
							tvItem.state=TVIS_CUT;
							tvItem.stateMask=TVIS_CUT;
							TreeView_SetItem(m_hTreeView,&tvItem);
						}
					}
					else
						pDataObject->Release();
				}

				for each (auto pidlRelative in pidlRelativeList)
					CoTaskMemFree(pidlRelative);
				CoTaskMemFree(pidlParent);
			}

			CoTaskMemFree(pidl);
			return;
		}

		std::list<std::wstring> FileNameList;
		TCHAR szFullFileName[MAX_PATH];
		GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);
		FileNameList.push_back(szFullFileName);
		HRESULT hr;
		IDataObject		*pClipboardDataObject;
		if (bCopy)
			hr=CopyFiles(FileNameList,&pClipboardDataObject);
		else
		{
			hr=CutFiles(FileNameList,&pClipboardDataObject);
			if (SUCCEEDED(hr))
			{
				m_hCutTreeViewItem=hItem;
				m_iCutTabInternal=m_iCurrTabId;
				TVITEM tvItem;
				tvItem.mask=TVIF_HANDLE|TVIF_STATE;
				tvItem.hItem=hItem;
				tvItem.state=TVIS_CUT;
				tvItem.stateMask=TVIS_CUT;
				TreeView_SetItem(m_hTreeView,&tvItem);
			}
		}
		if (SUCCEEDED(hr))
			m_pClipboardDataObject=pClipboardDataObject;
		CoTaskMemFree(pidl);
	}
}

void Explorerplusplus::OnTreeViewHolderWindowTimer(void)
{
	auto pPlace=GetTreeDevicePlace(g_NewSelectionItem);
	LPITEMIDLIST pidlDirectory=m_pMyTreeView->BuildPath(g_NewSelectionItem);
	LPITEMIDLIST pidlCurrentDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	if (!m_bSelectingTreeViewDirectory && !m_bTreeViewRightClick)
	{
		if (pPlace)
		{
			if (!m_pActiveShellBrowser->IsLocationFolder() ||
				lstrcmpi(m_pActiveShellBrowser->QueryCurrentPlace()->Location.strPath.c_str(),pPlace->Location.strPath.c_str())!=0)
				BrowsePlace(*pPlace,SBSP_SAMEBROWSER|SBSP_ABSOLUTE);
		}
		else if (pidlDirectory && !CompareIdls(pidlDirectory,pidlCurrentDirectory))
			BrowseFolder(pidlDirectory,SBSP_SAMEBROWSER);
	}
	CoTaskMemFree(pidlCurrentDirectory);
	CoTaskMemFree(pidlDirectory);
	KillTimer(m_hHolder,0);
}

void Explorerplusplus::OnTreeViewSelChanged(LPARAM lParam)
{
	/* Check whether the selection was changed because a new directory was browsed to, or if the treeview control is involved in a
	drag and drop operation. */
	if (!m_bSelectingTreeViewDirectory && !m_bTreeViewRightClick && !m_pMyTreeView->m_bDragging)
	{
			NMTREEVIEW *pnmtv=(LPNMTREEVIEW)lParam;
			TVITEM *tvItem=&pnmtv->itemNew;
			g_NewSelectionItem=tvItem->hItem;
			// The treeview delay is disabled. For simplicity, just set a timer of length 0
			SetTimer(m_hHolder,0,0,NULL);
	}
	else
		m_bSelectingTreeViewDirectory=false;
}

int Explorerplusplus::OnTreeViewBeginLabelEdit(LPARAM lParam)
{
	if (!IsRenamePossible())
		return TRUE;
	NMTVDISPINFO *pdi=(NMTVDISPINFO*)lParam;
	LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(pdi->item.hItem);
	HWND hEdit=TreeView_GetEditControl(m_hTreeView);
	/* Subclass the edit window */
	SetWindowSubclass(hEdit,TreeViewEditProcStub,0,(DWORD_PTR)this);
	// Save the old filename, in the case that the file needs to be renamed
	GetDisplayName(pidl,m_OldTreeViewFileName,SHGDN_FORPARSING);
	m_bTreeViewRenaming=TRUE;
	m_bRenamingBeginRename=TRUE;
	return FALSE;
}

int Explorerplusplus::OnTreeViewEndLabelEdit(LPARAM lParam)
{
	NMTVDISPINFO	*pdi=NULL;
	TCHAR			NewFileName[MAX_PATH];

	pdi=(NMTVDISPINFO *)lParam;

	m_bTreeViewRenaming=FALSE;

	/* No text was entered, so simply notify
	the control to revert to the previous text. */
	if (!pdi->item.pszText)
		return FALSE;

	/* A folder inside a device has no file system path, so it is renamed through its shell folder. */
	LPITEMIDLIST pidlItem=m_pMyTreeView->BuildPath(pdi->item.hItem);
	std::wstring strFileSystemPath;

	if (!GetFileSystemPath(pidlItem,strFileSystemPath))
	{
		std::wstring strNewName=pdi->item.pszText;
		TrimString(strNewName,_T(" "));
		bool bRenamed=false;
		bool bFailed=strNewName.empty();

		if (!bFailed)
		{
			bFailed=FAILED(NShellFileOperations::RenameItem(pidlItem,strNewName));

			if (!bFailed)
			{
				LPITEMIDLIST pidlParent=ILClone(pidlItem);
				ILRemoveLastID(pidlParent);
				LPITEMIDLIST pidlNewRelative=NULL;

				if (NShellFileOperations::FindChild(pidlParent,strNewName,&pidlNewRelative)==S_OK)
				{
					LPITEMIDLIST pidlNew=ILCombine(pidlParent,pidlNewRelative);
					LPITEMIDLIST pidlCurrent=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
					bool bWasShown=CompareIdls(pidlItem,pidlCurrent);
					bool bParentShown=CompareIdls(pidlParent,pidlCurrent);

					/* A device does not report renamed folders, so the tree, and the list if it shows the folder or the folder
					it is in, are told of the new name here. */
					m_pMyTreeView->RenameItemByPidl(pidlItem,pidlNew);

					if (bWasShown)
						BrowseFolder(pidlNew,SBSP_SAMEBROWSER|SBSP_ABSOLUTE|SBSP_WRITENOHISTORY);
					else if (bParentShown)
						PostMessage(m_hContainer,WM_USER_REFRESHTAB,m_iCurrTabId,0);

					bRenamed=true;
					CoTaskMemFree(pidlCurrent);
					CoTaskMemFree(pidlNew);
					CoTaskMemFree(pidlNewRelative);
				}
				else
				{
					/* The folder was renamed, but its new name could not be found, so the folder it is in is read again. */
					m_pMyTreeView->RefreshItemByPidl(pidlParent);
				}

				CoTaskMemFree(pidlParent);
			}
		}

		if (bFailed)
			MessageBox(m_hContainer,_T("The specified file could not be renamed"),PPE_PROGRAM_NAME,MB_ICONWARNING|MB_OK);

		CoTaskMemFree(pidlItem);

		return bRenamed ? TRUE : FALSE;
	}

	CoTaskMemFree(pidlItem);

	/* Build the new filename from the text entered
	and the parent directory component of the old
	filename. */
	StringCchCopy(NewFileName,SIZEOF_ARRAY(NewFileName),m_OldTreeViewFileName);
	PathRemoveFileSpec(NewFileName);

	// Remove leading and trailing spaces in new filename
	std::wstring wText=pdi->item.pszText;
	TrimString(wText,_T(" "));

	BOOL bRes=PathAppend(NewFileName,wText.c_str());

	if (!bRes)
	{
		return FALSE;
	}

	CFileActionHandler::RenamedItem_t RenamedItem;
	RenamedItem.strOldFilename=m_OldTreeViewFileName;
	RenamedItem.strNewFilename=NewFileName;

	std::list<CFileActionHandler::RenamedItem_t> RenamedItemList;
	RenamedItemList.push_back(RenamedItem);
	m_FileActionHandler.RenameFiles(RenamedItemList);

	return TRUE;
}

LRESULT Explorerplusplus::OnTreeViewKeyDown(LPARAM lParam)
{
	NMTVKEYDOWN	*nmtvkd=(NMTVKEYDOWN *)lParam;
	switch (nmtvkd->wVKey)
	{
		case VK_DELETE:
			OnTreeViewFileDelete();
		break;

		case 'C':
			if (CtrlIsPressed())
				OnTreeViewCopy(true);
		break;

		case 'V':
			if (CtrlIsPressed())
				OnTreeViewPaste();
		break;

		case 'X':
			if (CtrlIsPressed())
				OnTreeViewCopy(false);
		break;

		case VK_BACK:
			if (CtrlIsPressed())
				NavigateToTreeRoot();
			/* MICHELE : for some reason VK_BACK nel treeview funziona gia'. Se si usa NavigateUp(), si sale di due livelli.
			             Da capire perche'.
			else
				NavigateUp();*/
		break;
	}

	// If the ctrl key is down, this key sequence is likely a modifier. Stop any other pressed key from been used in an incremental search
	if (CtrlIsPressed())
		return 1;

	return 0;
}

LRESULT CALLBACK TreeViewHolderProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus*)dwRefData;
	return pContainer->TreeViewHolderProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewHolderProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch (msg)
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
	switch (((LPNMHDR)lParam)->code)
	{
	case TVN_ITEMEXPANDING:
		return OnTreeViewItemExpanding(lParam);
		break;

	case TVN_SELCHANGED:
		OnTreeViewSelChanged(lParam);
		break;

	case TVN_BEGINLABELEDIT:
		/* Returning TRUE stops the edit. */
		if (GetTreeDevicePlace(((NMTVDISPINFO *)lParam)->item.hItem))
			return TRUE;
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
	if (!hItem || GetTreeDevicePlace(hItem))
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
			CSetFileAttributesDialog::GetClassInstance(g_hLanguageModule,IDD_SETFILEATTRIBUTES,m_hContainer,sfaiList).ShowModalDialog();
		}
	}
	CoTaskMemFree(pidlItem);
}

void Explorerplusplus::OnTreeViewPaste(void)
{
	HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
	if (hItem && !GetTreeDevicePlace(hItem))
	{
		IDataObject *pClipboardObject;
		if (OleGetClipboard(&pClipboardObject)==S_OK)
		{
			LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
			std::wstring strFileSystemPath;

			if (!GetFileSystemPath(pidl,strFileSystemPath))
			{
				/* A folder inside a device has no file system path, so the items are pasted through its shell folder, as long as
				the device allows items to be created in it. */
				if (NShellFileOperations::IsFolderWritable(pidl))
				{
					if (IsPasteIntoCutSource(pidl))
					{
						/* Moving items into the folder they are already in changes nothing, so the cut is simply ended. */
						OleSetClipboard(NULL);
						ClearCutDeviceState();
						CoTaskMemFree(pidl);
						pClipboardObject->Release();
						return;
					}

					HRESULT hrPaste=NShellFileOperations::TransferDataObject(m_hContainer,pClipboardObject,pidl,NULL);

					if (FAILED(hrPaste))
						MessageBox(m_hContainer,_T("The items could not be pasted"),PPE_PROGRAM_NAME,MB_ICONERROR|MB_OK);
					else
						OnDeviceCutPasted();

					/* A device does not report new items, so the node of the tree is refreshed, and so is the list if it shows the folder that
					was pasted into. */
					m_pMyTreeView->RefreshItemByPidl(pidl);
					LPITEMIDLIST pidlCurrent=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

					if (CompareIdls(pidl,pidlCurrent))
						RefreshCurrentTab();

					CoTaskMemFree(pidlCurrent);
				}

				CoTaskMemFree(pidl);
				pClipboardObject->Release();
				return;
			}

			CDropHandler *pDropHandler=CDropHandler::CreateNew();
			TCHAR szFullFileName[MAX_PATH+1];
			GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);
			pDropHandler->CopyClipboardData(pClipboardObject,m_hTreeView,szFullFileName,NULL);
			/* Items cut inside a device are moved by the copy above, which leaves a stale folder behind. */
			OnDeviceCutPasted();
			CoTaskMemFree(pidl);
			pDropHandler->Release();
			pClipboardObject->Release();
		}
	}
}

LRESULT CALLBACK TreeViewEditProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus*)dwRefData;
	return pContainer->TreeViewEditProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::TreeViewEditProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	switch (Msg)
	{
	/* Can't pick up tab and return keys properly
	(blocked by edit control using WM_GETDLGMESSAGE).
	So, send custom message instead. */
	case WM_USER_KEYDOWN:
		m_bRenamingBeginRename=FALSE;
		switch (wParam)
		{
		case VK_F2:
			{
				/* Using F2 cycles between:
				   1) file name only
				   2) file name+extension 
				   3) file extension only */

				TCHAR szFileName[MAX_PATH];
				BOOL bExtensionFound=FALSE;
				int i;

				SendMessage(hwnd,WM_GETTEXT,
					(WPARAM)SIZEOF_ARRAY(szFileName),
					(LPARAM)szFileName);

				for (i=lstrlen(szFileName)-1; i>=0; i--)
				{
					if (szFileName[i]=='.')
					{
						bExtensionFound=TRUE;
						break;
					}
				}

				if (bExtensionFound)
				{
					if (m_RenamingEditingStage==TREEVIEW_RENAME_FILENAME)
					{
						m_RenamingEditingStage=TREEVIEW_RENAME_ENTIRE;
						SendMessage(hwnd,EM_SETSEL,0,-1);
					}
					else if (m_RenamingEditingStage==TREEVIEW_RENAME_EXTENSION)
					{
						m_RenamingEditingStage=TREEVIEW_RENAME_FILENAME;
						SendMessage(hwnd,EM_SETSEL,0,i);
					}
					else if (m_RenamingEditingStage==TREEVIEW_RENAME_ENTIRE)
					{
						m_RenamingEditingStage=TREEVIEW_RENAME_EXTENSION;
						SendMessage(hwnd,EM_SETSEL,i+1,lstrlen(szFileName));
					}
				}
			}
			break;
		}
		break;

	case EM_SETSEL:
		{
			if (m_bRenamingBeginRename)
			{
				TCHAR	szFileName[MAX_PATH];
				BOOL	bExtensionFound=FALSE;
				int		i;

				SendMessage(hwnd,WM_GETTEXT,
					(WPARAM)SIZEOF_ARRAY(szFileName),
					(LPARAM)szFileName);

				for (i=lstrlen(szFileName)-1; i>=0; i--)
				{
					if (szFileName[i]=='.')
					{
						bExtensionFound=TRUE;
						break;
					}
				}

				/* (wParam represents the lower bound; lParam
				    the upper bound. Modify them so that all the
				    items text is selected, except for any extension) */
				m_RenamingEditingStage=TREEVIEW_RENAME_FILENAME;
	
				if (bExtensionFound)
				{
					wParam=0;
					lParam=i;
				}
			}
		}
		break;
	}

	return DefSubclassProc(hwnd,Msg,wParam,lParam);
}

void Explorerplusplus::HandleTreeViewSelection(void)
{
	if (m_pActiveShellBrowser->IsLocationFolder())
	{
		HTREEITEM hDeviceItem=m_pMyTreeView->LocateDeviceFolder(m_pActiveShellBrowser->QueryCurrentPlace()->Location.strPath);

		if (hDeviceItem && TreeView_GetSelection(m_hTreeView)!=hDeviceItem)
		{
			m_bSelectingTreeViewDirectory=true;
			SendMessage(m_hTreeView,TVM_SELECTITEM,(WPARAM)TVGN_CARET,(LPARAM)hDeviceItem);
		}

		return;
	}

	TCHAR	szDirectory[MAX_PATH];
	LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	GetDisplayName(pidlDirectory,szDirectory,SHGDN_FORPARSING);

	bool bNetworkPath=false;
	if (PathIsUNC(szDirectory))
		bNetworkPath=true;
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
		HTREEITEM hItem=NULL;
		HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView);
		if (hSelection)
		{
			/* A device is shown twice in the tree (under This PC, and directly under the Desktop node). If the selected item is already
			this folder, it stays selected, so that the selection does not jump from one of them to the other. */
			LPITEMIDLIST pidlSelection=m_pMyTreeView->BuildPath(hSelection);
			if (CompareIdls(pidlSelection,pidlDirectory))
				hItem=hSelection;
			CoTaskMemFree(pidlSelection);
		}
		if (!hItem)
			hItem=m_pMyTreeView->LocateItemForSelection(pidlDirectory,FALSE);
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

