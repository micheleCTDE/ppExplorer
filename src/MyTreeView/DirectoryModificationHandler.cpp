#include "stdafx.h"
#include "MyTreeView.h"
#include "../Helper/Helper.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"

#define DIRECTORYMODIFIED_TIMER_ID		0
#define DIRECTORYMODIFIED_TIMER_ELAPSE	500

static int CALLBACK SortRootChildrenStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);

void CMyTreeView::DirectoryAltered(void)
{
	EnterCriticalSection(&m_cs);
	KillTimer(m_hTreeView,0);
	/* Three basic situations to watch out for:
	-File is created, then renamed. Both notifications come in at the same time.
	-File is renamed twice in a row. Both notifications come in at the same time.
	-File created or renamed, and then deleted. Both notifications come in at the same time.
	These situations may also happen multiple times in one run. e.g. 5 files are created and renamed
	before the first notification comes in. Therefore, need to keep track of ALL events.
	Notifications: Created, Created, Renamed,	Renamed
	In this case, need to remember that the first two notifications referred to files that didn't exist. */
	for each (auto af in m_AlteredList)
	{
		switch (af.dwAction)
		{
			case FILE_ACTION_ADDED:
				DirectoryAlteredAddFile(af.szFileName);
				break;

			case FILE_ACTION_REMOVED:
				DirectoryAlteredRemoveFile(af.szFileName);
				break;

			case FILE_ACTION_RENAMED_OLD_NAME:
				/* Store the old name. Since FILE_ACTION_RENAMED_OLD_NAME/FILE_ACTION_RENAMED_NEW_NAME
				always come in in pairs, we only need to be able to store one old filename. */
				StringCchCopy(m_szAlteredOldFileName,SIZEOF_ARRAY(m_szAlteredOldFileName),af.szFileName);
				break;

			case FILE_ACTION_RENAMED_NEW_NAME:
				DirectoryAlteredRenameFile(af.szFileName);
				break;
		}
	}
	m_AlteredList.clear();
	LeaveCriticalSection(&m_cs);
}

// TODO: Will have to change this. If AddItem() fails for some reason, then add the item to the tracking list
void CMyTreeView::DirectoryAlteredAddFile(TCHAR *szFullFileName)
{
	// We'll use this as a test to check whether or not 	the file actually exists
	LPITEMIDLIST pidlComplete;
	if (SUCCEEDED(GetIdlFromParsingName(szFullFileName,&pidlComplete)))
	{
		AddItem(szFullFileName);
		CoTaskMemFree(pidlComplete);
	}
	else
	{
		// The file doesn't exist, so keep a record of it
		AlteredFile_t af;
		StringCchCopy(af.szFileName,SIZEOF_ARRAY(af.szFileName),szFullFileName);
		af.dwAction=FILE_ACTION_ADDED;
		m_AlteredTrackingList.push_back(af);
	}
}

void CMyTreeView::DirectoryAlteredRemoveFile(TCHAR *szFullFileName)
{
	NoteRemovedPath(szFullFileName);
	TCHAR szParent[MAX_PATH];
	StringCchCopy(szParent,SIZEOF_ARRAY(szParent),szFullFileName);
	PathRemoveFileSpec(szParent);
	HTREEITEM hItem=LocateOldItem(szFullFileName);
	if (hItem)
		RemoveItem(hItem);
	/* The parent item should be updated (if it is in the tree), regardless of whether the
	   actual item was found. For example, the number of children may need to be set to 0
	   to remove the "+" sign from the tree. The update should be done after the removal. */
	HTREEITEM hParent=LocateExistingItem(szParent);
	UpdateParent(hParent);

	if (!hItem)
	{
		// The file does not currently exist within the treeview. It should appear in the tracking list however
		for (auto itr=m_AlteredTrackingList.begin(); itr!=m_AlteredTrackingList.end(); itr++)
		{
			if (lstrcmp(szFullFileName,itr->szFileName)==0)
			{
				/* Found the deleted item. Remove it from the tracking list. */
				/* TODO: May need to do this multiple times.
				e.g.
				Created
				Renamed
				Removed

				Both the created and renamed notifications need to
				be removed from the queue. */
				m_AlteredTrackingList.erase(itr);
				break;
			}
		}
	}
}

void CMyTreeView::DirectoryAlteredRenameFile(TCHAR *szFullFileName)
{
	NoteRemovedPath(m_szAlteredOldFileName);
	HTREEITEM hItem=LocateOldItem(m_szAlteredOldFileName);
	if (hItem)
	{
		RenameItem(hItem,szFullFileName);
		// Notify the parent that the selected item (or one of its ancestors) has been renamed
		HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView);
		if (hSelection==hItem)
		{
			TVITEM tvSelected;
			tvSelected.mask=TVIF_PARAM;
			tvSelected.hItem= hSelection;
			BOOL bRes=TreeView_GetItem(m_hTreeView,&tvSelected);
			HWND hContainer=GetParent(m_hTreeView);
			if (bRes && hContainer)
			{
				NMTREEVIEW nmtv;
				nmtv.hdr.code=TVN_SELCHANGED;
				nmtv.action=TVC_UNKNOWN;
				nmtv.itemNew=tvSelected;
				SendMessage(hContainer,WM_NOTIFY,0,(LPARAM)(&nmtv));
			}
		}
		SortChildren(TreeView_GetParent(m_hTreeView,hItem));	// Sort treeview items after rename
	}
	else
	{
		bool bFound=false;
		// Search through the queue of file additions and modifications for this file
		for (auto itr=m_AlteredTrackingList.begin(); itr!=m_AlteredTrackingList.end(); itr++)
		{
			if (lstrcmp(m_szAlteredOldFileName,itr->szFileName)==0)
			{
				StringCchCopy(itr->szFileName,SIZEOF_ARRAY(itr->szFileName),szFullFileName);
				for (auto itrAltered=m_AlteredList.begin(); itrAltered!=m_AlteredList.end(); itrAltered++)
				{
					if (itrAltered->dwAction==FILE_ACTION_RENAMED_NEW_NAME && lstrcmp(itrAltered->szFileName,szFullFileName)==0)
					{
						m_AlteredList.insert(++itrAltered,*itr);
						break;
					}
				}
				m_AlteredTrackingList.erase(itr);
				bFound=true;
				break;
			}
		}

		/* This may happen if a file has beenb renamed twice in a row, or renamed then deleted.
		e.g. "1.txt (Existing file) -> 2.txt" and then "2.txt -> 3.txt"
		Notifications:
		old name/new name-1.txt/2.txt
		old name/new name-2.txt/3.txt
		Need to remember the original filename.
		e.g. Need to be able to go from 1.txt to 3.txt. */
		if (!bFound)
		{
			// TODO: Change the filename on the renamed action and push it back into the queue
		}

		/* A listing that is running may not add the folder under its new name. It is added here, which does nothing unless its
		parent is shown expanded or is being listed. */
		if (!bFound && !m_PendingListings.empty())
			AddItem(szFullFileName);
	}
}

void CMyTreeView::DirectoryAlteredCallback(TCHAR *szFileName,DWORD dwAction,void *pData)
{
	TVDirectoryAltered_t *pDirectoryAltered=(TVDirectoryAltered_t*)pData;
	CMyTreeView *pMyTreeView=(CMyTreeView*)pDirectoryAltered->pMyTreeView;
	TCHAR	szFullFileName[MAX_PATH];
	StringCchCopy(szFullFileName,MAX_PATH,pDirectoryAltered->szPath);
	PathAppend(szFullFileName,szFileName);
	pMyTreeView->DirectoryModified(dwAction,szFullFileName);
}

void CMyTreeView::DirectoryModified(DWORD dwAction,TCHAR *szFullFileName)
{
	EnterCriticalSection(&m_cs);
	SetTimer(m_hTreeView,DIRECTORYMODIFIED_TIMER_ID,DIRECTORYMODIFIED_TIMER_ELAPSE,NULL);
	AlteredFile_t af;
	StringCchCopy(af.szFileName,SIZEOF_ARRAY(af.szFileName),szFullFileName);
	af.dwAction=dwAction;
	m_AlteredList.push_back(af);
	LeaveCriticalSection(&m_cs);
}

void CMyTreeView::AddItem(TCHAR *szFullFileName)
{
	if (PathIsRoot(szFullFileName))
	{
		// Added item is a drive
		LPITEMIDLIST pidlMyComputer;
		if (SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlMyComputer)==S_OK)
		{
			HTREEITEM	hMyComputer=LocateExistingItem(pidlMyComputer);
			if (hMyComputer)
				AddItemInternal(hMyComputer,szFullFileName);
			CoTaskMemFree(pidlMyComputer);
		}
	}
	else
	{
		TCHAR szDirectory[MAX_PATH];
		StringCchCopy(szDirectory,MAX_PATH,szFullFileName);
		PathRemoveFileSpec(szDirectory);
		HTREEITEM hParent=LocateExistingItem(szDirectory);
		// If this items' parent isn't currently shown on the treeview and the item is not on the desktop, exit without doing anything further
		if (!hParent)
			return;
		AddItemInternal(hParent,szFullFileName);
	}
}

void CMyTreeView::AddItemInternal(HTREEITEM hParent,TCHAR *szFullFileName)
{
	LPITEMIDLIST pidlComplete;
	if (!SUCCEEDED(GetIdlFromParsingName(szFullFileName,&pidlComplete)))
		return;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_CHILDREN|TVIF_STATE;
	tvItem.hItem=hParent;
	if (TreeView_GetItem(m_hTreeView,&tvItem))
	{
		SHFILEINFO shfi;
		IShellFolder *pShellFolder;
		LPITEMIDLIST pidlRelative;
		SHGetFileInfo(szFullFileName,NULL,&shfi,sizeof(shfi),SHGFI_SYSICONINDEX);
		if (SUCCEEDED(SHBindToParent(pidlComplete,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative)))
		{
			SFGAOF Attributes=SFGAO_HASSUBFOLDER|SFGAO_FOLDER|SFGAO_STREAM;
			if (SUCCEEDED(pShellFolder->GetAttributesOf(1,(LPCITEMIDLIST *)&pidlRelative,&Attributes)))
			{
				if ((Attributes & SFGAO_FOLDER) && !(Attributes & SFGAO_STREAM))
				{
					// Indicate that the parent item now has children
					tvItem.mask=TVIF_CHILDREN;
					tvItem.hItem=hParent;
					tvItem.cChildren=1;
					TreeView_SetItem(m_hTreeView,&tvItem);
					// Only insert the item if the parent node is expanded
					if ((tvItem.state & TVIS_EXPANDED) || IsListingPending(hParent))
					{
						TCHAR szDisplayName[MAX_PATH];
						if (PathIsRoot(szFullFileName) && !PathIsUNC(szFullFileName))
							StringCchPrintf(szDisplayName,SIZEOF_ARRAY(szDisplayName),_T("%.2s"),szFullFileName);
						else
							GetDisplayName(szFullFileName,szDisplayName,SHGDN_NORMAL);
						// Hides "$RECYCLE.BIN" and "System Volume Information" folder
						bool bSkipItem=false;
						if (lstrcmpi(szDisplayName,_T("$RECYCLE.BIN"))==0 || lstrcmpi(szDisplayName,_T("RECYCLER"))==0 || lstrcmpi(szDisplayName,_T("RECYCLE BIN"))==0)
							bSkipItem=true;
						if (lstrcmpi(szDisplayName,_T("System Volume Information"))==0)
							bSkipItem=true;
						if (!bSkipItem)
						{
							int iItemId=GenerateUniqueItemId();
							m_pItemInfo[iItemId].pidl=ILClone(pidlComplete);
							m_pItemInfo[iItemId].pridl=ILClone(pidlRelative);
							tvItem.mask=TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE|TVIF_PARAM|TVIF_CHILDREN;
							tvItem.pszText=szDisplayName;
							tvItem.iImage=shfi.iIcon;
							tvItem.iSelectedImage=shfi.iIcon;
							tvItem.lParam=(LPARAM)iItemId;
							// If we copy or drop an item which has subfolders
							int nChildren=0;
							if (Attributes & SFGAO_HASSUBFOLDER)
								nChildren=1;
							tvItem.cChildren=nChildren;
							if (hParent)
							{
								TVINSERTSTRUCT tvis;
								tvis.hParent=hParent;
								tvis.hInsertAfter=TVI_FIRST;
								tvis.itemex=tvItem;
								TreeView_InsertItem(m_hTreeView,&tvis);
								SortChildren(hParent);	// Sort treeview items after adding the item
							}
						}
					}
				}
			}
			pShellFolder->Release();
		}
	}
	CoTaskMemFree(pidlComplete);
}

/* Adds a folder to the tree, if its parent is shown on it. This is the equivalent of AddItem() for an item with no file system path. */
void CMyTreeView::AddItemByPidl(LPITEMIDLIST pidlComplete)
{
	m_hLocateScope=NULL;
	AddItemByPidlInternal(pidlComplete);

	// A device is shown under the Desktop node too, so the folder is added there as well
	HTREEITEM hAlias=FindDeviceAlias(pidlComplete);
	if (hAlias)
	{
		m_hLocateScope=hAlias;
		AddItemByPidlInternal(pidlComplete);
		m_hLocateScope=NULL;
	}
}

void CMyTreeView::AddItemByPidlInternal(LPITEMIDLIST pidlComplete)
{
	LPITEMIDLIST pidlParent=ILClone(pidlComplete);
	ILRemoveLastID(pidlParent);
	HTREEITEM hParent=LocateExistingItem(pidlParent);
	CoTaskMemFree(pidlParent);

	// If the parent of the item isn't currently shown on the treeview, there is nothing to update
	if (!hParent)
		return;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_CHILDREN|TVIF_STATE;
	tvItem.hItem=hParent;
	if (!TreeView_GetItem(m_hTreeView,&tvItem))
		return;
	bool bParentExpanded=((tvItem.state & TVIS_EXPANDED)!=0);

	IShellFolder *pShellFolder;
	LPCITEMIDLIST pidlRelative;
	if (FAILED(SHBindToParent(pidlComplete,IID_IShellFolder,(void **)&pShellFolder,&pidlRelative)))
		return;

	SFGAOF Attributes=SFGAO_HASSUBFOLDER|SFGAO_FOLDER|SFGAO_STREAM;
	HRESULT hr=pShellFolder->GetAttributesOf(1,&pidlRelative,&Attributes);
	pShellFolder->Release();

	if (FAILED(hr) || !(Attributes & SFGAO_FOLDER) || (Attributes & SFGAO_STREAM))
		return;

	// Indicate that the parent item now has children
	tvItem.mask=TVIF_CHILDREN;
	tvItem.hItem=hParent;
	tvItem.cChildren=1;
	TreeView_SetItem(m_hTreeView,&tvItem);

	// Only insert the item if the parent node is expanded, and the item is not in it already
	if ((!bParentExpanded && !IsListingPending(hParent)) || LocateExistingItem(pidlComplete))
		return;

	TCHAR szDisplayName[MAX_PATH];
	if (!GetDisplayName(pidlComplete,szDisplayName,SHGDN_NORMAL))
		return;

	SHFILEINFO shfi;
	SHGetFileInfo((LPCTSTR)pidlComplete,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_SYSICONINDEX);

	int iItemId=GenerateUniqueItemId();
	m_pItemInfo[iItemId].pidl=ILClone(pidlComplete);
	m_pItemInfo[iItemId].pridl=ILClone(pidlRelative);
	tvItem.mask=TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE|TVIF_PARAM|TVIF_CHILDREN;
	tvItem.pszText=szDisplayName;
	tvItem.iImage=shfi.iIcon;
	tvItem.iSelectedImage=shfi.iIcon;
	tvItem.lParam=(LPARAM)iItemId;
	tvItem.cChildren=((Attributes & SFGAO_HASSUBFOLDER) ? 1 : 0);

	TVINSERTSTRUCT tvis;
	tvis.hParent=hParent;
	tvis.hInsertAfter=TVI_FIRST;
	tvis.itemex=tvItem;
	TreeView_InsertItem(m_hTreeView,&tvis);
	SortChildren(hParent);	// Sort treeview items after adding the item
}

/* Removes a folder from the tree, if it is shown on it. This is the equivalent of DirectoryAlteredRemoveFile() for an item with
no file system path. */
void CMyTreeView::RemoveItemByPidl(LPITEMIDLIST pidlComplete)
{
	NoteRemovedItem(pidlComplete);

	m_hLocateScope=NULL;
	RemoveItemByPidlInternal(pidlComplete);

	// A device is shown under the Desktop node too, so the folder is removed there as well
	HTREEITEM hAlias=FindDeviceAlias(pidlComplete);
	if (hAlias)
	{
		m_hLocateScope=hAlias;
		RemoveItemByPidlInternal(pidlComplete);
		m_hLocateScope=NULL;
	}
}

void CMyTreeView::RemoveItemByPidlInternal(LPITEMIDLIST pidlComplete)
{
	HTREEITEM hItem=LocateExistingItem(pidlComplete);
	if (hItem)
		RemoveItem(hItem);

	LPITEMIDLIST pidlParent=ILClone(pidlComplete);
	ILRemoveLastID(pidlParent);
	HTREEITEM hParent=LocateExistingItem(pidlParent);
	CoTaskMemFree(pidlParent);

	if (hParent)
	{
		/* If the parent has no folders left, it no longer has an expander. This is read from the nodes in the tree, because a
		device may not report whether a folder has subfolders. */
		TVITEMEX tvItem;
		tvItem.mask=TVIF_STATE;
		tvItem.hItem=hParent;
		if (TreeView_GetItem(m_hTreeView,&tvItem) && (tvItem.state & TVIS_EXPANDED) && !TreeView_GetChild(m_hTreeView,hParent))
		{
			tvItem.mask=TVIF_CHILDREN;
			tvItem.hItem=hParent;
			tvItem.cChildren=0;
			TreeView_SetItem(m_hTreeView,&tvItem);
			TreeView_Expand(m_hTreeView,hParent,TVE_COLLAPSE);
		}
	}
}

/* Makes the folders shown under a node of the tree match the folders that the shell has in it now. This is for a node such as This PC,
whose children (for example a phone) appear and disappear without any directory monitor reporting it. Only items with no file system
path are ever removed, so drives, and the expanded state of the other nodes, are left alone. */
void CMyTreeView::SynchronizeItemByPidl(LPITEMIDLIST pidl)
{
	m_hLocateScope=NULL;
	SynchronizeItemByPidlInternal(pidl);

	// A device is shown under the Desktop node too, so its folders are made to match there as well
	HTREEITEM hAlias=FindDeviceAlias(pidl);
	if (hAlias)
	{
		m_hLocateScope=hAlias;
		SynchronizeItemByPidlInternal(pidl);
		m_hLocateScope=NULL;
	}

	// The devices that This PC lists are shown under the Desktop node as well
	LPITEMIDLIST pidlDrives=NULL;
	if (SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
	{
		if (ILIsEqual(pidlDrives,pidl))
		{
			SynchronizeDesktopDevices(TreeView_GetRoot(m_hTreeView));
			RefreshDevices();
		}
		CoTaskMemFree(pidlDrives);
	}
}

void CMyTreeView::SynchronizeItemByPidlInternal(LPITEMIDLIST pidl)
{
	HTREEITEM hParent=LocateExistingItem(pidl);
	if (!hParent)
		return;

	IShellFolder *pShellFolder=NULL;
	if (FAILED(SHBindToObject(NULL,pidl,NULL,IID_PPV_ARGS(&pShellFolder))))
		return;

	bool bEnumerated=false;
	std::list<LPITEMIDLIST> pidlCurrentList;
	IEnumIDList *pEnumIDList=NULL;
	if (SUCCEEDED(pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnumIDList)) && pEnumIDList)
	{
		bEnumerated=true;
		LPITEMIDLIST pidlChild=NULL;
		while (pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
		{
			pidlCurrentList.push_back(ILCombine(pidl,pidlChild));
			CoTaskMemFree(pidlChild);
		}
		pEnumIDList->Release();
	}
	pShellFolder->Release();

	if (bEnumerated)
	{
		// Remove the items that are no longer in the folder
		HTREEITEM hChild=TreeView_GetChild(m_hTreeView,hParent);
		while (hChild)
		{
			HTREEITEM hNext=TreeView_GetNextSibling(m_hTreeView,hChild);	// The item may be removed below

			TVITEMEX tvItem;
			tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
			tvItem.hItem=hChild;
			if (TreeView_GetItem(m_hTreeView,&tvItem))
			{
				LPCITEMIDLIST pidlItem=m_pItemInfo[(int)tvItem.lParam].pidl;
				TCHAR szPath[MAX_PATH];
				if (pidlItem && !SHGetPathFromIDList(pidlItem,szPath))
				{
					bool bPresent=false;
					for (auto itr=pidlCurrentList.begin(); itr!=pidlCurrentList.end() && !bPresent; itr++)
						bPresent=(ILIsEqual(*itr,pidlItem)!=FALSE);
					if (!bPresent)
						RemoveItem(hChild);
				}
			}

			hChild=hNext;
		}

		// Add the items that are not in the tree yet (items that are already there are left as they are)
		for (auto itr=pidlCurrentList.begin(); itr!=pidlCurrentList.end(); itr++)
			AddItemByPidlInternal(*itr);
	}

	for (auto itr=pidlCurrentList.begin(); itr!=pidlCurrentList.end(); itr++)
		CoTaskMemFree(*itr);
}

/* Renames a folder in the tree, if it is shown on it. This is the equivalent of DirectoryAlteredRenameFile() for an item with
no file system path. */
void CMyTreeView::RenameItemByPidl(LPITEMIDLIST pidlOld,LPITEMIDLIST pidlNew)
{
	NoteRemovedItem(pidlOld);

	m_hLocateScope=NULL;
	RenameItemByPidlInternal(pidlOld,pidlNew);

	// A device is shown under the Desktop node too, so the folder is renamed there as well
	HTREEITEM hAlias=FindDeviceAlias(pidlOld);
	if (hAlias)
	{
		m_hLocateScope=hAlias;
		RenameItemByPidlInternal(pidlOld,pidlNew);
		m_hLocateScope=NULL;
	}

	// A listing that is running may not add the folder under its new name (this does nothing if it is there already)
	if (!m_PendingListings.empty())
		AddItemByPidl(pidlNew);
}

void CMyTreeView::RenameItemByPidlInternal(LPITEMIDLIST pidlOld,LPITEMIDLIST pidlNew)
{
	HTREEITEM hItem=LocateExistingItem(pidlOld);
	if (!hItem)
		return;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
	tvItem.hItem=hItem;
	if (!TreeView_GetItem(m_hTreeView,&tvItem))
		return;

	TCHAR szDisplayName[MAX_PATH];
	if (!GetDisplayName(pidlNew,szDisplayName,SHGDN_NORMAL))
		return;

	ItemInfo_t *pItemInfo=&m_pItemInfo[(int)tvItem.lParam];
	CoTaskMemFree(pItemInfo->pidl);
	CoTaskMemFree(pItemInfo->pridl);
	pItemInfo->pidl=ILClone(pidlNew);
	pItemInfo->pridl=ILClone(ILFindLastID(pidlNew));

	SHFILEINFO shfi;
	SHGetFileInfo((LPCTSTR)pidlNew,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_SYSICONINDEX);
	tvItem.mask=TVIF_HANDLE|TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE;
	tvItem.hItem=hItem;
	tvItem.pszText=szDisplayName;
	tvItem.iImage=shfi.iIcon;
	tvItem.iSelectedImage=shfi.iIcon;
	TreeView_SetItem(m_hTreeView,&tvItem);
	UpdateChildren(hItem,pItemInfo->pidl);
	SortChildren(TreeView_GetParent(m_hTreeView,hItem));	// Sort treeview items after rename
}

/* Refreshes a node of the tree, if it is shown on it. */
void CMyTreeView::RefreshItemByPidl(LPITEMIDLIST pidl)
{
	m_hLocateScope=NULL;
	RefreshItemByPidlInternal(pidl);

	// A device is shown under the Desktop node too, so the folder is refreshed there as well
	HTREEITEM hAlias=FindDeviceAlias(pidl);
	if (hAlias)
	{
		m_hLocateScope=hAlias;
		RefreshItemByPidlInternal(pidl);
		m_hLocateScope=NULL;
	}
}

void CMyTreeView::RefreshItemByPidlInternal(LPITEMIDLIST pidl)
{
	HTREEITEM hItem=LocateExistingItem(pidl);

	if (!hItem)
		return;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_STATE;
	tvItem.hItem=hItem;

	if (TreeView_GetItem(m_hTreeView,&tvItem) && (tvItem.state & TVIS_EXPANDED))
	{
		RefreshNode(hItem);
		return;
	}

	/* A node that is still being listed is listed again, since the listing may be out of date. */
	if (IsListingPending(hItem))
	{
		CancelListing(hItem);
		AddDirectory(hItem,pidl);
		if (!IsListingPending(hItem) && TreeView_GetChild(m_hTreeView,hItem))
			TreeView_Expand(m_hTreeView,hItem,TVE_EXPAND);
		return;
	}

	/* A folder that is not expanded only shows an expander if it has folders in it. A device may not report whether it does, so
	the folder is searched, and any folders already loaded under it are dropped so that they are read again when it is expanded. */
	bool bHasFolder=false;
	IShellFolder *pShellFolder=NULL;

	if (SUCCEEDED(SHBindToObject(NULL,pidl,NULL,IID_PPV_ARGS(&pShellFolder))))
	{
		IEnumIDList *pEnumIDList=NULL;

		if (SUCCEEDED(pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS,&pEnumIDList)) && pEnumIDList)
		{
			LPITEMIDLIST pidlChild=NULL;

			if (pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
			{
				bHasFolder=true;
				CoTaskMemFree(pidlChild);
			}

			pEnumIDList->Release();
		}

		pShellFolder->Release();
	}

	if (TreeView_GetChild(m_hTreeView,hItem))
		SendMessage(m_hTreeView,TVM_EXPAND,(WPARAM)(TVE_COLLAPSE|TVE_COLLAPSERESET),(LPARAM)hItem);

	tvItem.mask=TVIF_CHILDREN;
	tvItem.hItem=hItem;
	tvItem.cChildren=bHasFolder ? 1 : 0;
	TreeView_SetItem(m_hTreeView,&tvItem);
}

/* A device (for example a phone) is a folder of This PC that has no file system path. This makes the nodes shown for the devices
directly under the Desktop node (the aliases) match the devices that This PC lists now. An alias has the same pidl as the device under
This PC, and is a second way to reach it. Returns the number of devices that This PC lists. */
int CMyTreeView::SynchronizeDesktopDevices(HTREEITEM hDesktop)
{
	if (!hDesktop)
		return 0;

	LPITEMIDLIST pidlDrives=NULL;
	if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		return 0;

	bool bEnumerated=false;
	std::list<LPITEMIDLIST> pidlDeviceList;
	IShellFolder *pShellFolder=NULL;
	if (SUCCEEDED(SHBindToObject(NULL,pidlDrives,NULL,IID_PPV_ARGS(&pShellFolder))))
	{
		IEnumIDList *pEnumIDList=NULL;
		if (SUCCEEDED(pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnumIDList)) && pEnumIDList)
		{
			bEnumerated=true;
			LPITEMIDLIST pidlChild=NULL;
			while (pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
			{
				LPITEMIDLIST pidlComplete=ILCombine(pidlDrives,pidlChild);
				TCHAR szPath[MAX_PATH];
				if (pidlComplete && !SHGetPathFromIDList(pidlComplete,szPath))
					pidlDeviceList.push_back(pidlComplete);
				else
					CoTaskMemFree(pidlComplete);
				CoTaskMemFree(pidlChild);
			}
			pEnumIDList->Release();
		}
		pShellFolder->Release();
	}
	CoTaskMemFree(pidlDrives);

	int nDevices=(int)pidlDeviceList.size();

	if (bEnumerated)
	{
		bool bChanged=false;

		// Remove the aliases of the devices that This PC no longer lists
		HTREEITEM hChild=TreeView_GetChild(m_hTreeView,hDesktop);
		while (hChild)
		{
			HTREEITEM hNext=TreeView_GetNextSibling(m_hTreeView,hChild);	// The item may be removed below
			if (IsDeviceAliasItem(hChild))
			{
				TVITEMEX tvItem;
				tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
				tvItem.hItem=hChild;
				if (TreeView_GetItem(m_hTreeView,&tvItem))
				{
					LPCITEMIDLIST pidlItem=m_pItemInfo[(int)tvItem.lParam].pidl;
					bool bPresent=false;
					for (auto itr=pidlDeviceList.begin(); itr!=pidlDeviceList.end() && !bPresent; itr++)
						bPresent=(ILIsEqual(*itr,pidlItem)!=FALSE);
					if (!bPresent)
					{
						RemoveItem(hChild);
						bChanged=true;
					}
				}
			}
			hChild=hNext;
		}

		// Add the aliases of the devices that are not shown under the Desktop node yet
		for (auto itr=pidlDeviceList.begin(); itr!=pidlDeviceList.end(); itr++)
		{
			bool bShown=false;
			hChild=TreeView_GetChild(m_hTreeView,hDesktop);
			while (hChild && !bShown)
			{
				if (IsDeviceAliasItem(hChild))
				{
					TVITEMEX tvItem;
					tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
					tvItem.hItem=hChild;
					if (TreeView_GetItem(m_hTreeView,&tvItem))
						bShown=(ILIsEqual(m_pItemInfo[(int)tvItem.lParam].pidl,*itr)!=FALSE);
				}
				hChild=TreeView_GetNextSibling(m_hTreeView,hChild);
			}
			if (bShown)
				continue;

			TCHAR szDisplayName[MAX_PATH];
			if (!GetDisplayName(*itr,szDisplayName,SHGDN_NORMAL))
				continue;

			int iItemId=GenerateUniqueItemId();
			if (iItemId==-1)
				continue;
			m_pItemInfo[iItemId].pidl=ILClone(*itr);
			m_pItemInfo[iItemId].pridl=ILClone(ILFindLastID(*itr));

			TVITEMEX tvItem;
			tvItem.mask=TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE|TVIF_PARAM|TVIF_CHILDREN;
			tvItem.pszText=szDisplayName;
			tvItem.iImage=I_IMAGECALLBACK;
			tvItem.iSelectedImage=I_IMAGECALLBACK;
			tvItem.cChildren=1;	// A device may not report whether it has folders, and the plus sign is removed if it has none
			tvItem.lParam=(LPARAM)iItemId;

			TVINSERTSTRUCT tvis;
			tvis.hParent=hDesktop;
			tvis.hInsertAfter=TVI_LAST;
			tvis.itemex=tvItem;
			if (TreeView_InsertItem(m_hTreeView,&tvis))
				bChanged=true;
			else
			{
				CoTaskMemFree(m_pItemInfo[iItemId].pidl);
				CoTaskMemFree(m_pItemInfo[iItemId].pridl);
				m_uItemMap[iItemId]=0;
			}
		}

		if (bChanged)
			SortChildren(hDesktop);
	}

	for (auto itr=pidlDeviceList.begin(); itr!=pidlDeviceList.end(); itr++)
		CoTaskMemFree(*itr);

	return nDevices;
}

/* Returns true if the item is the alias, shown directly under the Desktop node, of a device that This PC lists. No item that the
shell itself lists under the Desktop has a pidl that is inside This PC. */
bool CMyTreeView::IsDeviceAliasItem(HTREEITEM hItem)
{
	HTREEITEM hRoot=TreeView_GetRoot(m_hTreeView);
	if (!hItem || !hRoot || TreeView_GetParent(m_hTreeView,hItem)!=hRoot)
		return false;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
	tvItem.hItem=hItem;
	if (!TreeView_GetItem(m_hTreeView,&tvItem))
		return false;

	LPCITEMIDLIST pidlItem=m_pItemInfo[(int)tvItem.lParam].pidl;
	LPITEMIDLIST pidlDrives=NULL;
	bool bAlias=false;
	if (pidlItem && SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
	{
		bAlias=(ILIsParent(pidlDrives,pidlItem,FALSE) && !ILIsEqual(pidlDrives,pidlItem));
		CoTaskMemFree(pidlDrives);
	}
	return bAlias;
}

/* Returns the alias, shown directly under the Desktop node, of the device that contains the folder (or is the folder). Returns NULL if
the folder is not in a device that is shown there. */
HTREEITEM CMyTreeView::FindDeviceAlias(LPITEMIDLIST pidl)
{
	HTREEITEM hRoot=TreeView_GetRoot(m_hTreeView);
	HTREEITEM hChild=(hRoot ? TreeView_GetChild(m_hTreeView,hRoot) : NULL);
	while (hChild)
	{
		if (IsDeviceAliasItem(hChild))
		{
			TVITEMEX tvItem;
			tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
			tvItem.hItem=hChild;
			if (TreeView_GetItem(m_hTreeView,&tvItem))
			{
				LPCITEMIDLIST pidlAlias=m_pItemInfo[(int)tvItem.lParam].pidl;
				if (ILIsEqual(pidlAlias,pidl) || ILIsParent(pidlAlias,pidl,FALSE))
					return hChild;
			}
		}
		hChild=TreeView_GetNextSibling(m_hTreeView,hChild);
	}
	return NULL;
}

/* Returns the alias (shown directly under the Desktop node) of a device if the selected item is that alias or is inside it, else NULL. */
HTREEITEM CMyTreeView::FindSelectedDeviceAlias()
{
	HTREEITEM hRoot=TreeView_GetRoot(m_hTreeView);
	HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
	while (hItem && hRoot)
	{
		HTREEITEM hParent=TreeView_GetParent(m_hTreeView,hItem);
		if (hParent==hRoot)
			return IsDeviceAliasItem(hItem) ? hItem : NULL;
		hItem=hParent;
	}
	return NULL;
}

bool CMyTreeView::IsSelectionInDeviceAlias()
{
	return (FindSelectedDeviceAlias()!=NULL);
}

/* Locates the node for a folder. If the user is working under the alias of a device, and the folder is in that device, the node under
the alias is found, so that the tree stays where the user is. Otherwise this is the same as LocateItem(). */
HTREEITEM CMyTreeView::LocateItemForSelection(LPITEMIDLIST pidlDirectory,BOOL bOnlyLocateVisibleItem)
{
	HTREEITEM hAlias=FindSelectedDeviceAlias();
	if (hAlias)
	{
		TVITEMEX tvItem;
		tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
		tvItem.hItem=hAlias;
		if (TreeView_GetItem(m_hTreeView,&tvItem))
		{
			LPCITEMIDLIST pidlAlias=m_pItemInfo[(int)tvItem.lParam].pidl;
			if (ILIsEqual(pidlAlias,pidlDirectory) || ILIsParent(pidlAlias,pidlDirectory,FALSE))
			{
				HTREEITEM hItem=LocateItemInSubtree(hAlias,pidlDirectory,bOnlyLocateVisibleItem);
				if (hItem)
					return hItem;
			}
		}
	}
	return LocateItem(pidlDirectory,bOnlyLocateVisibleItem);
}

/* Renames an item in the treeview. This essentially involves changing the items display text, and updating it's pidl. 
Note that the children of this item MUST ALL BE UPDATED as well, since their pidl's will also change. */
void CMyTreeView::RenameItem(HTREEITEM hItem,TCHAR *szFullFileName)
{
	if (!hItem)
		return;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_PARAM;
	tvItem.hItem=hItem;
	if (TreeView_GetItem(m_hTreeView,&tvItem))
	{
		ItemInfo_t *pItemInfo=&m_pItemInfo[(int)tvItem.lParam];
		CoTaskMemFree(pItemInfo->pidl);
		TCHAR	szFileName[MAX_PATH];
		StringCchCopy(szFileName,MAX_PATH,szFullFileName);
		PathStripPath(szFileName);
		if (SUCCEEDED(GetIdlFromParsingName(szFullFileName,&pItemInfo->pidl)))
		{
			SHFILEINFO shfi;
			SHGetFileInfo(szFullFileName,NULL,&shfi,sizeof(shfi),SHGFI_SYSICONINDEX);
			tvItem.mask=TVIF_HANDLE|TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE;
			tvItem.hItem=hItem;
			tvItem.pszText=szFileName;
			tvItem.iImage=shfi.iIcon;
			tvItem.iSelectedImage=shfi.iIcon;
			TreeView_SetItem(m_hTreeView,&tvItem);
			UpdateChildren(hItem,pItemInfo->pidl);
		}
	}
}

void CMyTreeView::UpdateChildren(HTREEITEM hParent,LPITEMIDLIST pidlParent)
{
	HTREEITEM hChild;
	TVITEMEX tvItem;
	LPITEMIDLIST pidl=NULL;
	BOOL bRes;

	hChild=TreeView_GetChild(m_hTreeView,hParent);

	if (hChild)
	{
		tvItem.mask=TVIF_PARAM;
		tvItem.hItem=hChild;
		bRes=TreeView_GetItem(m_hTreeView,&tvItem);

		if (bRes)
		{
			pidl=UpdateItemInfo(pidlParent,(int)tvItem.lParam);

			UpdateChildren(hChild,pidl);

			hChild=TreeView_GetNextItem(m_hTreeView,hChild,TVGN_NEXT);
			while (hChild)
			{
				tvItem.mask=TVIF_PARAM;
				tvItem.hItem=hChild;
				bRes=TreeView_GetItem(m_hTreeView,&tvItem);
				if (bRes)
				{
					pidl=UpdateItemInfo(pidlParent,(int)tvItem.lParam);
					UpdateChildren(hChild,pidl);
				}
				hChild=TreeView_GetNextItem(m_hTreeView,hChild,TVGN_NEXT);
			}
		}
	}
}

LPITEMIDLIST CMyTreeView::UpdateItemInfo(LPITEMIDLIST pidlParent,int iItemId)
{
	ItemInfo_t *pItemInfo=&m_pItemInfo[iItemId];
	CoTaskMemFree(pItemInfo->pidl);
	m_pItemInfo[iItemId].pidl=ILCombine(pidlParent,m_pItemInfo[iItemId].pridl);
	return m_pItemInfo[iItemId].pidl;
}

void CMyTreeView::UpdateParent(HTREEITEM hParent)
{
	if (hParent)
	{
		SFGAOF Attributes=SFGAO_HASSUBFOLDER;
		TVITEM tvItem;
		tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
		tvItem.hItem=hParent;
		if (TreeView_GetItem(m_hTreeView,&tvItem))
		{
			if (SUCCEEDED(GetItemAttributes(m_pItemInfo[(int)(tvItem.lParam)].pidl,&Attributes)))
			{
				if (!(Attributes & SFGAO_HASSUBFOLDER))
				{
					tvItem.cChildren=0;
					TreeView_Expand(m_hTreeView,hParent,TVE_COLLAPSE);
				}
				else
					tvItem.cChildren=1;
				tvItem.mask=TVIF_CHILDREN;
				tvItem.hItem=hParent;
				TreeView_SetItem(m_hTreeView,&tvItem);
			}
		}
	}
}

void CMyTreeView::SortChildren(HTREEITEM hParent)
{
	HTREEITEM hRoot=TreeView_GetRoot(m_hTreeView);
	if (hParent==hRoot)
	{
		// Uses specialized sorting for TV root node children
		TV_SORTCB tvSortCB;
		tvSortCB.hParent=hParent;
		tvSortCB.lParam=(LPARAM)this;
		tvSortCB.lpfnCompare=SortRootChildrenStub;
		TreeView_SortChildrenCB(m_hTreeView,&tvSortCB,FALSE);
	}
	else
		TreeView_SortChildren(m_hTreeView,hParent,FALSE);
}

int CALLBACK SortRootChildrenStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CMyTreeView *pMyTreeView=(CMyTreeView*)lParamSort;
	return pMyTreeView->SortRootChildren(lParam1,lParam2);
}

int CMyTreeView::SortRootChildren(LPARAM lParam1,LPARAM lParam2)
{
	ItemInfo_t *pItemInfo1=&m_pItemInfo[lParam1];
	ItemInfo_t *pItemInfo2=&m_pItemInfo[lParam2];
	TCHAR	szItem1[MAX_PATH], szItem2[MAX_PATH];
	/* A phone of a device driver is sorted after the virtual folders, as the shell's entry for it is. */
	if (pItemInfo1->pidl)
		GetDisplayName(pItemInfo1->pidl,szItem1,SHGDN_FORPARSING);
	else
		StringCchPrintf(szItem1,SIZEOF_ARRAY(szItem1),_T("::{~%s"),m_DevicePaths[(int)lParam1].c_str());
	if (pItemInfo2->pidl)
		GetDisplayName(pItemInfo2->pidl,szItem2,SHGDN_FORPARSING);
	else
		StringCchPrintf(szItem2,SIZEOF_ARRAY(szItem2),_T("::{~%s"),m_DevicePaths[(int)lParam2].c_str());
  bool bIsRoot1=(PathIsRoot(szItem1)==TRUE);
  bool bIsRoot2=(PathIsRoot(szItem2)==TRUE);
	if (bIsRoot1 && !bIsRoot2)
		return 1;		// Item 1 is a file/folder, item 2 is a virtual item 
	else if (!bIsRoot1 && bIsRoot2)
		return -1;	// Item 1 is a virtual item, item 2 is a file/folder
	else
		return lstrcmpi(szItem1,szItem2);  // Both items are either files/folders or virtual items
}
