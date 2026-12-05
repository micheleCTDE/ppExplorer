#include "stdafx.h"
#include <vector>
#include "ShellHelper.h"
#include "FileContextMenuManager.h"
#include "Macros.h"

LRESULT CALLBACK ShellMenuHookProcStub(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

CFileContextMenuManager::CFileContextMenuManager(HWND hwnd,std::list<CFCMIdlList> idlLists)
{
	m_hwnd=hwnd;

	for each (auto listEntry in idlLists)
	{
		HRESULT hr;
		IShellFolder *pShellFolder;
		IContextMenu *pContextMenu=NULL;
		if (listEntry.idlItems.size()==0)
		{
			// Context menu for drive toolbar item
			LPCITEMIDLIST pidlRelative;
			hr=SHBindToParent(listEntry.idlParent,IID_IShellFolder,(void**)(&pShellFolder),&pidlRelative);
			if (SUCCEEDED(hr))
			{
				hr=pShellFolder->GetUIObjectOf(hwnd,1,&pidlRelative,IID_IContextMenu,0,(void**)(&pContextMenu));
				pShellFolder->Release();
			}
		}
		else
		{
			// Context menu for list of files
			if (IsDesktop(listEntry.idlParent))
				hr=SHGetDesktopFolder(&pShellFolder);
			else
			{
				IShellFolder *pDesktopFolder;
				SHGetDesktopFolder(&pDesktopFolder);
				hr=pDesktopFolder->BindToObject(listEntry.idlParent,NULL,IID_IShellFolder,(void**)(&pShellFolder));
				pDesktopFolder->Release();
			}
			if (SUCCEEDED(hr))
			{
				std::vector<LPITEMIDLIST> pidlItemVector(listEntry.idlItems.begin(),listEntry.idlItems.end());
				hr=pShellFolder->GetUIObjectOf(hwnd,(UINT)(listEntry.idlItems.size()),const_cast<LPCITEMIDLIST*>(&pidlItemVector[0]),
																			 IID_IContextMenu,0,(void**)(&pContextMenu));
				pShellFolder->Release();
			}
		}

		if (SUCCEEDED(hr))
		{
			CFCMIdlList idlList;
			idlList.pCM1=NULL;
			idlList.pCM2=NULL;
			idlList.pCM3=NULL;
			idlList.pContext=NULL;
			idlList.idlParent=ILClone(listEntry.idlParent);
			for each (auto pidl in listEntry.idlItems)
				idlList.idlItems.push_back(ILClone(pidl));

			// First, try to get IContextMenu3, then IContextMenu2, and if neither of these are available, IContextMenu
			hr=pContextMenu->QueryInterface(IID_IContextMenu3,(void**)(&idlList.pCM3));
			idlList.pContext=idlList.pCM3;
			if (FAILED(hr))
			{
				hr=pContextMenu->QueryInterface(IID_IContextMenu2,(void**)(&idlList.pCM2));
				idlList.pContext=idlList.pCM2;
				if (FAILED(hr))
				{
					hr=pContextMenu->QueryInterface(IID_IContextMenu,(void**)(&idlList.pCM1));
					idlList.pContext=idlList.pCM1;
				}
			}
			m_idlLists.push_back(idlList);

			if (pContextMenu)
				pContextMenu->Release();
		}
	}
}

CFileContextMenuManager::~CFileContextMenuManager()
{
	for each (auto list in m_idlLists)
	{
		CoTaskMemFree(list.idlParent);
		list.pContext=NULL;
		if (list.pCM1)
			list.pCM1->Release();
		if (list.pCM2)
			list.pCM2->Release();
		if (list.pCM3)
			list.pCM3->Release();
		for each (auto idl in list.idlItems)
			CoTaskMemFree(idl);
	}
}

HRESULT CFileContextMenuManager::ShowMenu(IFileContextMenuExternal *pfcme,int iMinID,int iMaxID,POINT *ppt,DWORD_PTR dwData,
																					BOOL bRename,BOOL bExtended)
{
	if (!pfcme || iMaxID<=iMinID || !ppt || !m_idlLists.size())
		return E_FAIL;

	m_iMinID=iMinID;
	m_iMaxID=iMaxID;
	UINT uFlags=CMF_NORMAL;
	if (bExtended)
		uFlags|=CMF_EXTENDEDVERBS;
	if (bRename)
		uFlags|=CMF_CANRENAME;
	HMENU hMenu=CreatePopupMenu();

	bool bMenuTracked=false;
	int iCmd=0;
	for each (auto idlList in m_idlLists)
	{
		idlList.pContext->QueryContextMenu(hMenu,0,iMinID,iMaxID,uFlags);
		// Allow the caller to add custom entries to the menu
		pfcme->AddMenuEntries(idlList,dwData,hMenu);

		if (!bMenuTracked)
		{
			bMenuTracked=true;
			if (idlList.pCM3 || idlList.pCM2)
			{
				// Subclass the owner window, so that the shell can handle menu messages
				SetWindowSubclass(m_hwnd,ShellMenuHookProcStub,CONTEXT_MENU_SUBCLASS_ID,(DWORD_PTR)(this));
			}
			iCmd=TrackPopupMenu(hMenu,TPM_LEFTALIGN|TPM_RETURNCMD,ppt->x,ppt->y,0,m_hwnd,NULL);
			if (idlList.pCM3 || idlList.pCM2)
			{
				// Restore previous window procedure
				RemoveWindowSubclass(m_hwnd,ShellMenuHookProcStub,CONTEXT_MENU_SUBCLASS_ID);
			}
		}

		// Was a shell menu item selected, or one of the custom entries?
		if (iCmd>=iMinID && iCmd<=iMaxID)
		{
			BOOL bHandled=FALSE;
			TCHAR szCmd[64];
			HRESULT hr=idlList.pContext->GetCommandString(iCmd-iMinID,GCS_VERB,NULL,(LPSTR)(szCmd),SIZEOF_ARRAY(szCmd));
			if (SUCCEEDED(hr))
				bHandled=pfcme->HandleShellMenuItem(idlList,dwData,szCmd);

			if (!bHandled)
			{
				CMINVOKECOMMANDINFO	cmici;
				cmici.cbSize=sizeof(CMINVOKECOMMANDINFO);
				cmici.fMask=0;
				cmici.hwnd=m_hwnd;
				cmici.lpVerb=(LPCSTR)MAKEWORD(iCmd-iMinID,0);
				cmici.lpParameters=NULL;
				cmici.lpDirectory=NULL;
				cmici.nShow=SW_SHOW;
				idlList.pContext->InvokeCommand(&cmici);
			}
		}
		else
		{
			// Custom menu entry, so pass back to caller
			pfcme->HandleCustomMenuItem(idlList,iCmd);
		}
	}

	DestroyMenu(hMenu);
	return S_OK;
}

LRESULT CALLBACK ShellMenuHookProcStub(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	CFileContextMenuManager *pfcmm=reinterpret_cast<CFileContextMenuManager*>(dwRefData);
	return pfcmm->ShellMenuHookProc(hwnd,Msg,wParam,lParam,dwRefData);
}

LRESULT CALLBACK CFileContextMenuManager::ShellMenuHookProc(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,DWORD_PTR dwRefData)
{
	auto idlGroupItr=m_idlLists.begin();
	switch (uMsg)
	{
		case WM_MEASUREITEM:
			// wParam is 0 if this item was sent by a menu
			if (wParam==0)
			{
				if (idlGroupItr->pCM3)
					idlGroupItr->pCM3->HandleMenuMsg2(uMsg,wParam,lParam,NULL);
				else if (idlGroupItr->pCM2)
					idlGroupItr->pCM2->HandleMenuMsg(uMsg,wParam,lParam);
				return TRUE;
			}
		break;

		case WM_DRAWITEM:
			if (wParam==0)
			{
				if (idlGroupItr->pCM3)
					idlGroupItr->pCM3->HandleMenuMsg2(uMsg,wParam,lParam,NULL);
				else if (idlGroupItr->pCM2)
					idlGroupItr->pCM2->HandleMenuMsg(uMsg,wParam,lParam);
			}
			return TRUE;
		break;

		case WM_INITMENUPOPUP:
			{
				if (idlGroupItr->pCM3)
					idlGroupItr->pCM3->HandleMenuMsg2(uMsg,wParam,lParam,NULL);
				else if (idlGroupItr->pCM2)
					idlGroupItr->pCM2->HandleMenuMsg(uMsg,wParam,lParam);
			}
			break;
	}

	return DefSubclassProc(hwnd,uMsg,wParam,lParam);
}