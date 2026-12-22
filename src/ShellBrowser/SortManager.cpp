#include "stdafx.h"
#include "ShellBrowser.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"

int CALLBACK SortStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);

void CShellBrowser::SortFolder(int SortMode)
{
	m_SortMode=SortMode;
	SendMessage(m_hListView,LVM_SORTITEMS,(WPARAM)this,(LPARAM)SortStub);
	if (m_ViewMode==VM_DETAILS)
		ApplyHeaderSortArrow();
}

int CALLBACK SortStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	CShellBrowser	*pShellBrowser=(CShellBrowser *)lParamSort;
	return pShellBrowser->SortItems(lParam1,lParam2);
}

int CShellBrowser::SortItems(LPARAM lParam1,LPARAM lParam2)
{
	int iSort=0;
	switch (m_SortMode)
	{
		case CM_NAME:
			iSort=SortByName(lParam1,lParam2);
		break;
		case CM_SIZE:
			iSort=SortBySize(lParam1,lParam2);
		break;
		case CM_TYPE:
			iSort=SortByType(lParam1,lParam2);
		break;
		case CM_DATEMODIFIED:
			iSort=SortByDateModified(lParam1,lParam2);
		break;
		case CM_ATTRIBUTES:
			iSort=SortByAttributes(lParam1,lParam2);
		break;
		case CM_TOTALSIZE:
			iSort=SortByTotalSize(lParam1,lParam2,TRUE);
		break;
		case CM_FREESPACE:
			iSort=SortByTotalSize(lParam1,lParam2,FALSE);
		break;

	}
	return iSort;
}

int CShellBrowser::SortByName(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1=&m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2=&m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1=(File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2=(File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;
	// Sort desktop items differently
	CItemObject *Item1=&m_pExtraItemInfo[lParam1];
	CItemObject *Item2=&m_pExtraItemInfo[lParam2];
	if (Item1->bReal && !Item2->bReal)
		return 1;		// Item 1 is a file/folder, item 2 is a virtual item 
	else if (!Item1->bReal && Item2->bReal)
		return -1;	// Item 1 is a virtual item, item 2 is a file/folder
	// Normal sorting
	int ReturnValue=StrCmpLogicalW(Item1->szDisplayName,Item2->szDisplayName);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CShellBrowser::SortBySize(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1=&m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2=&m_pwfdFiles[(int)lParam2];
	bool IsFolder1=(File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	bool IsFolder2=(File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;
	double FileSize1=File1->nFileSizeLow+(File1->nFileSizeHigh*pow(2.0,32.0));
	double FileSize2=File2->nFileSizeLow+(File2->nFileSizeHigh*pow(2.0,32.0));
	double fRes=FileSize1-FileSize2;
	int	ReturnValue;
	if (fRes>0)
		ReturnValue=1;
	else if (fRes<0)
		ReturnValue=-1;
	else
		ReturnValue=0;
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

/* Gets the type name of an item. The name read when the item was listed is used when there is one. */
void CShellBrowser::QueryItemTypeName(int iItemInternal,TCHAR *szTypeName,int cchTypeName)
{
	if (!m_pExtraItemInfo[iItemInternal].bHasPath || m_pExtraItemInfo[iItemInternal].bTypeKnown)
	{
		StringCchCopy(szTypeName,cchTypeName,m_pExtraItemInfo[iItemInternal].szTypeName);
		return;
	}
	SHFILEINFO shfi;
	LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,m_pExtraItemInfo[iItemInternal].pridl);
	SHGetFileInfo((LPTSTR)pidlComplete,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_TYPENAME);
	CoTaskMemFree(pidlComplete);
	StringCchCopy(szTypeName,cchTypeName,shfi.szTypeName);
}

int CShellBrowser::SortByType(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1=&m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2=&m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1=(File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2=(File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;
	TCHAR szType1[128],szType2[128];
	QueryItemTypeName((int)lParam1,szType1,SIZEOF_ARRAY(szType1));
	QueryItemTypeName((int)lParam2,szType2,SIZEOF_ARRAY(szType2));
	int ReturnValue=lstrcmp(szType1,szType2);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CShellBrowser::SortByDateModified(LPARAM lParam1,LPARAM lParam2)
{
	BOOL IsFolder1=(m_pwfdFiles[lParam1].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2=(m_pwfdFiles[lParam2].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	if (IsFolder1 && !IsFolder2)
		return -1;
	if (!IsFolder1 && IsFolder2)
		return 1;
	int ReturnValue=CompareFileTime(&m_pwfdFiles[lParam1].ftLastWriteTime,&m_pwfdFiles[lParam2].ftLastWriteTime);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

int CShellBrowser::SortByTotalSize(LPARAM lParam1,LPARAM lParam2,BOOL bTotalSize)
{
	IShellFolder	*pShellFolder1=NULL;
	IShellFolder	*pShellFolder2=NULL;
	STRRET			str;
	TCHAR			szItem1[MAX_PATH];
	TCHAR			szItem2[MAX_PATH];
	int				ReturnValue;
	LPITEMIDLIST pidlRelative1;
	LPITEMIDLIST pidlComplete1=ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam1].pridl);
	SHBindToParent(pidlComplete1,IID_IShellFolder,(void **)&pShellFolder1,
				  (LPCITEMIDLIST *)&pidlRelative1);
	pShellFolder1->GetDisplayNameOf(pidlRelative1,SHGDN_FORPARSING,&str);
	StrRetToBuf(&str,pidlRelative1,szItem1,SIZEOF_ARRAY(szItem1));
	CoTaskMemFree(pidlComplete1);
	pShellFolder1->Release();

	LPITEMIDLIST pidlRelative2;
	LPITEMIDLIST pidlComplete2=ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParam2].pridl);
	SHBindToParent(pidlComplete2,IID_IShellFolder,(void **)&pShellFolder2,
				  (LPCITEMIDLIST *)&pidlRelative2);
	pShellFolder2->GetDisplayNameOf(pidlRelative2,SHGDN_FORPARSING,&str);
	StrRetToBuf(&str,pidlRelative2,szItem2,SIZEOF_ARRAY(szItem2));
	CoTaskMemFree(pidlComplete2);
	pShellFolder2->Release();

	ULARGE_INTEGER nTotalBytes1, nTotalBytes2;
	ULARGE_INTEGER nFreeBytes1,  nFreeBytes2;
	const LPARAM lParams[2]={lParam1,lParam2};
	const TCHAR *szItems[2]={szItem1,szItem2};
	ULARGE_INTEGER *pTotals[2]={&nTotalBytes1,&nTotalBytes2};
	ULARGE_INTEGER *pFrees[2]={&nFreeBytes1,&nFreeBytes2};
	for (int i=0; i<2; i++)
	{
		// Items with no space to report sort as empty
		pTotals[i]->QuadPart=0;
		pFrees[i]->QuadPart=0;
		if (m_pExtraItemInfo[lParams[i]].bHasPath)
			GetDiskFreeSpaceEx(szItems[i],NULL,pTotals[i],pFrees[i]);
		else
		{
			LPITEMIDLIST pidlItem=ILCombine(m_pidlDirectory,m_pExtraItemInfo[lParams[i]].pridl);
			GetDeviceSpace(pidlItem,&pTotals[i]->QuadPart,&pFrees[i]->QuadPart);
			CoTaskMemFree(pidlItem);
		}
	}

	if (!bTotalSize)
	{
		// Total size
		if (nFreeBytes1.QuadPart==nFreeBytes2.QuadPart)
			ReturnValue=0;
		else
			ReturnValue=(nFreeBytes1.QuadPart>nFreeBytes2.QuadPart) ? 1 : -1;
	}
	else
	{
		// Free space
		if (nTotalBytes1.QuadPart==nTotalBytes2.QuadPart)
			ReturnValue=0;
		else
			ReturnValue=(nTotalBytes1.QuadPart>nTotalBytes2.QuadPart) ? 1 : -1;
	}
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;		
	return ReturnValue;
}

int CShellBrowser::SortByAttributes(LPARAM lParam1,LPARAM lParam2)
{
	WIN32_FIND_DATA	*File1=&m_pwfdFiles[(int)lParam1];
	WIN32_FIND_DATA	*File2=&m_pwfdFiles[(int)lParam2];
	BOOL IsFolder1=(File1->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	BOOL IsFolder2=(File2->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY;
	if (IsFolder1 && !IsFolder2)
		return -1;
	if (IsFolder2 && !IsFolder1)
		return 1;
	// TODO: speed could be vastly improved by using a map<attrib, attrib_string>, since the different attributes combinations are limited
	TCHAR szAttrib1[16],szAttrib2[16];
	BuildFileAttributeStringInternal(File1->dwFileAttributes,szAttrib1,16);  // Fixed param for maximizing speed
	BuildFileAttributeStringInternal(File2->dwFileAttributes,szAttrib2,16);  // Fixed param for maximizing speed
	int ReturnValue=_wcsicmp(szAttrib1,szAttrib2);
	if (!m_bSortAscending)
		ReturnValue=-ReturnValue;
	return ReturnValue;
}

