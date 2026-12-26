#include "stdafx.h"
#include <process.h>
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ShellFileOperations.h"
#include "../Storage/Hold.h"
#include "++Explorer.h"
#include "DrivesToolbar.h"

void Explorerplusplus::ApplyToolbarSettings(void)
{
	for (int i=0; i<NUM_MAIN_TOOLBARS; i++)
	{
		bool bVisible=false;
		switch (m_ToolbarInformation[i].wID)
		{
			case ID_MAINTOOLBAR:
				bVisible=m_bShowMainToolbar;  //MICHELE -> fare struct for toolbar info+show toolbar flag
			break;

			case ID_ADDRESSTOOLBAR:
				bVisible=m_bShowAddressBar;
			break;

			case ID_BOOKMARKSTOOLBAR:
				bVisible=m_bShowBookmarksToolbar;
			break;

			case ID_DRIVESTOOLBAR:
				bVisible=m_bShowDrivesToolbar;
			break;

			case ID_APPLICATIONSTOOLBAR:
				bVisible=m_bShowApplicationToolbar;
			break;
		}
		if (!bVisible)
			m_ToolbarInformation[i].fStyle|=RBBS_HIDDEN;
		if (m_bLockToolbars)
			m_ToolbarInformation[i].fStyle|=RBBS_NOGRIPPER;
	}
}

void Explorerplusplus::AdjustFolderPanePosition(void)
{
	RECT rc;
	GetClientRect(m_hContainer,&rc);
	int height=GetRectHeight(&rc);
	int IndentTop=0;
	int IndentBottom=0;
	if (m_hMainRebar)
	{
		RECT RebarRect;
		GetWindowRect(m_hMainRebar,&RebarRect);
		IndentTop+=RebarRect.bottom-RebarRect.top;
	}
	RECT m_hStatusBarRect;
	GetWindowRect(m_hStatusBar,&m_hStatusBarRect);
	IndentBottom+=m_hStatusBarRect.bottom-m_hStatusBarRect.top;
	if (m_bShowFolders)
	{
		RECT rcHolder;
		GetClientRect(m_hHolder,&rcHolder);
		SetWindowPos(m_hHolder,NULL,0,IndentTop,rcHolder.right,
		height-IndentBottom-IndentTop,SWP_SHOWWINDOW|SWP_NOZORDER);
	}
}

/* Returns true if the folder, a direct child of This PC, is currently listed in it by the shell. */
bool IsListedInThisPC(LPCITEMIDLIST pidlDrives,LPCITEMIDLIST pidlFolder)
{
	bool bListed=false;
	IShellFolder *pShellFolder=NULL;

	if (SUCCEEDED(SHBindToObject(NULL,pidlDrives,NULL,IID_PPV_ARGS(&pShellFolder))))
	{
		IEnumIDList *pEnumIDList=NULL;

		if (SUCCEEDED(pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnumIDList)) && pEnumIDList)
		{
			LPITEMIDLIST pidlChild=NULL;

			while (!bListed && pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
			{
				LPITEMIDLIST pidlComplete=ILCombine(pidlDrives,pidlChild);
				bListed=(ILIsEqual(pidlComplete,pidlFolder)!=FALSE);
				CoTaskMemFree(pidlComplete);
				CoTaskMemFree(pidlChild);
			}

			pEnumIDList->Release();
		}

		pShellFolder->Release();
	}

	return bListed;
}

/* Called a moment after a phone has been plugged in or out. The phone is shown or hidden in the treeview, and any tab that was
inside the phone goes to This PC. */
void Explorerplusplus::OnPortableDeviceChanged(void)
{
	LPITEMIDLIST pidlDrives=NULL;
	if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		return;

	int nTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	for (int i=0; i<nTabs; i++)
	{
		TCITEM tcItem;
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
		int iTabId=(int)tcItem.lParam;

		LPITEMIDLIST pidlCurrent=m_pShellBrowser[iTabId]->QueryCurrentDirectoryIdl();
		TCHAR szPath[MAX_PATH];

		// A folder on disk has a path. The folders inside a device (below This PC) do not
		if (pidlCurrent && ILIsParent(pidlDrives,pidlCurrent,FALSE) && !SHGetPathFromIDList(pidlCurrent,szPath))
		{
			// The device itself is the direct child of This PC that contains the folder
			LPITEMIDLIST pidlDevice=ILClone(pidlCurrent);
			while (!ILIsParent(pidlDrives,pidlDevice,TRUE))
			{
				if (!ILRemoveLastID(pidlDevice))
					break;
			}

			if (!IsListedInThisPC(pidlDrives,pidlDevice))
			{
				HRESULT hr=m_pShellBrowser[iTabId]->BrowseFolder(pidlDrives,SBSP_SAMEBROWSER|SBSP_ABSOLUTE);
				if (SUCCEEDED(hr))
					OnDirChanged(iTabId);
			}

			CoTaskMemFree(pidlDevice);
		}

		CoTaskMemFree(pidlCurrent);
	}

	m_pMyTreeView->SynchronizeItemByPidl(pidlDrives);
	CoTaskMemFree(pidlDrives);
}

/* A change reported by the Android driver: a phone has been plugged in or pulled out. */
void Explorerplusplus::OnStorageChange(LPARAM lParam)
{
	std::unique_ptr<StorageChange_t> pChange(reinterpret_cast<StorageChange_t *>(lParam));
	LPITEMIDLIST pidlDrives=NULL;

	/* Tabs that show the phone which is gone go to This PC. */
	if (pChange->Type==NStorage::CHANGE_DELETED && SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
	{
		int nTabs=TabCtrl_GetItemCount(m_hTabCtrl);
		for (int i=0; i<nTabs; i++)
		{
			TCITEM tcItem;
			tcItem.mask=TCIF_PARAM;
			TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
			int iTabId=(int)tcItem.lParam;

			if (!m_pShellBrowser[iTabId]->IsLocationFolder())
				continue;

			std::wstring strPath=m_pShellBrowser[iTabId]->QueryCurrentPlace()->Location.strPath;

			if (strPath.substr(0,strPath.find(L'\\'))!=pChange->strPath)
				continue;

			if (SUCCEEDED(m_pShellBrowser[iTabId]->BrowseFolder(pidlDrives,SBSP_SAMEBROWSER|SBSP_ABSOLUTE)))
				OnDirChanged(iTabId);
		}

		CoTaskMemFree(pidlDrives);
	}

	m_pMyTreeView->RefreshDevices();
}

HRESULT Explorerplusplus::OnDeviceChange(WPARAM wParam,LPARAM lParam)
{
	// A phone has been plugged in or out. It is not a volume, so it is handled separately, once the shell has caught up
	if ((wParam==DBT_DEVICEARRIVAL || wParam==DBT_DEVICEREMOVECOMPLETE) && lParam)
	{
		DEV_BROADCAST_HDR *dbhPortable=(DEV_BROADCAST_HDR*)lParam;
		if (dbhPortable->dbch_devicetype==DBT_DEVTYP_DEVICEINTERFACE &&
			IsEqualGUID(((DEV_BROADCAST_DEVICEINTERFACE*)dbhPortable)->dbcc_classguid,PORTABLE_DEVICE_INTERFACE_GUID))
		{
			SetTimer(m_hContainer,PORTABLE_DEVICE_TIMER_ID,PORTABLE_DEVICE_TIMER_ELAPSE,NULL);
			return TRUE;
		}
	}

	// Forward this notification out to all tabs
	int nTabs=TabCtrl_GetItemCount(m_hTabCtrl);
	for (int i=0; i<nTabs; i++)
	{
		TCITEM tcItem;
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
		m_pShellBrowser[(int)tcItem.lParam]->OnDeviceChange(wParam,lParam);
	}
	// Forward the message to the treeview, so that it can handle the message as well
	SendMessage(m_hTreeView,WM_DEVICECHANGE,wParam,lParam);

	switch (wParam)
	{
		// Device has being added/inserted into the system. Update the drives toolbar as necessary
		case DBT_DEVICEARRIVAL:
			{
				DEV_BROADCAST_HDR *dbh=(DEV_BROADCAST_HDR*)lParam;
				if (dbh->dbch_devicetype==DBT_DEVTYP_VOLUME)
				{
					DEV_BROADCAST_VOLUME *pdbv=(DEV_BROADCAST_VOLUME*)dbh;
					TCHAR chDrive, szDrive[3];
					int iBitIndex=-1;
					chDrive=GetFirstDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
					while (iBitIndex!=-1)
					{
						StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:"),chDrive);
						if (!(pdbv->dbcv_flags & DBTF_MEDIA))
							m_pDrivesToolbar->InsertDrive(szDrive);
						chDrive=GetNextDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
					}
				}
				return TRUE;
			}
			break;

		case DBT_DEVICEREMOVECOMPLETE:
			{
				DEV_BROADCAST_HDR *dbh=(DEV_BROADCAST_HDR *)lParam;
				if (dbh->dbch_devicetype==DBT_DEVTYP_VOLUME)
				{
					DEV_BROADCAST_VOLUME *pdbv=(DEV_BROADCAST_VOLUME*)dbh;

					TCHAR chDrive, szDrive[3];
					int iBitIndex=-1;
					chDrive=GetFirstDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
					while (iBitIndex!=-1)
					{
						StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:"),chDrive);
						if (!(pdbv->dbcv_flags & DBTF_MEDIA))
							m_pDrivesToolbar->RemoveDrive(szDrive);
						chDrive=GetNextDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
					}
				}
				return TRUE;
			}
			break;
	}
	return E_NOTIMPL;
}

HRESULT Explorerplusplus::TestListViewSelectionAttributes(SFGAOF *pItemAttributes)
{
	LPITEMIDLIST	pidlDirectory=NULL;
	LPITEMIDLIST	ridl=NULL;
	LPITEMIDLIST	pidlComplete=NULL;
	HRESULT			hr=E_FAIL;
	int				iSelected;

	/* With no attributes, none of the commands that depend on them is offered. */
	if (m_pActiveShellBrowser->IsLocationFolder())
		return E_FAIL;

	iSelected=ListView_GetNextItem(m_hActiveListView,-1,LVNI_SELECTED);

	if (iSelected!=-1)
	{
		pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

		ridl=m_pActiveShellBrowser->QueryItemRelativeIdl(iSelected);

		pidlComplete=ILCombine(pidlDirectory,ridl);

		hr=GetItemAttributes(pidlComplete,pItemAttributes);

		CoTaskMemFree(pidlComplete);
		CoTaskMemFree(ridl);
		CoTaskMemFree(pidlDirectory);
	}

	return hr;
}

HRESULT Explorerplusplus::TestTreeViewSelectionAttributes(SFGAOF *pItemAttributes)
{
	HTREEITEM		hItem;
	LPITEMIDLIST	pidl=NULL;
	HRESULT			hr=E_FAIL;

	hItem=TreeView_GetSelection(m_hTreeView);

	if (hItem && !GetTreeDevicePlace(hItem))
	{
		pidl=m_pMyTreeView->BuildPath(hItem);

		hr=GetItemAttributes(pidl,pItemAttributes);

		CoTaskMemFree(pidl);
	}

	return hr;
}

bool Explorerplusplus::IsRenamePossible(void)
{
	SFGAOF ItemAttributes=SFGAO_CANRENAME;
	if (SUCCEEDED(GetSelectionAttributes(&ItemAttributes)))
		return (ItemAttributes & SFGAO_CANRENAME)==SFGAO_CANRENAME;
	return false;
}

bool Explorerplusplus::IsDeletionPossible(void)
{
	SFGAOF ItemAttributes=SFGAO_CANDELETE;
	if (SUCCEEDED(GetSelectionAttributes(&ItemAttributes)))
		return (ItemAttributes & SFGAO_CANDELETE)==SFGAO_CANDELETE;
	return false;
}

HRESULT Explorerplusplus::GetSelectionAttributes(SFGAOF *pItemAttributes)
{
	HWND hFocus=GetFocus();
	if (hFocus==m_hActiveListView)
		return TestListViewSelectionAttributes(pItemAttributes);
	else if (hFocus==m_hTreeView)
		return TestTreeViewSelectionAttributes(pItemAttributes);
	return E_FAIL;
}

bool Explorerplusplus::CanShowFileProperties(void)
{
	SFGAOF ItemAttributes=SFGAO_HASPROPSHEET;
	if (SUCCEEDED(GetSelectionAttributes(&ItemAttributes)))
		return (ItemAttributes & SFGAO_HASPROPSHEET)==SFGAO_HASPROPSHEET;
	return false;
}

bool Explorerplusplus::CanCutOrCopySelection(void)
{
	HWND hFocus=GetFocus();
	if (hFocus==m_hActiveListView)
		return AreAllSelectedFilesReal();
	else if (hFocus==m_hTreeView)
	{
		HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
		if (hItem && !GetTreeDevicePlace(hItem))
		{
			LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
			SFGAOF Attributes=SFGAO_CANCOPY;
			HRESULT hr=GetItemAttributes(pidl,&Attributes);
			CoTaskMemFree(pidl);
			if (hr==S_OK)
				return true;
		}
	}
	return false;
}

bool Explorerplusplus::CanPaste(void)
{
	// Check whether the drop source has the type of data that is needed for this drag operation
	std::list<FORMATETC> ftcList;
	CDropHandler::GetDropFormats(ftcList);
	bool bDataAvailable=false;
	for each (auto ftc in ftcList)
	{
		if (IsClipboardFormatAvailable(ftc.cfFormat))
		{
			bDataAvailable=TRUE;
			break;
		}
	}

	HWND hFocus=GetFocus();
	if (hFocus==m_hActiveListView)
		return bDataAvailable && m_pActiveShellBrowser->CanCreate();
	else if (hFocus==m_hTreeView)
	{
		HTREEITEM hItem=TreeView_GetSelection(m_hTreeView);
		if (hItem && !GetTreeDevicePlace(hItem))
		{
			LPITEMIDLIST pidl=m_pMyTreeView->BuildPath(hItem);
			SFGAOF Attributes=SFGAO_FILESYSTEM;
			HRESULT hr=GetItemAttributes(pidl,&Attributes);
			/* A folder inside a device is not a file system folder, but items can be pasted into it if the device allows it. */
			bool bDeviceFolderWritable=(hr==S_FALSE && NShellFileOperations::IsFolderWritable(pidl));
			CoTaskMemFree(pidl);
			if (hr==S_OK)
				return bDataAvailable;
			if (bDeviceFolderWritable)
				return bDataAvailable;
		}
	}
	return false;
}

bool Explorerplusplus::AreAllSelectedFilesReal(void)
{
	if (!m_nSelected)
		return false;
	int iItem=-1;
	while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
	{
		if (!m_pActiveShellBrowser->IsFileReal(iItem))
			return false;
	}
	return true;
}

/* Shows a moving bar in the status bar while the folder of the active tab is being listed. */
void Explorerplusplus::UpdateLoadingIndicator(void)
{
	bool bLoading=(m_pActiveShellBrowser && m_pActiveShellBrowser->IsEnumerating());

	if (bLoading)
	{
		if (!m_hLoadingProgress)
		{
			m_hLoadingProgress=CreateWindow(PROGRESS_CLASS,NULL,WS_CHILD|PBS_MARQUEE,0,0,0,0,m_hStatusBar,NULL,GetModuleHandle(0),NULL);
			SendMessage(m_hLoadingProgress,PBM_SETMARQUEE,TRUE,0);
		}

		RECT rc;
		SendMessage(m_hStatusBar,SB_GETRECT,2,(LPARAM)&rc);
		SetWindowPos(m_hLoadingProgress,NULL,rc.left+2,rc.top+2,rc.right-rc.left-24,rc.bottom-rc.top-4,SWP_NOZORDER|SWP_SHOWWINDOW);
	}
	else if (m_hLoadingProgress)
	{
		DestroyWindow(m_hLoadingProgress);
		m_hLoadingProgress=NULL;
	}
}

HRESULT Explorerplusplus::HandleStatusText(void)
{
	TCHAR	szItemsSelected[64];
	TCHAR	lpszSizeBuffer[32];
	TCHAR	szBuffer[64];
	TCHAR	*szNumSelected=NULL;
	
	int nTotal=m_pActiveShellBrowser->m_nTotalItems;
	int nFilesSelected=m_pActiveShellBrowser->m_NumFilesSelected;
	int nFoldersSelected=m_pActiveShellBrowser->m_NumFoldersSelected;
	bool bLoading=m_pActiveShellBrowser->IsEnumerating();

	if (nFilesSelected+nFoldersSelected)
	{
		szNumSelected=PrintComma(nFilesSelected+nFoldersSelected);
		if ((nFilesSelected+nFoldersSelected)==1)
			StringCchPrintf(szItemsSelected,SIZEOF_ARRAY(szItemsSelected),_T("%s %s"),szNumSelected,_T("item selected"));
		else
			StringCchPrintf(szItemsSelected,SIZEOF_ARRAY(szItemsSelected),_T("%s %s"),szNumSelected,_T("items selected"));
	}
	else
	{
		szNumSelected=PrintComma(nTotal);
		if (bLoading)
			StringCchPrintf(szItemsSelected,SIZEOF_ARRAY(szItemsSelected),_T("Loading... %s items"),szNumSelected);
		else if (nTotal==1)
			StringCchPrintf(szItemsSelected,SIZEOF_ARRAY(szItemsSelected),_T("%s %s"),szNumSelected,_T("item"));
		else
			StringCchPrintf(szItemsSelected,SIZEOF_ARRAY(szItemsSelected),_T("%s %s"),szNumSelected,_T("items"));
	}
	SendMessage(m_hStatusBar,SB_SETTEXT,(WPARAM)0|0,(LPARAM)szItemsSelected);

	if (m_pActiveShellBrowser->m_bVirtualFolder && !m_pActiveShellBrowser->IsLocationFolder())
		StringCchCopy(lpszSizeBuffer,SIZEOF_ARRAY(lpszSizeBuffer),_T("Virtual Folder"));
	else
	{
		if (nFilesSelected)
		{
			// Show size of currently selected files
			FormatSizeString(m_pActiveShellBrowser->m_ulFileSelectionSize,lpszSizeBuffer,SIZEOF_ARRAY(lpszSizeBuffer));
		}
		else
		{
			// No files or only folders selected. Show total size
			FormatSizeString(m_pActiveShellBrowser->m_ulTotalDirSize,lpszSizeBuffer,SIZEOF_ARRAY(lpszSizeBuffer));
		}
	}
	SendMessage(m_hStatusBar,SB_SETTEXT,(WPARAM)1|0,(LPARAM)lpszSizeBuffer);

	/* While a folder is being listed, this part holds the progress bar. The free space is also left out, since asking for it may be
	slow on a slow drive, and this is updated many times. */
	UpdateLoadingIndicator();
	bool bFreeSpace=false;
	if (!bLoading)
	{
		if (m_pActiveShellBrowser->m_bVirtualFolder)
			bFreeSpace=CreateDeviceFreeSpaceString(szBuffer,SIZEOF_ARRAY(szBuffer));
		else
			bFreeSpace=CreateDriveFreeSpaceString(m_CurrentDirectory,szBuffer,SIZEOF_ARRAY(szBuffer));
	}
	if (!bFreeSpace)
		StringCchCopy(szBuffer,SIZEOF_ARRAY(szBuffer),EMPTY_STRING);
	SendMessage(m_hStatusBar,SB_SETTEXT,(WPARAM)2|0,(LPARAM)szBuffer);

	return S_OK;
}

void Explorerplusplus::DirectoryAlteredCallback(TCHAR *szFileName,DWORD dwAction,void *pData)
{
	EnterCriticalSection(&g_csDirMonCallback);
	DirectoryAltered_t *pDirectoryAltered=(DirectoryAltered_t*)pData;
	Explorerplusplus *pContainer=(Explorerplusplus*)pDirectoryAltered->pData;
	if (pContainer->m_bTabsMap[pDirectoryAltered->iIndex])	// Does this tab still exist?
		pContainer->m_pShellBrowser[pDirectoryAltered->iIndex]->FilesModified(dwAction,szFileName,pDirectoryAltered->iIndex,pDirectoryAltered->iFolderIndex);
	LeaveCriticalSection(&g_csDirMonCallback);
}

bool Explorerplusplus::CreateDriveFreeSpaceString(TCHAR *szPath,TCHAR *szBuffer,int nBuffer)
{
	ULARGE_INTEGER TotalNumberOfBytes, TotalNumberOfFreeBytes, BytesAvailableToCaller;
	if (GetDiskFreeSpaceEx(szPath,&BytesAvailableToCaller,&TotalNumberOfBytes,&TotalNumberOfFreeBytes)==0)
		return false;

	FormatFreeSpaceString(TotalNumberOfBytes.QuadPart,TotalNumberOfFreeBytes.QuadPart,szBuffer,nBuffer);
	return true;
}

void Explorerplusplus::FormatFreeSpaceString(ULONGLONG ullTotal,ULONGLONG ullFree,TCHAR *szBuffer,int nBuffer)
{
	ULARGE_INTEGER nFreeBytes;
	nFreeBytes.QuadPart=ullFree;
	TCHAR szFreeSpace[32];
	FormatSizeString(nFreeBytes,szFreeSpace,SIZEOF_ARRAY(szFreeSpace));
	StringCchPrintf(szBuffer,nBuffer,_T("%s %s (%.0f%%)"),szFreeSpace,_T("free"),ullTotal ? ullFree*100.0/ullTotal : 0.0);
}

/* A device may take long to say how much space it has (for example while it is being listed), so it is asked by a thread, and the
status bar is filled in when the answer arrives. */
struct DeviceSpaceRequest_t
{
	HWND hNotify;
	LPITEMIDLIST pidlFolder; // NULL for a device driver, which has the two below instead
	std::shared_ptr<NStorage::IStorageProvider> pProvider;
	std::wstring strPath;
	bool bKnown;
	ULONGLONG ullTotal;
	ULONGLONG ullFree;
};

/* An answer is used for this long before the device is asked again. */
static const DWORD DEVICE_SPACE_MAX_AGE_MS=5000;

static unsigned __stdcall DeviceSpaceThreadProc(void *pParam)
{
	DeviceSpaceRequest_t *pRequest=static_cast<DeviceSpaceRequest_t *>(pParam);
	HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);

	if (pRequest->pProvider)
	{
		NStorage::Space_t Space={};
		pRequest->bKnown=SUCCEEDED(pRequest->pProvider->GetSpace(pRequest->strPath.c_str(),&Space));
		pRequest->ullTotal=Space.ullTotal;
		pRequest->ullFree=Space.ullFree;
	}
	else
		pRequest->bKnown=GetDeviceSpace(pRequest->pidlFolder,&pRequest->ullTotal,&pRequest->ullFree);

	if (!PostMessage(pRequest->hNotify,WM_USER_DEVICESPACE,0,(LPARAM)pRequest))
	{
		CoTaskMemFree(pRequest->pidlFolder);
		delete pRequest;
	}
	if (SUCCEEDED(hr))
		CoUninitialize();
	return 0;
}

/* Returns the free space of the device that the current folder is in, if it has been read. If it is not, or it is old, it is asked
for, and the status bar is updated once it is known. */
bool Explorerplusplus::CreateDeviceFreeSpaceString(TCHAR *szBuffer,int nBuffer)
{
	/* A folder of a device driver has no PIDL. The space is that of its storage, so one answer does for all its folders. */
	bool bLocation=m_pActiveShellBrowser->IsLocationFolder();
	NStorage::IStorageProvider *pProvider=bLocation ? m_PhoneDriver.GetProvider() : NULL;
	std::wstring strStorage;

	if (bLocation)
	{
		if (!pProvider)
			return false;

		const std::wstring &strPath=m_pActiveShellBrowser->QueryCurrentLocation().strPath;
		size_t uSeparator=strPath.find(L'\\');

		if (uSeparator!=std::wstring::npos)
			uSeparator=strPath.find(L'\\',uSeparator+1);

		strStorage=strPath.substr(0,uSeparator);
	}

	LPITEMIDLIST pidlFolder=bLocation ? NULL : m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	bool bSameFolder=bLocation ? (m_strDeviceSpace==strStorage) :
		(m_pidlDeviceSpace && ILIsEqual(m_pidlDeviceSpace,pidlFolder));
	bool bResult=false;
	if (bSameFolder && m_bDeviceSpaceKnown)
	{
		FormatFreeSpaceString(m_ullDeviceTotal,m_ullDeviceFree,szBuffer,nBuffer);
		bResult=true;
	}

	bool bOld=(!bSameFolder || GetTickCount()-m_dwDeviceSpaceTick>=DEVICE_SPACE_MAX_AGE_MS);
	bool bAsked=bLocation ? (m_strDeviceSpacePending==strStorage) :
		(m_pidlDeviceSpacePending && ILIsEqual(m_pidlDeviceSpacePending,pidlFolder));
	if (bOld && !bAsked)
	{
		DeviceSpaceRequest_t *pRequest=new DeviceSpaceRequest_t;
		pRequest->hNotify=m_hContainer;
		pRequest->pidlFolder=bLocation ? NULL : ILClone(pidlFolder);

		if (bLocation)
		{
			pRequest->pProvider=NStorage::HoldProvider(pProvider);
			pRequest->strPath=strStorage;
		}

		HANDLE hThread=(HANDLE)_beginthreadex(NULL,0,DeviceSpaceThreadProc,pRequest,0,NULL);
		if (hThread)
		{
			CloseHandle(hThread);
			CoTaskMemFree(m_pidlDeviceSpacePending);
			m_pidlDeviceSpacePending=bLocation ? NULL : ILClone(pidlFolder);
			m_strDeviceSpacePending=strStorage;
		}
		else
		{
			CoTaskMemFree(pRequest->pidlFolder);
			delete pRequest;
		}
	}
	CoTaskMemFree(pidlFolder);
	return bResult;
}

void Explorerplusplus::OnDeviceSpace(LPARAM lParam)
{
	DeviceSpaceRequest_t *pRequest=reinterpret_cast<DeviceSpaceRequest_t *>(lParam);
	/* Only the latest request counts. The user may have moved on since an earlier one was made. */
	bool bLatest=pRequest->pProvider ? (m_strDeviceSpacePending==pRequest->strPath) :
		(m_pidlDeviceSpacePending && ILIsEqual(m_pidlDeviceSpacePending,pRequest->pidlFolder));

	if (bLatest)
	{
		m_strDeviceSpacePending.clear();
		m_strDeviceSpace=pRequest->strPath;
		CoTaskMemFree(m_pidlDeviceSpacePending);
		m_pidlDeviceSpacePending=NULL;
		CoTaskMemFree(m_pidlDeviceSpace);
		m_pidlDeviceSpace=pRequest->pidlFolder;
		pRequest->pidlFolder=NULL;
		m_bDeviceSpaceKnown=pRequest->bKnown;
		m_ullDeviceTotal=pRequest->ullTotal;
		m_ullDeviceFree=pRequest->ullFree;
		m_dwDeviceSpaceTick=GetTickCount();
		HandleStatusText();
	}
	CoTaskMemFree(pRequest->pidlFolder);
	delete pRequest;
}
bool Explorerplusplus::CheckItemSelection(void)
{
	HWND hFocus=GetFocus();
	if (hFocus==m_hActiveListView && ListView_GetSelectedCount(m_hActiveListView)>0)
		return true;
	else if (hFocus==m_hTreeView && TreeView_GetSelection(m_hTreeView))
		return true;
	else
	  return false;
}

int Explorerplusplus::LookupColumnNameStringIndex(int iColumnId)
{
	switch (iColumnId)
	{
	case CM_NAME:
		return IDS_COLUMN_NAME_NAME;
		break;

	case CM_TYPE:
		return IDS_COLUMN_NAME_TYPE;
		break;

	case CM_SIZE:
		return IDS_COLUMN_NAME_SIZE;
		break;

	case CM_DATEMODIFIED:
		return IDS_COLUMN_NAME_DATEMODIFIED;
		break;

	case CM_ATTRIBUTES:
		return IDS_COLUMN_NAME_ATTRIBUTES;
		break;

	case CM_TOTALSIZE:
		return IDS_COLUMN_NAME_TOTALSIZE;
		break;

	case CM_FREESPACE:
		return IDS_COLUMN_NAME_FREESPACE;
		break;

	case CM_NUMPRINTERDOCUMENTS:
		return IDS_COLUMN_NAME_NUMPRINTERDOCUMENTS;
		break;

	case CM_PRINTERSTATUS:
		return IDS_COLUMN_NAME_PRINTERSTATUS;
		break;
	}
	return 0;
}