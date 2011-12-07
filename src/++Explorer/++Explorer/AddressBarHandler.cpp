#include "stdafx.h"
#include "++Explorer.h"
#include "++Explorer_internal.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"


/* The path entered may be relative to the current directory, or absolute.Basic procedure:
1. Path is expanded (if possible)
2. Any special character sequences ("..", ".") are removed
3. If the path is a URL, pass it straight out, else
4. If the path is relative, add it onto onto the current directory */
void Explorerplusplus::OnAddressBarGo(void)
{
	TCHAR szPath[MAX_PATH];
	TCHAR szFullFilePath[MAX_PATH];
	TCHAR szCurrentDirectory[MAX_PATH];

	/* Retrieve the combobox text, and determine if it is a
	valid path. */
	SendMessage(m_hAddressBar,WM_GETTEXT,SIZEOF_ARRAY(szPath),(LPARAM)szPath);

	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(szCurrentDirectory),szCurrentDirectory);
	DecodePath(szPath,szCurrentDirectory,szFullFilePath,SIZEOF_ARRAY(szFullFilePath));

	OpenItem(szFullFilePath,FALSE,FALSE);
}

void Explorerplusplus::SetAddressBarTitle(HWND CbEx,LPITEMIDLIST pidl,TCHAR *szDisplayText)
{
	SHFILEINFO		shfi;
	SHGetFileInfo((LPTSTR)pidl,NULL,&shfi,NULL,SHGFI_PIDL|SHGFI_SYSICONINDEX);
	SendMessage(CbEx,CB_RESETCONTENT,0,0);

	COMBOBOXEXITEM cbItem;
	cbItem.mask=CBEIF_TEXT|CBEIF_IMAGE|CBEIF_INDENT|CBEIF_SELECTEDIMAGE;
	cbItem.iItem=-1;
	cbItem.iImage=shfi.iIcon;
	cbItem.iSelectedImage=shfi.iIcon;
	cbItem.iIndent=1;
	cbItem.iOverlay=1;
	cbItem.pszText=szDisplayText;
	SendMessage(CbEx,CBEM_SETITEM,(WPARAM)0,(LPARAM)&cbItem);
}

void Explorerplusplus::AddPathsToAddressBar(HWND CbEx,TCHAR *Path)
{
	COMBOBOXEXITEM cbItem;
	HIMAGELIST SmallIcons;
	int iImage;
	SHFILEINFO shfi;
	int i = 0;
	HANDLE hFirstFile;
	WIN32_FIND_DATA wfd;
	TCHAR FindPath[MAX_PATH];

	/* Retrieve the small and large versions of the system image list. */
	Shell_GetImageLists(NULL,&SmallIcons);
	SendMessage(CbEx,CBEM_SETIMAGELIST,0,(LPARAM)SmallIcons);

	/* Remove all items that are currently in the list. */
	SendMessage(CbEx,CB_RESETCONTENT,0,0);

	StringCchCopy(FindPath,SIZEOF_ARRAY(FindPath),Path);
	PathAppend(FindPath,_T("*"));

	hFirstFile = FindFirstFile(FindPath,&wfd);

	if(hFirstFile != INVALID_HANDLE_VALUE)
	{
		while(FindNextFile(hFirstFile,&wfd) != NULL)
		{
			/* If the specified item is a folder, add it to the combo box list box. */
			if((wfd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) == FILE_ATTRIBUTE_DIRECTORY &&
				StrCmp(wfd.cFileName,_T("..")) != 0)
			{
				// Build the full path to the folder, then find its icon index (within the system image list)
				PathAppend(Path,wfd.cFileName);
				SHGetFileInfo(Path,NULL,&shfi,NULL,SHGFI_SYSICONINDEX);

				PathRemoveFileSpec(Path);
				iImage = shfi.iIcon;

				cbItem.mask				= CBEIF_TEXT|CBEIF_IMAGE|CBEIF_INDENT|CBEIF_SELECTEDIMAGE;
				cbItem.iItem			= -1;
				cbItem.iImage			= iImage;
				cbItem.iSelectedImage	= iImage;
				cbItem.iIndent			= 1;
				cbItem.iOverlay			= 1;
				cbItem.pszText			= wfd.cFileName;
				cbItem.cchTextMax		= lstrlen(wfd.cFileName);

				SendMessage(CbEx,CBEM_INSERTITEM,0,(LPARAM)&cbItem);
				i++;
			}
		}

		FindClose(hFirstFile);
	}
}

