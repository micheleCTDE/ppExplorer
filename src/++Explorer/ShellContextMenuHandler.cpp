#include "stdafx.h"
#include "++Explorer.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ShellFileOperations.h"
#include "../Helper/Macros.h"


#define MENU_OPEN_IN_NEW_TAB	(MAX_SHELL_MENU_ID+1)

void Explorerplusplus::AddMenuEntries(CFCMIdlList& idlList,DWORD_PTR dwData,HMENU hMenu)
{
	if (!dwData)
		return;

	DWORD dwFrom=*((DWORD*)(dwData));

	bool AddNewTabMenuItem=false;
	if (dwFrom==FROM_LISTVIEW)
	{
		if (idlList.idlItems.size()==1)
		{
			SFGAOF FileAttributes=SFGAO_FOLDER;
			LPITEMIDLIST pidlComplete=ILCombine(idlList.idlParent,idlList.idlItems.front());
			GetItemAttributes(pidlComplete,&FileAttributes);
			CoTaskMemFree(pidlComplete);

			if (FileAttributes & SFGAO_FOLDER)
				AddNewTabMenuItem=true;
		}
	}
	else if (dwFrom==FROM_TREEVIEW || dwFrom==FROM_DRIVEBAR)
		AddNewTabMenuItem=true;

	if (AddNewTabMenuItem)
	{
		MENUITEMINFO mii;
		mii.cbSize=sizeof(mii);
		mii.fMask=MIIM_STRING|MIIM_ID;
		mii.wID=MENU_OPEN_IN_NEW_TAB;
		mii.dwTypeData=_T("Open in New Tab");
		InsertMenuItem(hMenu,1,TRUE,&mii);
	}
}

BOOL Explorerplusplus::HandleShellMenuItem(CFCMIdlList& idlList,DWORD_PTR dwData,TCHAR *szCmd)
{
	DWORD dwFrom=*((DWORD*)(dwData));

	if (StrCmpI(szCmd,_T("open"))==0)
	{
		/* If ppidl is NULL, open the item specified by pidlParent in the current listview. 
		If ppidl is not NULL, open each of the items specified in ppidl. */
		if (idlList.idlItems.size()==0)
			OpenItem(idlList.idlParent,false);
		else
		{
			for each (auto pidl in idlList.idlItems)
			{
				LPITEMIDLIST pidlComplete=ILCombine(idlList.idlParent,pidl);
				OpenItem(pidlComplete,false);
				CoTaskMemFree(pidlComplete);
			}
		}
		m_bTreeViewOpenInNewTab=TRUE;
		return TRUE;
	}
	else if (StrCmpI(szCmd,_T("rename"))==0)
	{
		if (dwFrom==FROM_LISTVIEW)
			OnFileRename(IDM_FILE_RENAME);
		else if (dwFrom==FROM_TREEVIEW)
			OnTreeViewFileRename();
		return TRUE;
	}
	else if (StrCmpI(szCmd,_T("copy"))==0)
	{
		if (dwFrom==FROM_LISTVIEW)
			OnListViewCopy(true);
		else if (dwFrom==FROM_TREEVIEW)
			OnTreeViewCopy(true);
		return TRUE;
	}
	else if (StrCmpI(szCmd,_T("cut"))==0)
	{
		if (dwFrom==FROM_LISTVIEW)
			OnListViewCopy(false);
		else if (dwFrom==FROM_TREEVIEW)
			OnTreeViewCopy(false);
		return TRUE;
	}
	else if (StrCmpI(szCmd,_T("delete"))==0)
	{
		/* The shell does not tell this program when it deletes an item inside a device, since nothing watches a device. Such items
		are deleted here instead, so that the list and the tree are updated. Items on disk are left to the shell. */
		std::list<LPITEMIDLIST> pidlList;
		bool bAllDeviceItems=!idlList.idlItems.empty();

		for each (auto pidl in idlList.idlItems)
		{
			LPITEMIDLIST pidlComplete=ILCombine(idlList.idlParent,pidl);
			pidlList.push_back(pidlComplete);

			if (!NShellFileOperations::IsDeletableDeviceItem(pidlComplete))
				bAllDeviceItems=false;
		}

		if (bAllDeviceItems)
			DeleteDeviceItems(pidlList);

		for each (auto pidlComplete in pidlList)
			CoTaskMemFree(pidlComplete);

		return bAllDeviceItems;
	}
	return FALSE;
}

void Explorerplusplus::HandleCustomMenuItem(CFCMIdlList& idlList,int iCmd)
{
	switch (iCmd)
	{
		case MENU_OPEN_IN_NEW_TAB:
			{
				LPITEMIDLIST pidlComplete;
				bool bOpenInNewTab;
				if (idlList.idlItems.size()!=0)
				{
					std::vector<LPITEMIDLIST> pidlItemVector(idlList.idlItems.begin(),idlList.idlItems.end());
					pidlComplete=ILCombine(idlList.idlParent,pidlItemVector[0]);
					bOpenInNewTab=false;
				}
				else
				{
					pidlComplete=ILClone(idlList.idlParent);
					bOpenInNewTab=true;
				}

				BrowseFolder(pidlComplete,SBSP_ABSOLUTE,true,true);
				m_bTreeViewOpenInNewTab=TRUE;
				CoTaskMemFree(pidlComplete);
			}
			break;
	}
}

HRESULT Explorerplusplus::ShowMultipleFileProperties(LPITEMIDLIST pidlDirectory,LPCITEMIDLIST *ppidl,int nFiles)
{
	return ExecuteActionFromContextMenu(pidlDirectory,ppidl,nFiles,_T("properties"),0);
}

HRESULT Explorerplusplus::ExecuteActionFromContextMenu(LPITEMIDLIST pidlDirectory,LPCITEMIDLIST *ppidl,int nFiles,TCHAR *szAction,
																											 DWORD fMask)
{
	if (!pidlDirectory || !szAction)
		return -1;

	IShellFolder		*pDesktopFolder=NULL;
	IShellFolder		*pShellParentFolder=NULL;
	IShellFolder		*pShellFolder=NULL;
	IContextMenu		*pContext=NULL;
	LPITEMIDLIST		pidlRelative=NULL;
	CMINVOKECOMMANDINFO	cmici;
	HRESULT				hr=S_FALSE;
	char				szActionA[32];

	if (!nFiles)
	{
		hr=SHBindToParent(pidlDirectory,IID_IShellFolder,(void **)&pShellParentFolder,(LPCITEMIDLIST *)&pidlRelative);
		if (SUCCEEDED(hr))
		{
			hr=pShellParentFolder->GetUIObjectOf(m_hContainer,1,(LPCITEMIDLIST *)&pidlRelative,IID_IContextMenu,0,(LPVOID *)&pContext);
			pShellParentFolder->Release();
			pShellParentFolder=NULL;
		}
	}
	else
	{
		hr=SHGetDesktopFolder(&pDesktopFolder);
		if (SUCCEEDED(hr))
		{
			if (IsDesktop(pidlDirectory))
				hr=pDesktopFolder->GetUIObjectOf(m_hContainer,nFiles,(LPCITEMIDLIST *)ppidl,IID_IContextMenu,0,(LPVOID *)&pContext);
			else
			{
				hr=pDesktopFolder->BindToObject(pidlDirectory,NULL,IID_IShellFolder,(LPVOID *)&pShellFolder);
				if (SUCCEEDED(hr))
				{
					hr=pShellFolder->GetUIObjectOf(m_hContainer,nFiles,(LPCITEMIDLIST *)ppidl,IID_IContextMenu,0,(LPVOID *)&pContext);
					pShellFolder->Release();
					pShellFolder=NULL;
				}
			}
			pDesktopFolder->Release();
			pDesktopFolder=NULL;
		}
	}

	if (pContext)
	{
		// Action string MUST be ANSI
		WideCharToMultiByte(CP_ACP,0,szAction,-1,szActionA,SIZEOF_ARRAY(szActionA),NULL,NULL);
		cmici.cbSize=sizeof(CMINVOKECOMMANDINFO);
		cmici.fMask=fMask;
		cmici.hwnd=m_hContainer;
		cmici.lpVerb=szActionA;
		cmici.lpParameters=NULL;
		cmici.lpDirectory=NULL;
		cmici.nShow=SW_SHOW;
		hr=pContext->InvokeCommand(&cmici);
		pContext->Release();
		pContext=NULL;
	}

	return hr;
}
