/******************************************************************
 *
 * Project: ShellBrowser
 * File: SortManager.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles the sorting of items
 * within the listview.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "IShellView.h"
#include "iShellBrowser_internal.h"
#include "../Helper/Macros.h"


int CALLBACK SortStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView = (CFolderView *)lParamSort;
	return pFolderView->SortItems(lParam1,lParam2);
}

int CALLBACK SortByNameStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByName(lParam1,lParam2);
}

int CALLBACK CFolderView::SortByName(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1 = &m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2 = &m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1 = (File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2 = (File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;

	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;

	int ReturnValue=StrCmpLogicalW(m_pExtraItemInfo[lParam1].szDisplayName,m_pExtraItemInfo[lParam2].szDisplayName);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CALLBACK SortBySizeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortBySize(lParam1,lParam2);
}

int CALLBACK CFolderView::SortBySize(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1 = &m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2 = &m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1 = (File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2 = (File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;

	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;

	double FileSize1 = File1->nFileSizeLow + (File1->nFileSizeHigh * pow(2.0,32.0));
	double FileSize2 = File2->nFileSizeLow + (File2->nFileSizeHigh * pow(2.0,32.0));
	double fRes=FileSize1-FileSize2;

	int	ReturnValue;
	if (fRes>0)
		ReturnValue=1;
	else if(fRes<0)
		ReturnValue=-1;
	else
		ReturnValue=0;

	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CALLBACK SortByTypeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByType(lParam1,lParam2);
}

int CALLBACK CFolderView::SortByType(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1 = &m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2 = &m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1 = (File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2 = (File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;

	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;

	SHFILEINFO shfi1, shfi2;
	LPITEMIDLIST pidlComplete;

	pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam1].pridl);
	SHGetFileInfo((LPTSTR)pidlComplete,0,&shfi1,sizeof(shfi1),SHGFI_PIDL|SHGFI_TYPENAME);
	CoTaskMemFree(pidlComplete);

	pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam2].pridl);
	SHGetFileInfo((LPTSTR)pidlComplete,0,&shfi2,sizeof(shfi2),SHGFI_PIDL|SHGFI_TYPENAME);
	CoTaskMemFree(pidlComplete);

	int ReturnValue=lstrcmp(shfi1.szTypeName,shfi2.szTypeName);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CALLBACK SortByDateModifiedStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByDateModified(lParam1,lParam2);
}

int CALLBACK CFolderView::SortByDateModified(LPARAM lParam1,LPARAM lParam2)
{
	BOOL IsFolder1=(m_pwfdFiles[lParam1].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2=(m_pwfdFiles[lParam2].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	
	if (IsFolder1 && !IsFolder2)
		return -1;

	if (!IsFolder1 && IsFolder2)
		return 1;

	int ReturnValue=CompareFileTime(&m_pwfdFiles[lParam1].ftLastWriteTime,&m_pwfdFiles[lParam2].ftLastWriteTime);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CALLBACK SortByTotalSizeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByTotalSize(lParam1,lParam2,TRUE);
}

int CALLBACK CFolderView::SortByTotalSize(LPARAM lParam1,LPARAM lParam2,BOOL bTotalSize)
{
	IShellFolder	*pShellFolder1 = NULL;
	IShellFolder	*pShellFolder2 = NULL;
	STRRET			str;
	TCHAR			szItem1[MAX_PATH];
	TCHAR			szItem2[MAX_PATH];
	int				ReturnValue;

	LPITEMIDLIST pidlRelative1;
	LPITEMIDLIST pidlComplete1 = ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam1].pridl);
	SHBindToParent(pidlComplete1,IID_IShellFolder,(void **)&pShellFolder1,
				  (LPCITEMIDLIST *)&pidlRelative1);
	pShellFolder1->GetDisplayNameOf(pidlRelative1,SHGDN_FORPARSING,&str);
	StrRetToBuf(&str,pidlRelative1,szItem1,SIZEOF_ARRAY(szItem1));
	CoTaskMemFree(pidlComplete1);
	pShellFolder1->Release();

	LPITEMIDLIST pidlRelative2;
	LPITEMIDLIST pidlComplete2 = ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam2].pridl);
	SHBindToParent(pidlComplete2,IID_IShellFolder,(void **)&pShellFolder2,
				  (LPCITEMIDLIST *)&pidlRelative2);
	pShellFolder2->GetDisplayNameOf(pidlRelative2,SHGDN_FORPARSING,&str);
	StrRetToBuf(&str,pidlRelative2,szItem2,SIZEOF_ARRAY(szItem2));
	CoTaskMemFree(pidlComplete2);
	pShellFolder2->Release();

	ULARGE_INTEGER nTotalBytes1, nTotalBytes2;
	ULARGE_INTEGER nFreeBytes1,  nFreeBytes2;
	GetDiskFreeSpaceEx(szItem1,NULL,&nTotalBytes1,&nFreeBytes1);
	GetDiskFreeSpaceEx(szItem2,NULL,&nTotalBytes2,&nFreeBytes2);

	if (!bTotalSize)
	{
		// Total size
		if(nFreeBytes1.QuadPart==nFreeBytes2.QuadPart)
			ReturnValue=0;
		else
			ReturnValue=(nFreeBytes1.QuadPart>nFreeBytes2.QuadPart) ? 1 : -1;
	}
	else
	{
		// Free space
		if(nTotalBytes1.QuadPart==nTotalBytes2.QuadPart)
			ReturnValue=0;
		else
			ReturnValue=(nTotalBytes1.QuadPart>nTotalBytes2.QuadPart) ? 1 : -1;
	}

	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;		
	return ReturnValue;
}

int CALLBACK SortByFreeSpaceStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByTotalSize(lParam1,lParam2,FALSE);
}

int CALLBACK SortByShortNameStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByShortName(lParam1,lParam2);
}

int CALLBACK CFolderView::SortByShortName(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1 = &m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2 = &m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1 = (File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2 = (File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	
	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;

	TCHAR *pszAltFileName1;
	if (m_pwfdFiles[lParam1].cAlternateFileName[0])
		pszAltFileName1=m_pwfdFiles[lParam1].cAlternateFileName;
	else
		pszAltFileName1=File1->cFileName;

	TCHAR *pszAltFileName2;
	if (m_pwfdFiles[lParam2].cAlternateFileName[0])
		pszAltFileName2=m_pwfdFiles[lParam2].cAlternateFileName;
	else
		pszAltFileName2=File2->cFileName;

	int ReturnValue = lstrcmp(pszAltFileName1,pszAltFileName2);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;		
	return ReturnValue;
}

int CALLBACK SortByOwnerStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByOwner(lParam1,lParam2);
}

int CALLBACK CFolderView::SortByOwner(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1 = &m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2 = &m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1 = (File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2 = (File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY;

	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;

	TCHAR FullFileName1[MAX_PATH];
	TCHAR FullFileName2[MAX_PATH];
	PathCombine(FullFileName1,m_CurDir,File1->cFileName);
	PathCombine(FullFileName2,m_CurDir,File2->cFileName);

	TCHAR szOwner1[512];
	TCHAR szOwner2[512];
	GetFileOwner(FullFileName1,szOwner1,SIZEOF_ARRAY(szOwner1));
	GetFileOwner(FullFileName2,szOwner2,SIZEOF_ARRAY(szOwner2));

	int ReturnValue = lstrcmp(szOwner1,szOwner2);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;		
	return ReturnValue;
}

int CALLBACK SortByVirtualTypeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CFolderView	*pFolderView=(CFolderView *)lParamSort;
	return pFolderView->SortByVirtualType(lParam1,lParam2);
}

int CALLBACK CFolderView::SortByVirtualType(LPARAM lParam1,LPARAM lParam2)
{
	STRRET str;
	IShellFolder *pShellFolder = NULL;
	LPITEMIDLIST pidlRelative = NULL;

	LPITEMIDLIST pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam1].pridl);
	SHBindToParent(pidlComplete,IID_IShellFolder,(void **)&pShellFolder,
				  (LPCITEMIDLIST *)&pidlRelative);
	TCHAR szItem1[MAX_PATH];
	pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_FORPARSING,&str);
	StrRetToBuf(&str,pidlRelative,szItem1,SIZEOF_ARRAY(szItem1));
	CoTaskMemFree(pidlComplete);
	pShellFolder->Release();

	pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam2].pridl);
	SHBindToParent(pidlComplete,IID_IShellFolder,
		(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);
	TCHAR szItem2[MAX_PATH];
	pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_FORPARSING,&str);
	StrRetToBuf(&str,pidlRelative,szItem2,SIZEOF_ARRAY(szItem2));
	CoTaskMemFree(pidlComplete);
	pShellFolder->Release();

	BOOL bRoot1=PathIsRoot(szItem1);
	BOOL bRoot2=PathIsRoot(szItem2);

	if (bRoot1 && !bRoot2)
		return -1;
	else if(!bRoot1 && bRoot2)
		return 1;
	else
	{
		LPITEMIDLIST pidlComplete1 = ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lParam1].pridl);
		LPITEMIDLIST pidlComplete2 = ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lParam2].pridl);

		SHFILEINFO shfi1;
		SHFILEINFO shfi2;
		SHGetFileInfo((LPTSTR)pidlComplete1,0,&shfi1,sizeof(shfi1),SHGFI_PIDL|SHGFI_TYPENAME);
		SHGetFileInfo((LPTSTR)pidlComplete2,0,&shfi2,sizeof(shfi2),SHGFI_PIDL|SHGFI_TYPENAME);

		int ReturnValue = lstrcmp(shfi1.szTypeName,shfi2.szTypeName);

		CoTaskMemFree(pidlComplete1);
		CoTaskMemFree(pidlComplete2);

		if (!m_bSortAscending)
			ReturnValue=-ReturnValue;
		return ReturnValue;
	}
}

HRESULT CFolderView::SortFolder(UINT SortMode)
{
	m_SortMode = SortMode;

	if(m_bShowInGroups)
	{
		ListView_EnableGroupView(m_hListView,FALSE);
		ListView_RemoveAllGroups(m_hListView);
		ListView_EnableGroupView(m_hListView,TRUE);
		SetGrouping(TRUE);
	}

	SendMessage(m_hListView,LVM_SORTITEMS,(WPARAM)this,(LPARAM)SortStub);

	/* If in details view, the column sort arrow will need to be changed to reflect
	the new sorting mode. */
	if(m_ViewMode == VM_DETAILS)
		ApplyHeaderSortArrow();

	return S_OK;
}