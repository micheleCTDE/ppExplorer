#include "stdafx.h"
#include "ShellBrowser.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"


HRESULT CShellBrowser::BrowseFolder(LPITEMIDLIST pidlDirectory,UINT wFlags)
{
	TCHAR	szParsingPath[MAX_PATH];
	BOOL StoreHistory=TRUE;

	LPITEMIDLIST pidl=ILClone(pidlDirectory);
	HRESULT hr=ParsePath(&pidl,wFlags,&StoreHistory);  // The path may not be absolute
	if (hr!=S_OK)
		return E_FAIL;

	SetCursor(LoadCursor(NULL,IDC_WAIT));

	m_bBrowsing=TRUE;
	EmptyIconFinderQueue();
	EmptyThumbnailsQueue();
	EmptyColumnQueue();
	EmptyFolderQueue();
	m_bBrowsing=FALSE;

	EnterCriticalSection(&m_csDirectoryAltered);
	m_FileSelectionList.clear();
	LeaveCriticalSection(&m_csDirectoryAltered);

	GetDisplayName(pidl,szParsingPath,SHGDN_FORPARSING);
	StringCchCopy(m_CurDir,SIZEOF_ARRAY(m_CurDir),szParsingPath);

	if (StoreHistory)
		m_pHistoryManager->StoreIdl(pidl);
	if (m_bFolderVisited)
		ResetFolderMemoryAllocations();

	m_nTotalItems=0;
	BrowseVirtualFolder(pidl);
	CoTaskMemFree(pidl);

	/* Stop the list view from redrawing itself each time is inserted.
	Redrawing will be allowed once all items have being inserted.
	(reduces lag when a large number of items are going to be inserted). */
	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);

	ListView_DeleteAllItems(m_hListView);

	/* Window updates needs these to be set. */
	m_NumFilesSelected=0;
	m_NumFoldersSelected=0;

	m_ulTotalDirSize.QuadPart=0;
	m_ulFileSelectionSize.QuadPart=0;

	SetActiveColumnSet();
	SetCurrentViewModeInternal(m_ViewMode);
	InsertAwaitingItems();

	VerifySortMode();
	SortFolder(m_SortMode);

	ListView_EnsureVisible(m_hListView,0,FALSE);

	/* Allow the listview to redraw itself once again. */
	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);

	m_bFolderVisited=TRUE;
	SetCursor(LoadCursor(NULL,IDC_ARROW));
	m_iUniqueFolderIndex++;
	return S_OK;
}

void CShellBrowser::InsertAwaitingItems()
{
	unsigned int nPrevItems=ListView_GetItemCount(m_hListView);
	m_nAwaitingAdd=(int)m_AwaitingAddList.size();
	if ((nPrevItems+m_nAwaitingAdd)==0)
	{
		m_nTotalItems=0;
		return;
	}
	NListView::SetAutoArrange(m_hListView,FALSE);
	// Make the listview allocate space for all the items at once, rather than individually
	ListView_SetItemCount(m_hListView,m_nAwaitingAdd+nPrevItems);

	int nAdded=0;
	LVITEM lv;
	lv.mask=LVIF_TEXT|LVIF_IMAGE|LVIF_PARAM;
	lv.iSubItem=0;
	for (auto itr=m_AwaitingAddList.begin(); itr!=m_AwaitingAddList.end(); itr++)
	{
		if (!FileToBeFiltered(itr->iItemInternal))
		{
			lv.iItem=itr->iItem;
			lv.pszText=m_pExtraItemInfo[itr->iItemInternal].szDisplayName;
			lv.iImage=I_IMAGECALLBACK;
			lv.lParam=itr->iItemInternal;
			int iItemIndex=ListView_InsertItem(m_hListView,&lv);
			if (itr->bPosition && m_ViewMode!=VM_DETAILS)
			{
				POINT ptItem;
				if (itr->iAfter!=-1)
					ListView_GetItemPosition(m_hListView,itr->iAfter,&ptItem);
				else
				{
					ptItem.x=0;
					ptItem.y=0;
				}
				ListView_SetItemPosition32(m_hListView,iItemIndex,ptItem.x,ptItem.y);
			}
			if (m_bNewItemCreated)
			{
				LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)itr->iItemInternal].pridl);
				if (CompareIdls(pidlComplete,m_pidlNewItem))
					m_bNewItemCreated=FALSE;
				m_iIndexNewItem=iItemIndex;
				CoTaskMemFree(pidlComplete);
			}
			ULARGE_INTEGER ulFileSize;
			ulFileSize.LowPart=m_pwfdFiles[itr->iItemInternal].nFileSizeLow;
			ulFileSize.HighPart=m_pwfdFiles[itr->iItemInternal].nFileSizeHigh;
			m_ulTotalDirSize.QuadPart+=ulFileSize.QuadPart;
			nAdded++;
		}
		else
			m_FilteredItemsList.push_back(itr->iItemInternal);
	}
	NListView::SetAutoArrange(m_hListView,TRUE);

	m_nTotalItems=nPrevItems+nAdded;
	if (m_ViewMode==VM_DETAILS && !m_bBatchingAdds)
	{
		this->AddRef();
		QueueUserAPC(SetAllColumnDataAPC,m_hThread,(ULONG_PTR)this);
	}
	PositionDroppedItems();
	m_AwaitingAddList.clear();
	m_nAwaitingAdd=0;
}

bool CShellBrowser::FileToBeFiltered(int iItemInternal) const
{
	// If the filename matches the filter pattern, it has to be shown
	if (m_bApplyFilter && !FilenameMatchPattern(m_pExtraItemInfo[iItemInternal].szDisplayName))
		return true;
	// Hides $RECYCLE.BIN folder
	if (lstrcmpi(m_pExtraItemInfo[iItemInternal].szDisplayName,_T("$RECYCLE.BIN"))==0 ||
		  lstrcmpi(m_pExtraItemInfo[iItemInternal].szDisplayName,_T("RECYCLER"))==0 ||
		  lstrcmpi(m_pExtraItemInfo[iItemInternal].szDisplayName,_T("RECYCLE BIN"))==0)
		return true;
	// Hides "System Volume Information" folder
	if (lstrcmpi(m_pExtraItemInfo[iItemInternal].szDisplayName,_T("System Volume Information"))==0)
		return true;

	return false;
}

void CShellBrowser::RemoveItem(int iItemInternal)
{
	if (iItemInternal==-1)
		return;
	CoTaskMemFree(m_pExtraItemInfo[iItemInternal].pridl);

	EraseFileNameIndexEntries(iItemInternal);

	LVFINDINFO lvfi;
	lvfi.flags=LVFI_PARAM;
	lvfi.lParam=iItemInternal;
	int iItem=ListView_FindItem(m_hListView,-1,&lvfi);
	if (iItem!=-1)
	{
		// Take the file size of the removed file away from the total directory size
		ULARGE_INTEGER ulFileSize;
		ulFileSize.LowPart=m_pwfdFiles[iItemInternal].nFileSizeLow;
		ulFileSize.HighPart=m_pwfdFiles[iItemInternal].nFileSizeHigh;
		m_ulTotalDirSize.QuadPart-=ulFileSize.QuadPart;

		/* The row is going away, so the selection change it causes does not need to update its check box. */
		m_bRemovingItem=true;
		ListView_DeleteItem(m_hListView,iItem);
		m_bRemovingItem=false;
		m_nTotalItems--;
	}
	else
	{
		// A hidden item is not in the list view, and its size was already taken away when it was hidden
		m_FilteredItemsList.remove(iItemInternal);
	}

	// Invalidate the items internal data. This will mark it as free, so that it can be used by another item
	m_pItemMap[iItemInternal]=0;
}

HRESULT CShellBrowser::ParsePath(LPITEMIDLIST *pidlDirectory,UINT uFlags,BOOL *bStoreHistory)
{
	if (uFlags & SBSP_RELATIVE)
	{
		if (!pidlDirectory)
			return E_INVALIDARG;
		LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,*pidlDirectory);
		*pidlDirectory=ILClone(pidlComplete);
		CoTaskMemFree(pidlComplete);
	}
	else if (uFlags & SBSP_PARENT)
		GetVirtualParentPath(m_pidlDirectory,pidlDirectory);
	else if (uFlags & SBSP_NAVIGATEBACK)
	{
		if (m_pHistoryManager->GetNumBackPathsStored()==0)
		{
			SetFocus(m_hListView);
			return E_FAIL;
		}
		*bStoreHistory=FALSE;
		*pidlDirectory=m_pHistoryManager->RetrieveAndValidateIdl(-1);
	}
	else if (uFlags & SBSP_NAVIGATEFORWARD)
	{
		if (m_pHistoryManager->GetNumForwardPathsStored()==0)
		{
			SetFocus(m_hListView);
			return E_FAIL;
		}
		*bStoreHistory=FALSE;
		*pidlDirectory=m_pHistoryManager->RetrieveAndValidateIdl(1);
	}
	else if (!pidlDirectory)
		return E_INVALIDARG;
	
	if (uFlags & SBSP_WRITENOHISTORY)
		*bStoreHistory=FALSE;
	if (!CheckIdl(*pidlDirectory))
		return E_FAIL;
	return S_OK;
}

int CShellBrowser::BrowseVirtualFolder(TCHAR *szParsingName)
{
	LPITEMIDLIST pidl;
	GetIdlFromParsingName(szParsingName,&pidl);
	int nItems=BrowseVirtualFolder(pidl);
	CoTaskMemFree(pidl);
	return nItems;
}

int CShellBrowser::BrowseVirtualFolder(LPITEMIDLIST pidlDirectory)
{
	int nItems=0;
	TCHAR szParsingPath[MAX_PATH];
	m_bVirtualFolder=!SHGetPathFromIDList(pidlDirectory,szParsingPath);
	IShellFolder *pDesktopFolder;
	if (SUCCEEDED(SHGetDesktopFolder(&pDesktopFolder)))
	{
		m_pidlDirectory=ILClone(pidlDirectory);
		HRESULT	hr;
		IShellFolder *pShellFolder;
		if (IsDesktop(pidlDirectory))
			hr=SHGetDesktopFolder(&pShellFolder);
		else
			hr=pDesktopFolder->BindToObject(pidlDirectory,NULL,IID_IShellFolder,(LPVOID *)&pShellFolder);
		if (SUCCEEDED(hr))
		{
			SHCONTF EnumFlags=SHCONTF_FOLDERS|SHCONTF_NONFOLDERS|SHCONTF_INCLUDEHIDDEN;
			IEnumIDList	*pEnumIDList;
			if (SUCCEEDED(pShellFolder->EnumObjects(m_hOwner,EnumFlags,&pEnumIDList)) && pEnumIDList)
			{
				ULONG uFetched=1;
				LPITEMIDLIST itemPidl;
				while (pEnumIDList->Next(1,&itemPidl,&uFetched)==S_OK && (uFetched==1))
				{
					ULONG uAttributes=SFGAO_FOLDER;
					pShellFolder->GetAttributesOf(1,(LPCITEMIDLIST*)&itemPidl,&uAttributes);
					STRRET str;
					if (m_bVirtualFolder || (uAttributes & SFGAO_FOLDER))
						hr=pShellFolder->GetDisplayNameOf(itemPidl,SHGDN_INFOLDER,&str);
					else
						hr=pShellFolder->GetDisplayNameOf(itemPidl,SHGDN_INFOLDER|SHGDN_FORPARSING,&str);

					/* If we are browsing the desktop folder, do not add the item "::{5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0}" which is the 
					control panel, since it is already added as "Control panel" */
					if (!(IsDesktop(pidlDirectory) && !lstrcmp(str.pOleStr,_T("::{5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0}"))) )
					{
						if (SUCCEEDED(hr))
						{
							TCHAR szFileName[MAX_PATH];
							StrRetToBuf(&str,itemPidl,szFileName,MAX_PATH);
							int uItemId=SetItemInformation(pidlDirectory,itemPidl,szFileName);
							AddItemInternal(-1,uItemId,FALSE);
							nItems++;
						}
					}
					CoTaskMemFree((LPVOID)itemPidl);
				}
				pEnumIDList->Release();
			}
			pShellFolder->Release();
		}
		pDesktopFolder->Release();
	}
	return nItems;
}

HRESULT CShellBrowser::AddItemInternal(int iItemIndex,int iItemId,BOOL bPosition)
{
	AwaitingAdd_t	AwaitingAdd;

	if (iItemIndex==-1)
		AwaitingAdd.iItem=m_nTotalItems+m_nAwaitingAdd-1;
	else
		AwaitingAdd.iItem=iItemIndex;

	AwaitingAdd.iItemInternal=iItemId;
	AwaitingAdd.bPosition=bPosition;
	AwaitingAdd.iAfter=iItemIndex-1;

	m_AwaitingAddList.push_back(AwaitingAdd);
	EnterCriticalSection(&m_column_cs);
	m_pColumnInfoList.push_back({iItemId,AwaitingAdd.iItem});
	LeaveCriticalSection(&m_column_cs);
	EnterCriticalSection(&m_folder_cs);
	m_pFolderInfoList.push_back({iItemId,AwaitingAdd.iItem});
	LeaveCriticalSection(&m_folder_cs);

	return S_OK;
}

/* Grows the arrays that hold the item data so that they can hold nRequired items. Returns false if the memory could not be
allocated. */
bool CShellBrowser::GrowItemMemory(int nRequired)
{
	if (nRequired<=(m_iCurrentAllocation-1))
		return true;

	int PrevSize=m_iCurrentAllocation;
	while (nRequired>(m_iCurrentAllocation-1))
	{
		if (m_iCurrentAllocation>MEM_ALLOCATION_LEVEL_MEDIUM)
			m_iCurrentAllocation+=MEM_ALLOCATION_LEVEL_MEDIUM;
		else if (m_iCurrentAllocation>MEM_ALLOCATION_LEVEL_LOW)
			m_iCurrentAllocation+=MEM_ALLOCATION_LEVEL_LOW;
		else
			m_iCurrentAllocation+=DEFAULT_MEM_ALLOC;
	}
	m_pwfdFiles=(WIN32_FIND_DATA *)realloc(m_pwfdFiles,m_iCurrentAllocation*(sizeof(WIN32_FIND_DATA)));
	m_pExtraItemInfo=(CItemObject*)realloc(m_pExtraItemInfo,m_iCurrentAllocation*sizeof(CItemObject));
	m_pItemMap=(int*)realloc(m_pItemMap,m_iCurrentAllocation*sizeof(int));
	InitializeItemMap(PrevSize,m_iCurrentAllocation);
	return (m_pwfdFiles!=NULL && m_pExtraItemInfo!=NULL);
}

int CShellBrowser::SetItemInformation(LPITEMIDLIST pidlDirectory,LPITEMIDLIST pidlRelative,TCHAR *szFileName)
{
	m_nAwaitingAdd++;
	if (!GrowItemMemory(m_nTotalItems+m_nAwaitingAdd))
		return E_OUTOFMEMORY;

	LPITEMIDLIST pidlItem=ILCombine(pidlDirectory,pidlRelative);
	TCHAR szPath[MAX_PATH];
	SHGetPathFromIDList(pidlItem,szPath);

	int uItemId=GenerateUniqueItemId();
	m_pExtraItemInfo[uItemId].pridl=ILClone(pidlRelative);
	m_pExtraItemInfo[uItemId].bIconRetrieved=FALSE;
	HANDLE hFirstFile;
	if (!PathIsRoot(szPath))
	{
		StringCchCopy(m_pExtraItemInfo[uItemId].szDisplayName,MAX_PATH,szFileName);
		hFirstFile=FindFirstFile(szPath,&m_pwfdFiles[uItemId]);
	}
	else
	{
		StringCchPrintf(m_pExtraItemInfo[uItemId].szDisplayName,MAX_PATH,_T("%.2s"),szPath); // Drive
		// Do not call FindFirstFile() on root drives (especially floppy drives). Doing so may cause a delay of up to a few seconds
		hFirstFile=INVALID_HANDLE_VALUE;
	}
	// Need to use this, since may be in a virtual folder (such as the recycle bin), but items still exist
	if (hFirstFile!=INVALID_HANDLE_VALUE)
	{
		FindClose(hFirstFile);
		m_pExtraItemInfo[uItemId].bReal=true;
		// Mark the user folder as virtual, for LV and TV sorting reasons (virtual folders and user home folder shown before the other items
		if (CompareIdls(m_pidlUserDir,pidlItem))
			m_pExtraItemInfo[uItemId].bReal=false;
	}
	else
	{
		StringCchCopy(m_pwfdFiles[uItemId].cFileName,SIZEOF_ARRAY(m_pwfdFiles[uItemId].cFileName),szFileName);
		m_pwfdFiles[uItemId].nFileSizeLow=0;
		m_pwfdFiles[uItemId].nFileSizeHigh=0;
		m_pwfdFiles[uItemId].dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
		m_pExtraItemInfo[uItemId].bReal=false;
	}
	CoTaskMemFree(pidlItem);
	return uItemId;
}
