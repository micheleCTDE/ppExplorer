#include "stdafx.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/ShellHelper.h"
#include "ShellBrowser.h"


void CShellBrowser::SetColumnData(int ColumnId,int iItem,int iColumnIndex)
{
	switch (ColumnId)
	{
		case CM_NAME:
			SetNameColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_TYPE:
			SetTypeColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_SIZE:
			SetSizeColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_DATEMODIFIED:
			SetDateModifiedColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_ATTRIBUTES:
			SetAttributeColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_SHORTNAME:
			SetShortNameColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_OWNER:
			SetOwnerColumnData(m_hListView,iItem,iColumnIndex);
			break;
		case CM_VIRTUALTYPE:
			SetVirtualTypeColumnData(iItem,iColumnIndex);
			break;
		case CM_TOTALSIZE:
			SetTotalSizeColumnData(iItem,iColumnIndex,TRUE);
			break;
		case CM_FREESPACE:
			SetTotalSizeColumnData(iItem,iColumnIndex,FALSE);
			break;
		case CM_FILESYSTEM:
			SetFileSystemColumnData(iItem,iColumnIndex);
			break;
		case CM_NUMPRINTERDOCUMENTS:
			SetNumPrinterDocumentsColumnData(iItem,iColumnIndex);
			break;
		case CM_PRINTERSTATUS:
			SetPrinterStatusColumnData(iItem,iColumnIndex);
			break;
		case CM_PRINTERCOMMENTS:
			SetPrinterCommentsColumnData(iItem,iColumnIndex);
			break;
		case CM_PRINTERLOCATION:
			SetPrinterLocationColumnData(iItem,iColumnIndex);
			break;
		case CM_PRINTERMODEL:
			SetPrinterModelColumnData(iItem,iColumnIndex);
			break;
	}
}

void CALLBACK SetAllColumnDataAPC(ULONG_PTR dwParam)
{
	CShellBrowser *pShellBrowser=(CShellBrowser*)dwParam;
	pShellBrowser->SetAllColumnData();
	pShellBrowser->Release();
}

void CShellBrowser::EmptyColumnQueue(void)
{
	EnterCriticalSection(&m_column_cs);
	m_pColumnInfoList.clear();
	LeaveCriticalSection(&m_column_cs);
}

BOOL CShellBrowser::RemoveFromColumnQueue(int *iItem)
{
	BOOL bQueueNotEmpty;

	EnterCriticalSection(&m_column_cs);

	if (m_pColumnInfoList.empty())
	{
		SetEvent(m_hColumnQueueEvent);
		bQueueNotEmpty = FALSE;
	}
	else
	{
		*iItem = *(m_pColumnInfoList.begin());
		ResetEvent(m_hColumnQueueEvent);
		m_pColumnInfoList.erase(m_pColumnInfoList.begin());
		bQueueNotEmpty = TRUE;
	}

	LeaveCriticalSection(&m_column_cs);

	return bQueueNotEmpty;
}

void CShellBrowser::SetAllColumnData()
{
	/* MICHELE
		 Use a local copy of the column set. This is a quick-and-dirty fix to avoid crashing ++E when the active column set is changed
	   while 'SetAllColumnData()' is still on going. There is still a low risk of crash, but much lower than before. A proper solution
		 would involve the use of a critical section to control the access to 'm_pActiveColumnList' and avoid race conditions */
	std::list<Column_t> Columns=*m_pActiveColumnList;

	int	iItem;
	bool bRequestExit=false;
	BOOL bQueueNotEmpty=RemoveFromColumnQueue(&iItem);
	int	iColumnIndex=0;
	while (bQueueNotEmpty && !m_bBrowsing && !bRequestExit)
	{
		for (auto itr=Columns.begin(); itr!=Columns.end() && !m_bBrowsing && !bRequestExit; itr++)
		{
			/* Before calling 'SetColumnData()' check if the current column is part if the active column set. If not, it means the column set
			   has changed and so stop all updates. This is part of the quick-and-dirty fix mentioned above */
			bool bFound=false;
			for (auto itr_curr=m_pActiveColumnList->begin(); itr_curr!=m_pActiveColumnList->end(); itr_curr++)
			{
				if (itr_curr->bChecked==itr->bChecked)
				{
					bFound=true;
					break;
				}
			}
			if (bFound)
			{
				if (itr->bChecked)
					SetColumnData(itr->id,iItem,iColumnIndex++);
			}
			else
				bRequestExit=true;
		}
		iColumnIndex=0;
		bQueueNotEmpty=RemoveFromColumnQueue(&iItem);
	}
	// Remove pending elements in case the operation was interrupted
	while (bQueueNotEmpty)
		bQueueNotEmpty=RemoveFromColumnQueue(&iItem);
	if (!m_bBrowsing && !bRequestExit)
		ApplyHeaderSortArrow();
	return;
}

void CShellBrowser::EmptyFolderQueue(void)
{
	EnterCriticalSection(&m_folder_cs);
	m_pFolderInfoList.clear();
	LeaveCriticalSection(&m_folder_cs);
}

BOOL CShellBrowser::RemoveFromFolderQueue(int *iItem)
{
	BOOL bQueueNotEmpty;

	EnterCriticalSection(&m_folder_cs);

	SetEvent(m_hFolderQueueEvent);

	if(m_pFolderInfoList.empty() == TRUE)
	{
		bQueueNotEmpty = FALSE;
	}
	else
	{
		std::list<int>::iterator itr;

		itr = m_pFolderInfoList.end();

		itr--;

		*iItem = *itr;

		ResetEvent(m_hFolderQueueEvent);

		m_pFolderInfoList.erase(itr);

		bQueueNotEmpty = TRUE;
	}

	LeaveCriticalSection(&m_folder_cs);

	return bQueueNotEmpty;
}

int CShellBrowser::SetNameColumnData(HWND hListView,int iItem,int iColumn)
{
	LVITEM	File;
	BOOL	bItem;

	File.mask		= LVIF_PARAM;
	File.iSubItem	= 0;
	File.iItem		= iItem;
	bItem = ListView_GetItem(hListView,&File);

	if(bItem)
	{
		ListView_SetItemText(hListView,iItem,iColumn,
			m_pExtraItemInfo[File.lParam].szDisplayName);
	}

	return m_nTotalItems;
}

int CShellBrowser::SetSizeColumnData(HWND hListView,int iItem,int iColumn)
{
	LVITEM lvItem;
	TCHAR	lpszFileSize[32];
	ULARGE_INTEGER lFileSize;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iSubItem	= 0;
	lvItem.iItem	= iItem;
	BOOL bItem=ListView_GetItem(hListView,&lvItem);

	if (bItem)
	{
		/* Is this item a file or a folder? */
		if (!(m_pwfdFiles[(int)lvItem.lParam].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
		{
			lFileSize.LowPart=m_pwfdFiles[(int)lvItem.lParam].nFileSizeLow;
			lFileSize.HighPart=m_pwfdFiles[(int)lvItem.lParam].nFileSizeHigh;
			FormatSizeString(lFileSize,lpszFileSize,SIZEOF_ARRAY(lpszFileSize));
			ListView_SetItemText(hListView,iItem,iColumn,lpszFileSize);
		}
	}

	return m_nTotalItems;
}

int CShellBrowser::SetTypeColumnData(HWND hListView,int iItem,int iColumn)
{
	SHFILEINFO shfi;
	TCHAR FullFileName[MAX_PATH];

	QueryFullItemName(iItem,FullFileName);

	SHGetFileInfo(FullFileName,0,
	&shfi,sizeof(SHFILEINFO),SHGFI_TYPENAME);

	ListView_SetItemText(m_hListView,iItem,iColumn,shfi.szTypeName);

	return m_nTotalItems;
}

void CShellBrowser::SetVirtualTypeColumnData(int iItem,int iColumn)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	if (ListView_GetItem(m_hListView,&lvItem))
	{
		LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lvItem.lParam].pridl);
		SHFILEINFO shfi;
		SHGetFileInfo((LPTSTR)pidlComplete,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_TYPENAME);
		ListView_SetItemText(m_hListView,iItem,iColumn,shfi.szTypeName);
		CoTaskMemFree(pidlComplete);
	}
}

void CShellBrowser::SetTotalSizeColumnData(int iItem,int iColumn,BOOL bTotalSize)
{
	LVITEM File;
	File.mask=LVIF_PARAM;
	File.iItem=iItem;
	File.iSubItem=0;
	if (ListView_GetItem(m_hListView,&File))
	{
		LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)File.lParam].pridl);
		IShellFolder *pShellFolder;
		LPITEMIDLIST pidlRelative;
		SHBindToParent(pidlComplete,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);
		STRRET str;
		pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_FORPARSING,&str);
		TCHAR szItem[MAX_PATH];
		StrRetToBuf(&str,pidlRelative,szItem,SIZEOF_ARRAY(szItem));
		TCHAR szSizeBuf[32];
		StringCchCopy(szSizeBuf,SIZEOF_ARRAY(szSizeBuf),EMPTY_STRING);
		if (PathIsRoot(szItem))
		{
			SHFILEINFO shfi;
			SHGetFileInfo(szItem,0,&shfi,sizeof(shfi),SHGFI_TYPENAME);
			// GetDiskFreeSpaceEx is slow for floppy drives, so ignore drives of type: *-Inch Floppy Disk.
			if (StrStrI(shfi.szTypeName,_T("Inch Floppy Disk"))==NULL)
			{
				ULARGE_INTEGER nTotalBytes;
				ULARGE_INTEGER nFreeBytes;
				if (GetDiskFreeSpaceEx(szItem,NULL,&nTotalBytes,&nFreeBytes))
				{
					if (bTotalSize)
						FormatSizeString(nTotalBytes,szSizeBuf,SIZEOF_ARRAY(szSizeBuf));
					else
						FormatSizeString(nFreeBytes,szSizeBuf,SIZEOF_ARRAY(szSizeBuf));
				}
			}
		}
		ListView_SetItemText(m_hListView,iItem,iColumn,szSizeBuf);

		pShellFolder->Release();
		CoTaskMemFree(pidlComplete);
	}
}

void CShellBrowser::SetFileSystemColumnData(int iItem,int iColumn)
{
	LPITEMIDLIST pidlComplete	= NULL;
	IShellFolder *pShellFolder	= NULL;
	LPITEMIDLIST pidlRelative	= NULL;
	LVITEM File;
	TCHAR szItem[MAX_PATH];
	STRRET str;
	BOOL bRoot;
	BOOL bItem;

	File.mask		= LVIF_PARAM;
	File.iItem		= iItem;
	File.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&File);

	if(bItem)
	{
		pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)File.lParam].pridl);

		SHBindToParent(pidlComplete,IID_IShellFolder,
			(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);

		pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_FORPARSING,&str);
		StrRetToBuf(&str,pidlRelative,szItem,SIZEOF_ARRAY(szItem));

		bRoot = PathIsRoot(szItem);

		if(bRoot)
		{
			TCHAR szFileSystemName[MAX_PATH];
			BOOL bRes;

			bRes = GetVolumeInformation(szItem,NULL,0,NULL,NULL,NULL,szFileSystemName,
				SIZEOF_ARRAY(szFileSystemName));

			if(!bRes)
			{
				StringCchCopy(szFileSystemName,SIZEOF_ARRAY(szFileSystemName),EMPTY_STRING);
			}

			ListView_SetItemText(m_hListView,iItem,iColumn,szFileSystemName);
		}
		else
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,EMPTY_STRING);
		}

		pShellFolder->Release();
		CoTaskMemFree(pidlComplete);
	}
}

int CShellBrowser::SetDateModifiedColumnData(HWND hListView,int iItem,int iColumn)
{
	LVITEM File;
	TCHAR lpszFileTime[64];
	BOOL bItem;
	int iReturn = -1;

	File.mask		= LVIF_PARAM;
	File.iItem		= iItem;
	File.iSubItem	= 0;
	bItem = ListView_GetItem(hListView,&File);

	if(bItem)
	{
		iReturn = CreateFileTimeString(&m_pwfdFiles[(int)File.lParam].ftLastWriteTime,
			lpszFileTime,SIZEOF_ARRAY(lpszFileTime));

		if (iReturn != -1)
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,lpszFileTime);
		}
		else
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,EMPTY_STRING);
		}
	}

	return m_nTotalItems;
}

int CShellBrowser::SetAttributeColumnData(HWND hListView,int iItem,int iColumn)
{
	TCHAR FullFileName[MAX_PATH];
	if (QueryFullItemName(iItem,FullFileName))
	{
		TCHAR lpszAttributes[32];
		BuildFileAttributeString(FullFileName,lpszAttributes,SIZEOF_ARRAY(lpszAttributes));
		ListView_SetItemText(m_hListView,iItem,iColumn,lpszAttributes);
	}
	return m_nTotalItems;
}

int CShellBrowser::SetShortNameColumnData(HWND hListView,int iItem,int iColumn)
{
	LVITEM File;
	BOOL bItem;

	File.mask		= LVIF_PARAM;
	File.iItem		= iItem;
	File.iSubItem	= 0;
	bItem = ListView_GetItem(hListView,&File);

	if(bItem)
	{
		if(lstrlen(m_pwfdFiles[(int)File.lParam].cAlternateFileName) > 0)
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,m_pwfdFiles[(int)File.lParam].cAlternateFileName);
		}
		else
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,m_pwfdFiles[(int)File.lParam].cFileName);
		}
	}

	return m_nTotalItems;
}

int CShellBrowser::SetOwnerColumnData(HWND hListView,int iItem,int iColumn)
{
	TCHAR FullFileName[MAX_PATH];
	if (QueryFullItemName(iItem,FullFileName))
	{
		TCHAR szOwner[512];
		GetFileOwner(FullFileName,szOwner,SIZEOF_ARRAY(szOwner));
		ListView_SetItemText(m_hListView,iItem,iColumn,szOwner);
	}
	return m_nTotalItems;
}

int CShellBrowser::SetSummaryColumnData(HWND hListView,int iItem,int iColumn,DWORD dwPropertyType)
{
	LVITEM File;
	TCHAR szFullFileName[MAX_PATH];
	TCHAR szPropertyBuf[512];
	int iRes;
	BOOL bItem;

	File.mask		= LVIF_PARAM;
	File.iItem		= iItem;
	File.iSubItem	= 0;
	bItem = ListView_GetItem(hListView,&File);

	if(bItem)
	{
		StringCchCopy(szFullFileName,SIZEOF_ARRAY(szFullFileName),m_CurDir);
		PathAppend(szFullFileName,m_pwfdFiles[(int)File.lParam].cFileName);

		iRes = ReadFileProperty(szFullFileName,dwPropertyType,szPropertyBuf,
			SIZEOF_ARRAY(szPropertyBuf));

		if(iRes == -1)
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,EMPTY_STRING);
		}
		else
		{
			ListView_SetItemText(m_hListView,iItem,iColumn,szPropertyBuf);
		}
	}

	return m_nTotalItems;
}

void CShellBrowser::SetNumPrinterDocumentsColumnData(int iItem,int iColumn)
{
	HANDLE hPrinter;
	LVITEM lvItem;
	PRINTER_INFO_2 *pPrinterInfo2;
	TCHAR szNumJobs[32]	= EMPTY_STRING;
	DWORD cbNeeded;
	DWORD cbSize;
	BOOL bRes;
	BOOL bItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&lvItem);

	if(bItem)
	{
		bRes = OpenPrinter(m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,&hPrinter,NULL);

		if(bRes)
		{
			GetPrinter(hPrinter,2,NULL,0,&cbNeeded);

			pPrinterInfo2 = (PRINTER_INFO_2 *)malloc(cbNeeded);

			cbSize = cbNeeded;

			bRes = GetPrinter(hPrinter,2,(LPBYTE)pPrinterInfo2,cbSize,&cbNeeded);

			if(bRes)
			{
				StringCchPrintf(szNumJobs,SIZEOF_ARRAY(szNumJobs),
					_T("%d"),pPrinterInfo2->cJobs);
			}

			free(pPrinterInfo2);
		}

		ListView_SetItemText(m_hListView,iItem,iColumn,szNumJobs);
	}
}

void CShellBrowser::SetPrinterStatusColumnData(int iItem,int iColumn)
{
	HANDLE hPrinter;
	LVITEM lvItem;
	PRINTER_INFO_2 *pPrinterInfo2;
	TCHAR szNumJobs[32]	= EMPTY_STRING;
	DWORD cbNeeded;
	DWORD cbSize;
	BOOL bRes;
	BOOL bItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&lvItem);

	if(bItem)
	{
		bRes = OpenPrinter(m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,&hPrinter,NULL);

		if(bRes)
		{
			GetPrinter(hPrinter,2,NULL,0,&cbNeeded);

			pPrinterInfo2 = (PRINTER_INFO_2 *)malloc(cbNeeded);

			cbSize = cbNeeded;

			bRes = GetPrinter(hPrinter,2,(LPBYTE)pPrinterInfo2,cbSize,&cbNeeded);

			if(bRes)
			{
				StringCchCopyEx(szNumJobs,SIZEOF_ARRAY(szNumJobs),
					DecodePrinterStatus(pPrinterInfo2->Status),NULL,NULL,STRSAFE_IGNORE_NULLS);
			}

			free(pPrinterInfo2);
			ClosePrinter(hPrinter);
		}

		ListView_SetItemText(m_hListView,iItem,iColumn,szNumJobs);
	}
}

void CShellBrowser::SetPrinterCommentsColumnData(int iItem,int iColumn)
{
	HANDLE hPrinter;
	LVITEM lvItem;
	PRINTER_INFO_2 *pPrinterInfo2;
	TCHAR szNumJobs[32]	= EMPTY_STRING;
	DWORD cbNeeded;
	DWORD cbSize;
	BOOL bRes;
	BOOL bItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&lvItem);

	if(bItem)
	{
		bRes = OpenPrinter(m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,&hPrinter,NULL);

		if(bRes)
		{
			GetPrinter(hPrinter,2,NULL,0,&cbNeeded);

			pPrinterInfo2 = (PRINTER_INFO_2 *)malloc(cbNeeded);

			cbSize = cbNeeded;

			bRes = GetPrinter(hPrinter,2,(LPBYTE)pPrinterInfo2,cbSize,&cbNeeded);

			if(bRes)
			{
				StringCchCopyEx(szNumJobs,SIZEOF_ARRAY(szNumJobs),
					pPrinterInfo2->pComment,NULL,NULL,STRSAFE_IGNORE_NULLS);
			}

			free(pPrinterInfo2);
		}

		ListView_SetItemText(m_hListView,iItem,iColumn,szNumJobs);
	}
}

void CShellBrowser::SetPrinterLocationColumnData(int iItem,int iColumn)
{
	HANDLE hPrinter;
	LVITEM lvItem;
	PRINTER_INFO_2 *pPrinterInfo2;
	TCHAR szNumJobs[32]	= EMPTY_STRING;
	DWORD cbNeeded;
	DWORD cbSize;
	BOOL bRes;
	BOOL bItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&lvItem);

	if(bItem)
	{
		bRes = OpenPrinter(m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,&hPrinter,NULL);

		if(bRes)
		{
			GetPrinter(hPrinter,2,NULL,0,&cbNeeded);

			pPrinterInfo2 = (PRINTER_INFO_2 *)malloc(cbNeeded);

			cbSize = cbNeeded;

			bRes = GetPrinter(hPrinter,2,(LPBYTE)pPrinterInfo2,cbSize,&cbNeeded);

			if(bRes)
			{
				StringCchCopyEx(szNumJobs,SIZEOF_ARRAY(szNumJobs),
					pPrinterInfo2->pLocation,NULL,NULL,STRSAFE_IGNORE_NULLS);
			}

			free(pPrinterInfo2);
		}

		ListView_SetItemText(m_hListView,iItem,iColumn,szNumJobs);
	}
}

void CShellBrowser::SetPrinterModelColumnData(int iItem,int iColumn)
{
	HANDLE hPrinter;
	LVITEM lvItem;
	PRINTER_INFO_2 *pPrinterInfo2;
	TCHAR szNumJobs[32]	= EMPTY_STRING;
	DWORD cbNeeded;
	DWORD cbSize;
	BOOL bRes;
	BOOL bItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&lvItem);

	if(bItem)
	{
		bRes = OpenPrinter(m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,&hPrinter,NULL);

		if(bRes)
		{
			GetPrinter(hPrinter,2,NULL,0,&cbNeeded);

			pPrinterInfo2 = (PRINTER_INFO_2 *)malloc(cbNeeded);

			cbSize = cbNeeded;

			bRes = GetPrinter(hPrinter,2,(LPBYTE)pPrinterInfo2,cbSize,&cbNeeded);

			if(bRes)
			{
				StringCchCopyEx(szNumJobs,SIZEOF_ARRAY(szNumJobs),
					pPrinterInfo2->pDriverName,NULL,NULL,STRSAFE_IGNORE_NULLS);
			}

			free(pPrinterInfo2);
		}

		ListView_SetItemText(m_hListView,iItem,iColumn,szNumJobs);
	}
}

void CShellBrowser::PlaceColumns(void)
{
	/* In Windows XP it is not possible to delete column 0. So first add all columns
	   starting from the left and then remove all the old remaining columns on the right */
	if (!m_pActiveColumnList)
		return;

	int iCurrentColumns=-1;
	HWND hHeader=ListView_GetHeader(m_hListView);
	if (hHeader)
		iCurrentColumns=(int)SendMessage(hHeader,HDM_GETITEMCOUNT,0,0);

	int iActiveColumns=0;
	for (auto itr=m_pActiveColumnList->begin(); itr!=m_pActiveColumnList->end(); itr++)
	{
		if(itr->bChecked)
		{
			InsertColumn(itr->id,iActiveColumns,itr->iWidth);
			iActiveColumns++;
		}
	}

	for (int i=iCurrentColumns+iActiveColumns; i>=iActiveColumns; i--)
		ListView_DeleteColumn(m_hListView,i);
}

void CShellBrowser::InsertColumn(int ColumnId,int iColumnIndex,int iWidth)
{
	HWND		hHeader;
	HDITEM		hdItem;
	LV_COLUMN	lvColumn;
	TCHAR		szText[64];
	int			iActualColumnIndex;
	int			iStringIndex;

	iStringIndex = (int)SendMessage(m_hOwner,WM_USER_GETCOLUMNNAMEINDEX,ColumnId,0);

	LoadString(m_hResourceModule,iStringIndex,
		szText,SIZEOF_ARRAY(szText));

	lvColumn.mask		= LVCF_TEXT|LVCF_WIDTH;
	lvColumn.pszText	= szText;
	lvColumn.cx			= iWidth;

	if(ColumnId == CM_SIZE || ColumnId == CM_TOTALSIZE || ColumnId == CM_FREESPACE)
	{
		lvColumn.mask|=LVCF_FMT;
		lvColumn.fmt=LVCFMT_RIGHT;
	}

	iActualColumnIndex = ListView_InsertColumn(m_hListView,iColumnIndex,&lvColumn);

	hHeader = ListView_GetHeader(m_hListView);

	/* Store the column's ID with the column itself. */
	hdItem.mask		= HDI_LPARAM;
	hdItem.lParam	= ColumnId;

	Header_SetItem(hHeader,iActualColumnIndex,&hdItem);
}

void CShellBrowser::SetActiveColumnSet(void)
{
	std::list<Column_t> *pActiveColumnList=GetCurrentColumnsList();
	
	if (m_pActiveColumnList!=pActiveColumnList)
	{
		m_pActiveColumnList=pActiveColumnList;
		m_bColumnsPlaced=false;
	}
}

void CShellBrowser::ColumnClicked(int iClickedColumn)
{
	std::list<Column_t>::iterator itr=GetColumnFromLVPosition(*m_pActiveColumnList,iClickedColumn);
	if (m_iPreviousSortedColumnId==itr->id)
		m_bSortAscending=!m_bSortAscending;
	SortFolder(itr->id);
}

void CShellBrowser::ApplyHeaderSortArrow(void)
{
	HWND hHeader;
	HDITEM hdItem;

	hHeader = ListView_GetHeader(m_hListView);

	int iPreviousSortedColumn=0;
	bool bPreviousColumnExists=false;
	for each (Column_t prevColumn in *m_pActiveColumnList)
	{
		if (prevColumn.bChecked)
		{
			if (m_iPreviousSortedColumnId==prevColumn.id)
			{
				bPreviousColumnExists=true;
				break;
			}

			iPreviousSortedColumn++;
		}
	}

	if(bPreviousColumnExists)
	{
		hdItem.mask = HDI_FORMAT;
		Header_GetItem(hHeader,iPreviousSortedColumn,&hdItem);

		if (hdItem.fmt & HDF_SORTUP)
			hdItem.fmt&=~HDF_SORTUP;
		else if(hdItem.fmt & HDF_SORTDOWN)
			hdItem.fmt&=~HDF_SORTDOWN;

		/* Remove the up/down arrow from the column by which
		results were previously sorted. */
		Header_SetItem(hHeader,iPreviousSortedColumn,&hdItem);
	}

	int iColumn=0;
	int iColumnId=0;
	for each (Column_t column in *m_pActiveColumnList)
	{
		if (column.bChecked)
		{
			if (column.id==m_SortMode)
			{
				iColumnId=column.id;
				break;
			}
			iColumn++;
		}
	}

	hdItem.mask = HDI_FORMAT;
	Header_GetItem(hHeader,iColumn,&hdItem);

	if(!m_bSortAscending)
		hdItem.fmt|=HDF_SORTDOWN;
	else
		hdItem.fmt|=HDF_SORTUP;

	// Add the up/down arrow to the column by which items are now sorted
	Header_SetItem(hHeader,iColumn,&hdItem);
	m_iPreviousSortedColumnId=iColumnId;
}

void CShellBrowser::ExportAllColumns(ColumnExport_t *pce)
{
	if (m_ViewMode==VM_DETAILS)
	{
		std::list<Column_t> *pActiveColumnList=GetCurrentColumnsList();
		int iColumn=0;
		for (auto itr=pActiveColumnList->begin(); itr!=pActiveColumnList->end(); itr++)
		{
			if (itr->bChecked)
			{
				itr->iWidth=ListView_GetColumnWidth(m_hListView,iColumn);
				iColumn++;
			}
		}
	}
	pce->RealFolderColumnList=m_RealFolderColumnList;
	pce->MyComputerColumnList=m_MyComputerColumnList;
	pce->OthersColumnList=m_OthersColumnList;
	pce->PrintersColumnList=m_PrintersColumnList;
}
