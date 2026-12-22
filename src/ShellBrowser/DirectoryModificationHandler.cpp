#include "stdafx.h"
#include <algorithm>
#include <list>
#include <unordered_set>
#include <vector>
#include "ShellBrowser.h"
#include "../Helper/Helper.h"
#include "../Helper/FileOperations.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/DirectoryMonitor.h"


/* Removes the events that are made redundant by a later event for the same file, so that each file is only processed
once per batch. A modification is redundant when an add or rename into the same name appears earlier in the batch (the
add reads the file afresh), or when the same file is modified again or removed later in the batch. Other events are
never removed or reordered, since renames and the pending add list depend on their order. */
static std::vector<AlteredFile_t> CoalesceAlteredFiles(const std::vector<AlteredFile_t> &Events)
{
	std::vector<bool> bKeep(Events.size(),true);

	std::unordered_set<std::wstring> AddedNames;
	for (size_t i=0;i<Events.size();i++)
	{
		const AlteredFile_t &af=Events[i];

		if (af.dwAction==FILE_ACTION_ADDED || af.dwAction==FILE_ACTION_RENAMED_NEW_NAME)
			AddedNames.insert(af.szFileName);
		else if (af.dwAction==FILE_ACTION_MODIFIED && AddedNames.count(af.szFileName)>0)
			bKeep[i]=false;
	}

	std::unordered_set<std::wstring> LaterChangedNames;
	for (size_t i=Events.size();i-->0;)
	{
		const AlteredFile_t &af=Events[i];

		if (af.dwAction==FILE_ACTION_REMOVED)
		{
			LaterChangedNames.insert(af.szFileName);
		}
		else if (af.dwAction==FILE_ACTION_MODIFIED && bKeep[i])
		{
			if (LaterChangedNames.count(af.szFileName)>0)
				bKeep[i]=false;
			else
				LaterChangedNames.insert(af.szFileName);
		}
	}

	std::vector<AlteredFile_t> Result;
	for (size_t i=0;i<Events.size();i++)
	{
		if (bKeep[i])
			Result.push_back(Events[i]);
	}
	return Result;
}

void CShellBrowser::DirectoryAltered(void)
{
	/* While the folder is being listed, the changes are held back. They are applied once the listing is done. */
	if (m_bEnumerating)
		return;

	/* The events are taken out under the lock, so that the directory monitor thread is not held up while they are
	processed. */
	std::list<AlteredFile_t> AlteredList;
	EnterCriticalSection(&m_csDirectoryAltered);
	AlteredList.swap(m_AlteredList);
	BOOL bNewItemCreated=m_bNewItemCreated;
	LeaveCriticalSection(&m_csDirectoryAltered);

	std::vector<AlteredFile_t> Events;
	for (auto &af : AlteredList)
	{
		/* Only undertake the modification if the unique folder index on the modified item and current folder match up
		(i.e. ensure the directory has not changed since these files were modified). */
		if (af.iFolderIndex!=m_iUniqueFolderIndex)
			continue;

		if (af.dwAction==DIR_MONITOR_OVERFLOW)
		{
			/* Changes were lost, so the list cannot be brought up to date from the remaining events. Reload the folder instead. */
			PostMessage(m_hOwner,WM_USER_REFRESHTAB,m_ID,0);
			return;
		}

		Events.push_back(af);
	}

	Events=CoalesceAlteredFiles(Events);

	/* Make room for the items about to be added, so that the item arrays are not reallocated once for each of them. */
	int nAdded=0;
	for (auto &af : Events)
	{
		if (af.dwAction==FILE_ACTION_ADDED || af.dwAction==FILE_ACTION_RENAMED_NEW_NAME)
			nAdded++;
	}
	GrowItemMemory(m_nTotalItems+(int)m_FilteredItemsList.size()+nAdded);

	BuildFileNameIndex();
	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);

	/* Removing many selected items would otherwise update the status bar and toolbar once for each of them. */
	SendMessage(m_hOwner,WM_USER_SELECTINGITEMS,TRUE,m_ID);

	std::vector<int> ModifiedItems;
	/* Rows are inserted as each event is applied, but the column data for them is queued once, after the last event (see below). */
	m_bBatchingAdds=true;
	for (auto &af : Events)
	{
		switch (af.dwAction)
		{
		case FILE_ACTION_ADDED:
			/* An item added while the folder was being listed may already be in the list. */
			if (LocateFileItemInternalIndex(af.szFileName)!=-1)
			{
				int iItemInternal=ModifyItemInternal(af.szFileName);
				if (iItemInternal!=-1)
					ModifiedItems.push_back(iItemInternal);
			}
			else
				OnFileActionAdded(af.szFileName);
			break;

		case FILE_ACTION_MODIFIED:
			{
				int iItemInternal=ModifyItemInternal(af.szFileName);
				if (iItemInternal!=-1)
					ModifiedItems.push_back(iItemInternal);
			}
			break;

		case FILE_ACTION_REMOVED:
			RemoveItemInternal(af.szFileName);
			break;

		case FILE_ACTION_RENAMED_OLD_NAME:
			OnFileActionRenamedOldName(af.szFileName);
			break;

		case FILE_ACTION_RENAMED_NEW_NAME:
			OnFileActionRenamedNewName(af.szFileName);
			break;
		}
	}

	m_bBatchingAdds=false;

	/* One APC for the whole batch, queued once every row is in place. */
	bool bColumnsPending;
	EnterCriticalSection(&m_column_cs);
	bColumnsPending=!m_pColumnInfoList.empty();
	LeaveCriticalSection(&m_column_cs);
	if (bColumnsPending && m_ViewMode==VM_DETAILS && !m_bNotifiedOfTermination)
	{
		this->AddRef();
		QueueUserAPC(SetAllColumnDataAPC,m_hThread,(ULONG_PTR)this);
	}

	if (!Events.empty())
		RecalculateFileSelectionSize();

	SendMessage(m_hOwner,WM_USER_SELECTINGITEMS,FALSE,m_ID);

	/* Icons and overlays are retrieved in the background. This is done once the rows are in their final positions,
	so that the row of each item can be found. */
	if (!m_bNotifiedOfTermination)
	{
		std::sort(ModifiedItems.begin(),ModifiedItems.end());
		ModifiedItems.erase(std::unique(ModifiedItems.begin(),ModifiedItems.end()),ModifiedItems.end());

		for (int iItemInternal : ModifiedItems)
		{
			LVFINDINFO lvfi;
			lvfi.flags=LVFI_PARAM;
			lvfi.lParam=iItemInternal;
			int iItem=ListView_FindItem(m_hListView,-1,&lvfi);
			if (iItem!=-1)
			{
				LVITEM lvItem;
				lvItem.iItem=iItem;
				lvItem.iSubItem=0;
				lvItem.lParam=iItemInternal;
				AddToIconFinderQueue(&lvItem);
			}
		}
	}

	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);

	/* Ensure the first dropped item is visible. */
	if (m_iDropped!=-1)
	{
		if (!ListView_IsItemVisible(m_hListView,m_iDropped))
			ListView_EnsureVisible(m_hListView,m_iDropped,TRUE);
		m_iDropped=-1;
	}

	SendMessage(m_hOwner,WM_USER_DIRECTORYMODIFIED,m_ID,0);

	if (bNewItemCreated && !m_bNewItemCreated)
		SendMessage(m_hOwner,WM_USER_NEWITEMINSERTED,0,m_iIndexNewItem);

	if (m_bNewShellItemAdded)
	{
		/* The row is looked up now that every change is applied, since the rows may have moved while they were. */
		m_bNewShellItemAdded=false;
		LVFINDINFO lvfi;
		lvfi.flags=LVFI_PARAM;
		lvfi.lParam=m_iNewShellItemId;
		int iNewRow=ListView_FindItem(m_hListView,-1,&lvfi);
		if (iNewRow!=-1)
			SendMessage(m_hOwner,WM_USER_NEWITEMINSERTED,0,iNewRow);
	}

	/* The items to select are taken out under the lock. Any that are still not in the folder are put back afterwards. */
	std::list<std::wstring> PendingSelection;
	EnterCriticalSection(&m_csDirectoryAltered);
	PendingSelection.swap(m_FileSelectionList);
	LeaveCriticalSection(&m_csDirectoryAltered);

	if (!PendingSelection.empty())
	{
		BOOL bFocusSet=FALSE;
		int iIndex;

		/* Selecting many items would otherwise update the status bar and toolbar once for each of them. */
		SendMessage(m_hOwner,WM_USER_SELECTINGITEMS,TRUE,m_ID);

		// Select the specified items, and place the focus on the first item
		auto itr=PendingSelection.begin();
		while (itr!=PendingSelection.end())
		{
			iIndex=LocateFileItemIndex(itr->c_str());
			if (iIndex!=-1)
			{
				NListView::SelectItem(m_hListView,iIndex,true);
				if (!bFocusSet)
				{
					NListView::FocusItem(m_hListView,iIndex,true);
					ListView_EnsureVisible(m_hListView,iIndex,TRUE);
					bFocusSet=TRUE;
				}
				itr=PendingSelection.erase(itr);
			}
			else
				++itr;
		}

		SendMessage(m_hOwner,WM_USER_SELECTINGITEMS,FALSE,m_ID);

		EnterCriticalSection(&m_csDirectoryAltered);
		m_FileSelectionList.splice(m_FileSelectionList.end(),PendingSelection);
		LeaveCriticalSection(&m_csDirectoryAltered);
	}

	ClearFileNameIndex();
}

void CALLBACK TimerProc(HWND hwnd,UINT uMsg,UINT_PTR idEvent,DWORD dwTime)
{
	KillTimer(hwnd,idEvent);
	SendMessage(hwnd,WM_USER_FILESADDED,(WPARAM)idEvent,0);
}

void CShellBrowser::FilesModified(DWORD Action,TCHAR *FileName,int EventId,int iFolderIndex)
{
	EnterCriticalSection(&m_csDirectoryAltered);
	SetTimer(m_hOwner,EventId,200,TimerProc);
	AlteredFile_t af;
	StringCchCopy(af.szFileName,SIZEOF_ARRAY(af.szFileName),FileName);
	af.dwAction=Action;
	af.iFolderIndex=iFolderIndex;
	m_AlteredList.push_back(af);
	LeaveCriticalSection(&m_csDirectoryAltered);
}

void CShellBrowser::OnFileActionAdded(TCHAR *szFileName)
{
	bool bFileAdded=false;
	TCHAR FullFileName[MAX_PATH];
  int iLenCurDir=lstrlen(m_CurDir.c_str());
  if (iLenCurDir>0 && m_CurDir[iLenCurDir-1]==_T('\\'))
  	StringCchPrintf(FullFileName,SIZEOF_ARRAY(FullFileName),_T("%s%s"),m_CurDir.c_str(),szFileName);
  else
  	StringCchPrintf(FullFileName,SIZEOF_ARRAY(FullFileName),_T("%s\\%s"),m_CurDir.c_str(),szFileName);

	LPITEMIDLIST pidlFull;
	if (SUCCEEDED(GetIdlFromParsingName(FullFileName,&pidlFull)))
	{
		IShellFolder *pShellFolder;
		LPITEMIDLIST pidlRelative;
		if (SUCCEEDED(SHBindToParent(pidlFull,IID_IShellFolder,(void**)&pShellFolder,(LPCITEMIDLIST*)&pidlRelative)))
		{
			HRESULT hr;
			STRRET str;
			if (m_bVirtualFolder)
				hr=pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_INFOLDER,&str);
			else
				hr=pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_INFOLDER|SHGDN_FORPARSING,&str);
			if (SUCCEEDED(hr))
			{
				TCHAR szDisplayName[MAX_PATH];
				StrRetToBuf(&str,pidlRelative,szDisplayName,SIZEOF_ARRAY(szDisplayName));
				int iItemId=SetItemInformation(m_pidlDirectory,pidlRelative,szDisplayName);
				int iSorted=DetermineItemSortedPosition(iItemId);
				AddItemInternal(iSorted,iItemId,TRUE);
				InsertAwaitingItems();
				if (m_bFileNameIndexValid)
					m_FileNameIndex[m_pwfdFiles[iItemId].cFileName]=iItemId;
				bFileAdded=true;

				if (m_bExpectNewItem)
				{
					m_bExpectNewItem=false;

					if ((LONG)(m_dwExpectNewItemUntil-GetTickCount())>0)
					{
						m_bNewShellItemAdded=true;
						m_iNewShellItemId=iItemId;
					}
				}
			}
			pShellFolder->Release();
		}
		CoTaskMemFree(pidlFull);
	}
	
	if (!bFileAdded)
	{
		/* The file does not exist: it is possible that is was renamed shortly after been created and before the listview is refreshed
	     (for example when saving a file using excel). Record the filename temporarily, so that the item can be added later */
		m_FilesAdded.push_back(std::wstring(szFileName));
	}
}

void CShellBrowser::RemoveItemInternal(TCHAR *szFileName)
{
	// First check if this item is in the queue of awaiting items
	for (auto itr=m_FilesAdded.begin(); itr!=m_FilesAdded.end(); itr++)
		if (lstrcmp(szFileName,itr->c_str())==0)
		{
			m_FilesAdded.erase(itr);
			return;
		}
	int iItemInternal=LocateFileItemInternalIndex(szFileName);
	if (iItemInternal!=-1)
		RemoveItem(iItemInternal);
}

int CShellBrowser::ModifyItemInternal(TCHAR *FileName)
{
	HANDLE			hFirstFile;
	ULARGE_INTEGER	ulFileSize;
	TCHAR			FullFileName[MAX_PATH];
	TCHAR			szOldFileName[MAX_PATH];
	int				iItem;
	int				iItemInternal=-1;

	iItem=LocateFileItemIndex(FileName);

	/* Although an item may not have been added to the listview yet, it is critical that its
	size still be updated if necessary.
	It is possible (and quite likely) that the file add and modified messages will be sent in
	the same group, meaning that when the modification message is processed, the item is not 
	in the listview, but it still needs to be updated. Therefore, instead of searching for items
	solely in the	listview, also look through the list of pending file additions. */

	if (iItem==-1)
	{
		/* The item doesn't exist in the listview. Search through the list of items waiting 
		to be inserted */
		std::list<AwaitingAdd_t>::iterator itr;
		for (itr=m_AwaitingAddList.begin(); itr!=m_AwaitingAddList.end(); itr++)
		{
			if (lstrcmp(m_pwfdFiles[itr->iItemInternal].cFileName,FileName)==0)
			{
				iItemInternal=itr->iItemInternal;
				break;
			}
		}
	}
	else
	{
		// The item exists in the listview
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=iItem;
		lvItem.iSubItem=0;
		if (ListView_GetItem(m_hListView,&lvItem))
			iItemInternal=(int)lvItem.lParam;
	}

	if (iItemInternal==-1)
		return -1;

	// Take the old size of the file out of the total directory size
	ulFileSize.LowPart=m_pwfdFiles[iItemInternal].nFileSizeLow;
	ulFileSize.HighPart=m_pwfdFiles[iItemInternal].nFileSizeHigh;
	m_ulTotalDirSize.QuadPart -= ulFileSize.QuadPart;

	StringCchCopy(FullFileName,SIZEOF_ARRAY(FullFileName),m_CurDir.c_str());
	PathAppend(FullFileName,FileName);

	StringCchCopy(szOldFileName,SIZEOF_ARRAY(szOldFileName),m_pwfdFiles[iItemInternal].cFileName);
	hFirstFile=FindFirstFile(FullFileName,&m_pwfdFiles[iItemInternal]);

	if (hFirstFile!=INVALID_HANDLE_VALUE)
	{
		FindClose(hFirstFile);
		UpdateFileNameIndex(iItemInternal,szOldFileName);

		ulFileSize.LowPart=m_pwfdFiles[iItemInternal].nFileSizeLow;
		ulFileSize.HighPart=m_pwfdFiles[iItemInternal].nFileSizeHigh;
		m_ulTotalDirSize.QuadPart+=ulFileSize.QuadPart;

		/* Only an item that has a list view row needs its display updated. The selected size is
		recalculated once the batch has been applied. */
		if (iItem!=-1)
		{
			ListView_SetItemState(m_hListView,iItem,0,LVIS_CUT);

			if (m_ViewMode==VM_DETAILS)
			{
				int iColumnIndex=0;
				for (auto itr=m_pActiveColumnList->begin(); itr!=m_pActiveColumnList->end(); itr++)
				{
					switch (itr->id)
					{
					case CM_NAME:
					case CM_TYPE:
						/* Neither the name nor the type of a file changes when its contents are modified. */
						break;

					case CM_ATTRIBUTES:
						{
							/* The data above has just been read from the file, so there is no need to read it again. */
							TCHAR szAttributes[32];
							BuildFileAttributeStringInternal(m_pwfdFiles[iItemInternal].dwFileAttributes,szAttributes,SIZEOF_ARRAY(szAttributes));
							ListView_SetItemText(m_hListView,iItem,iColumnIndex,szAttributes);
						}
						break;

					default:
						SetColumnData(itr->id,iItem,iColumnIndex);
						break;
					}
					iColumnIndex++;
				}
			}
		}
	}
	else
	{
		/* The file may not exist if, for example, it was	renamed just after a file with the same name was deleted. If this does happen,
		a modification message will likely be sent out after the file	has been renamed, indicating the new items properties. However,
		the files' size will be subtracted on modification. If the internal structures still hold the old size, the total directory size
		will become	corrupted. */
		m_pwfdFiles[iItemInternal].nFileSizeLow=0;
		m_pwfdFiles[iItemInternal].nFileSizeHigh=0;
	}

	return iItemInternal;
}

void CShellBrowser::OnFileActionRenamedOldName(TCHAR *szFileName)
{
	// First check if this item is in the queue of awaiting items
	for (auto itr=m_FilesAdded.begin(); itr!=m_FilesAdded.end(); itr++)
	{
		if (lstrcmp(szFileName,itr->c_str())==0)
		{
			m_bNewFileRenamed=true;
			m_FilesAdded.erase(itr);
			return;
		}
	}
	/* Find the index of the item that was renamed. Store the index so that it is known which item needs
	renaming when the files new name is received. */
	m_OldRenamedItem=LocateFileItemInternalIndex(szFileName);
}

void CShellBrowser::OnFileActionRenamedNewName(TCHAR *szFileName)
{
	if (m_bNewFileRenamed)
	{
		// The file that was previously added was renamed before it could be added. Add the file now
		OnFileActionAdded(szFileName);
		m_bNewFileRenamed=false;
	}
	else
		RenameItem(m_OldRenamedItem,szFileName);
}

/* TODO: This code should be coalesced with the code that adds items as well as the code that finds their icons.
ALL changes to an items name/internal properties/icon/overlay icon should go through a central function. */
void CShellBrowser::RenameItem(int iItemInternal,TCHAR *szNewFileName)
{
	IShellFolder	*pShellFolder=NULL;
	LPITEMIDLIST	pidlFull=NULL;
	LPITEMIDLIST	pidlRelative=NULL;
	SHFILEINFO		shfi;
	LVFINDINFO		lvfi;
	TCHAR			szDisplayName[MAX_PATH];
	LVITEM			lvItem;
	TCHAR			szFullFileName[MAX_PATH];
	DWORD_PTR		res;
	HRESULT			hr;
	int				iItem;

	if (iItemInternal==-1)
		return;

	StringCchCopy(szFullFileName,MAX_PATH,m_CurDir.c_str());
	PathAppend(szFullFileName,szNewFileName);

	hr=GetIdlFromParsingName(szFullFileName,&pidlFull);

	if (SUCCEEDED(hr))
	{
		hr=SHBindToParent(pidlFull,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);

		if (SUCCEEDED(hr))
		{
			if (GetDisplayName(szFullFileName,szDisplayName,SHGDN_INFOLDER|SHGDN_FORPARSING))
			{
				m_pExtraItemInfo[iItemInternal].pridl=ILClone(pidlRelative);
				StringCchCopy(m_pExtraItemInfo[iItemInternal].szDisplayName,SIZEOF_ARRAY(m_pExtraItemInfo[iItemInternal].szDisplayName),szDisplayName);
								// Need to update internal storage for the item, since it's name has now changed
				SetItemFileName(iItemInternal,szNewFileName);
				m_pExtraItemInfo[iItemInternal].bTypeKnown=false;
				// The files' type may have changed, so retrieve the files'	icon again
				res=SHGetFileInfo((LPTSTR)pidlFull,0,&shfi,sizeof(SHFILEINFO),SHGFI_PIDL|SHGFI_ICON|SHGFI_OVERLAYINDEX);
				if (res)
				{
					lvfi.flags=LVFI_PARAM;
					lvfi.lParam=iItemInternal;
					iItem=ListView_FindItem(m_hListView,-1,&lvfi);
					if (iItem!=-1)
					{
						lvItem.mask=LVIF_TEXT|LVIF_IMAGE|LVIF_STATE;
						lvItem.iItem=iItem;
						lvItem.iSubItem=0;
						lvItem.iImage=shfi.iIcon;
						lvItem.pszText=m_pExtraItemInfo[iItemInternal].szDisplayName;
						lvItem.stateMask=LVIS_OVERLAYMASK;
						/* As well as resetting the items icon, we'll also set it's overlay again (the overlay could change, for example,
						if the file is changed to a shortcut). */
						lvItem.state=INDEXTOOVERLAYMASK(shfi.iIcon >> 24);
						ListView_SetItem(m_hListView,&lvItem);
						if (FileToBeFiltered(iItemInternal))
							FilterItem(iItem,iItemInternal);
					}
					DestroyIcon(shfi.hIcon);
				}
			}
			pShellFolder->Release();
		}
		CoTaskMemFree(pidlFull);
	}
	else
	{
		StringCchCopy(m_pExtraItemInfo[iItemInternal].szDisplayName,MAX_PATH,szNewFileName);
		SetItemFileName(iItemInternal,szNewFileName);
	}
}

/* TODO: This code should be coalesced with the code that adds items as well as the code that finds their icons.
ALL changes to an items name/internal properties/icon/overlay icon should go through a central function. */
void CShellBrowser::SetItemFileName(int iItemInternal,const TCHAR *szNewFileName)
{
	TCHAR szOldFileName[MAX_PATH];
	StringCchCopy(szOldFileName,SIZEOF_ARRAY(szOldFileName),m_pwfdFiles[iItemInternal].cFileName);
	StringCchCopy(m_pwfdFiles[iItemInternal].cFileName,SIZEOF_ARRAY(m_pwfdFiles[iItemInternal].cFileName),szNewFileName);
	UpdateFileNameIndex(iItemInternal,szOldFileName);
}

/* Brings the name index up to date after the name of an item has changed from szOldFileName. Does nothing when
the index is not in use. */
void CShellBrowser::UpdateFileNameIndex(int iItemInternal,const TCHAR *szOldFileName)
{
	if (!m_bFileNameIndexValid)
		return;

	auto itr=m_FileNameIndex.find(szOldFileName);
	if (itr!=m_FileNameIndex.end() && itr->second==iItemInternal)
		m_FileNameIndex.erase(itr);

	m_FileNameIndex[m_pwfdFiles[iItemInternal].cFileName]=iItemInternal;
}

/* Indexes the items that currently have a list view row. Where names are duplicated, the first row is used,
as with a linear search. */
void CShellBrowser::BuildFileNameIndex(void)
{
	m_FileNameIndex.clear();
	m_AltFileNameIndex.clear();

	int nItems=ListView_GetItemCount(m_hListView);
	for (int i=0; i<nItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);

		int iItemInternal=(int)lvItem.lParam;
		m_FileNameIndex.insert(std::make_pair(std::wstring(m_pwfdFiles[iItemInternal].cFileName),iItemInternal));
		if (m_pwfdFiles[iItemInternal].cAlternateFileName[0]!=_T('\0'))
			m_AltFileNameIndex.insert(std::make_pair(std::wstring(m_pwfdFiles[iItemInternal].cAlternateFileName),iItemInternal));
	}

	m_bFileNameIndexValid=true;
}

void CShellBrowser::ClearFileNameIndex(void)
{
	m_FileNameIndex.clear();
	m_AltFileNameIndex.clear();
	m_bFileNameIndexValid=false;
}

/* Removes the names of an item from the index. Must be called before the item is removed from the internal data. */
void CShellBrowser::EraseFileNameIndexEntries(int iItemInternal)
{
	if (!m_bFileNameIndexValid)
		return;

	auto itr=m_FileNameIndex.find(m_pwfdFiles[iItemInternal].cFileName);
	if (itr!=m_FileNameIndex.end() && itr->second==iItemInternal)
		m_FileNameIndex.erase(itr);

	auto altItr=m_AltFileNameIndex.find(m_pwfdFiles[iItemInternal].cAlternateFileName);
	if (altItr!=m_AltFileNameIndex.end() && altItr->second==iItemInternal)
		m_AltFileNameIndex.erase(altItr);
}

/* Sums the sizes of the selected items. Called once a batch of changes has been applied, which keeps the total
correct without adjusting it for each modified item. */
void CShellBrowser::RecalculateFileSelectionSize(void)
{
	ULARGE_INTEGER ulSelectionSize;
	ulSelectionSize.QuadPart=0;

	int iItem=-1;
	while ((iItem=ListView_GetNextItem(m_hListView,iItem,LVNI_SELECTED))!=-1)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=iItem;
		lvItem.iSubItem=0;
		if (ListView_GetItem(m_hListView,&lvItem))
		{
			int iItemInternal=(int)lvItem.lParam;

			ULARGE_INTEGER ulFileSize;
			ulFileSize.LowPart=m_pwfdFiles[iItemInternal].nFileSizeLow;
			ulFileSize.HighPart=m_pwfdFiles[iItemInternal].nFileSizeHigh;
			ulSelectionSize.QuadPart+=ulFileSize.QuadPart;
		}
	}

	m_ulFileSelectionSize=ulSelectionSize;
}