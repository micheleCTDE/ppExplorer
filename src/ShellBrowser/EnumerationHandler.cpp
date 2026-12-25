#include "stdafx.h"
#include <oleauto.h>
#include <process.h>
#include "ShellBrowser.h"
#include "../Helper/DiskListing.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"

/* Folders are listed by a thread of their own, so that a large or slow folder does not freeze the window. The thread only reads
from the shell and the disk. Everything that touches the browser is done on the main thread, from a timer. */

/* How long navigation waits for the listing to finish before the items are shown as they arrive. Most folders finish within it,
and are then shown in one go. */
static const DWORD ENUM_WAIT_MS=200;
/* The timer that takes the items read so far, and the number of items it takes at most each time, so that the window stays
responsive. */
static const UINT ENUM_TIMER_ELAPSE=50;
static const size_t ENUM_BATCH_SIZE=1000;
static const UINT_PTR ENUM_TIMER_ID_BASE=0x5000;
/* The list is sorted again while items arrive, at most this often. */
static const DWORD ENUM_SORT_INTERVAL_MS=500;

/* Shell property keys for the details of items that have no file system path (System.Size, System.DateModified and
System.ItemTypeText). They are defined here, so that the property system library does not need to be linked. */
static const PROPERTYKEY s_pkeyShellSize={{0xB725F130,0x47EF,0x101A,{0xA5,0xF1,0x02,0x60,0x8C,0x9E,0xEB,0xAC}},12};
static const PROPERTYKEY s_pkeyShellDateModified={{0xB725F130,0x47EF,0x101A,{0xA5,0xF1,0x02,0x60,0x8C,0x9E,0xEB,0xAC}},14};
static const PROPERTYKEY s_pkeyShellItemTypeText={{0xB725F130,0x47EF,0x101A,{0xA5,0xF1,0x02,0x60,0x8C,0x9E,0xEB,0xAC}},4};

/* Reads a number detail. Returns false if the shell gives no number for it. */
static bool GetDetailUInt64(IShellFolder2 *pShellFolder2,LPCITEMIDLIST pidlRelative,const PROPERTYKEY &key,ULONGLONG *pullValue)
{
	VARIANT var;
	VariantInit(&var);
	bool bFound=false;
	if (SUCCEEDED(pShellFolder2->GetDetailsEx(pidlRelative,&key,&var)))
	{
		switch (var.vt)
		{
			case VT_UI8:
				*pullValue=var.ullVal;
				bFound=true;
				break;
			case VT_I8:
				*pullValue=(ULONGLONG)var.llVal;
				bFound=true;
				break;
			case VT_UI4:
				*pullValue=var.ulVal;
				bFound=true;
				break;
		}
	}
	VariantClear(&var);
	return bFound;
}

/* Reads a file time detail. The shell returns it as VT_FILETIME, which VARIANT does not name, so the value is read from the
64 bit member that VARIANT shares with PROPVARIANT. */
static bool GetDetailFileTime(IShellFolder2 *pShellFolder2,LPCITEMIDLIST pidlRelative,const PROPERTYKEY &key,FILETIME *pFileTime)
{
	VARIANT var;
	VariantInit(&var);
	bool bFound=false;
	if (SUCCEEDED(pShellFolder2->GetDetailsEx(pidlRelative,&key,&var)) && var.vt==VT_FILETIME)
	{
		pFileTime->dwLowDateTime=(DWORD)(var.ullVal & 0xFFFFFFFF);
		pFileTime->dwHighDateTime=(DWORD)(var.ullVal >> 32);
		bFound=true;
		var.vt=VT_EMPTY;
	}
	VariantClear(&var);
	return bFound;
}

/* Reads a text detail. The shell returns it as a BSTR, or as a string that must be freed with CoTaskMemFree(). */
static bool GetDetailString(IShellFolder2 *pShellFolder2,LPCITEMIDLIST pidlRelative,const PROPERTYKEY &key,TCHAR *szValue,int cchValue)
{
	VARIANT var;
	VariantInit(&var);
	bool bFound=false;
	if (SUCCEEDED(pShellFolder2->GetDetailsEx(pidlRelative,&key,&var)))
	{
		if (var.vt==VT_BSTR && var.bstrVal)
		{
			StringCchCopy(szValue,cchValue,var.bstrVal);
			bFound=true;
		}
		else if (var.vt==VT_LPWSTR && var.bstrVal)
		{
			StringCchCopy(szValue,cchValue,var.bstrVal);
			CoTaskMemFree(var.bstrVal);
			var.vt=VT_EMPTY;
			bFound=true;
		}
	}
	VariantClear(&var);
	return bFound;
}

/* Reads everything the list shows about an item. It can be called from any thread, as long as the shell folders belong to
that thread. */
static void ReadItem(LPCITEMIDLIST pidlDirectory,LPCITEMIDLIST pidlRelative,const TCHAR *szFileName,ULONG uShellAttributes,
	IShellFolder2 *pShellFolder2,EnumItem_t *pItem,const WIN32_FIND_DATA *pListed=NULL)
{
	ZeroMemory(pItem,sizeof(EnumItem_t));
	pItem->pidlRelative=ILClone(pidlRelative);
	pItem->uAttributes=uShellAttributes;

	LPITEMIDLIST pidlItem=ILCombine(pidlDirectory,pidlRelative);
	std::wstring strPath;
	pItem->bHasPath=(GetFileSystemPath(pidlItem,strPath)!=FALSE);

	HANDLE hFirstFile=INVALID_HANDLE_VALUE;
	if (pItem->bHasPath && !PathIsRoot(strPath.c_str()))
	{
		StringCchCopy(pItem->szDisplayName,MAX_PATH,szFileName);
		/* The data is already there if the item came from a disk listing. */
		if (pListed)
		{
			pItem->wfd=*pListed;
			pItem->bFound=true;
		}
		else
			hFirstFile=FindFirstFile(strPath.c_str(),&pItem->wfd);
	}
	else if (pItem->bHasPath)
	{
		// Do not call FindFirstFile() on root drives (especially floppy drives). Doing so may cause a delay of up to a few seconds
		StringCchPrintf(pItem->szDisplayName,MAX_PATH,_T("%.2s"),strPath.c_str()); // Drive
	}
	else
		StringCchCopy(pItem->szDisplayName,MAX_PATH,szFileName);

	if (hFirstFile!=INVALID_HANDLE_VALUE)
	{
		FindClose(hFirstFile);
		pItem->bFound=true;
	}
	else if (!pItem->bFound)
	{
		ZeroMemory(&pItem->wfd,sizeof(WIN32_FIND_DATA));
		StringCchCopy(pItem->wfd.cFileName,SIZEOF_ARRAY(pItem->wfd.cFileName),szFileName);
		/* Drives, and paths that could not be read, keep the placeholder data they have always had. */
		if (pItem->bHasPath)
			pItem->wfd.dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
	}

	if (pItem->bHasPath)
	{
		SHFILEINFO shfi;
		if (SHGetFileInfo((LPCTSTR)pidlItem,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_TYPENAME))
		{
			StringCchCopy(pItem->szTypeName,SIZEOF_ARRAY(pItem->szTypeName),shfi.szTypeName);
			pItem->bTypeKnown=true;
		}
	}
	else
	{
		/* No file system path (for example an item on a phone), so the shell gives its size, date and type. A folder that is
		also a stream (such as a zip file) is treated as a file. */
		bool bFolder=(uShellAttributes & SFGAO_FOLDER)!=0 && (uShellAttributes & SFGAO_STREAM)==0;
		pItem->wfd.dwFileAttributes=bFolder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;

		if (pShellFolder2)
		{
			ULONGLONG ullSize=0;
			if (!bFolder && GetDetailUInt64(pShellFolder2,pidlRelative,s_pkeyShellSize,&ullSize))
			{
				pItem->wfd.nFileSizeLow=(DWORD)(ullSize & 0xFFFFFFFF);
				pItem->wfd.nFileSizeHigh=(DWORD)(ullSize >> 32);
				pItem->bSizeKnown=true;
			}

			FILETIME ftModified;
			if (GetDetailFileTime(pShellFolder2,pidlRelative,s_pkeyShellDateModified,&ftModified))
			{
				pItem->wfd.ftLastWriteTime=ftModified;
				pItem->bDateKnown=true;
			}

			GetDetailString(pShellFolder2,pidlRelative,s_pkeyShellItemTypeText,pItem->szTypeName,SIZEOF_ARRAY(pItem->szTypeName));
		}
	}

	CoTaskMemFree(pidlItem);
}

EnumState_t::EnumState_t() :
	lCancelled(0),
	bDone(false),
	bVirtualFolder(false),
	hOwner(NULL),
	pidlFolder(NULL),
	pProvider(NULL),
	hModule(NULL)
{
	InitializeCriticalSection(&cs);
	hDoneEvent=CreateEvent(NULL,TRUE,FALSE,NULL);
}

EnumState_t::~EnumState_t()
{
	for (auto &Item : items)
		CoTaskMemFree(Item.pidlRelative);
	CoTaskMemFree(pidlFolder);
	CloseHandle(hDoneEvent);
	DeleteCriticalSection(&cs);
}

/* Reads an item of the folder, and passes it on to the browser. */
static void AddListedItem(EnumState_t &State,IShellFolder *pShellFolder,IShellFolder2 *pShellFolder2,LPCITEMIDLIST pidlItem,
	bool bDesktop,const WIN32_FIND_DATA *pListed)
{
	ULONG uAttributes=SFGAO_FOLDER;
	if (State.bVirtualFolder)
		uAttributes|=SFGAO_STREAM|SFGAO_CANCOPY|SFGAO_CANMOVE|SFGAO_CANDELETE|SFGAO_CANRENAME;
	pShellFolder->GetAttributesOf(1,&pidlItem,&uAttributes);

	SHGDNF Flags=SHGDN_INFOLDER;
	if (!State.bVirtualFolder && !(uAttributes & SFGAO_FOLDER))
		Flags|=SHGDN_FORPARSING;

	STRRET str;
	TCHAR szFileName[MAX_PATH];
	if (SUCCEEDED(pShellFolder->GetDisplayNameOf(pidlItem,Flags,&str)) &&
		SUCCEEDED(StrRetToBuf(&str,pidlItem,szFileName,MAX_PATH)) &&
		/* On the desktop, the control panel is already listed as "Control panel", so this second entry is left out. */
		!(bDesktop && !lstrcmp(szFileName,_T("::{5399E694-6CE5-4D6C-8FCE-1D8870FDCBA0}"))))
	{
		EnumItem_t Item;
		ReadItem(State.pidlFolder,pidlItem,szFileName,uAttributes,pShellFolder2,&Item,pListed);
		EnterCriticalSection(&State.cs);
		State.items.push_back(Item);
		LeaveCriticalSection(&State.cs);
	}
}

/* Lists the folder through the shell: virtual folders, devices, and anything that could not be listed from disk. */
static void EnumerateShellItems(EnumState_t &State,IShellFolder *pShellFolder,IShellFolder2 *pShellFolder2,bool bDesktop)
{
	IEnumIDList *pEnumIDList=NULL;
	if (SUCCEEDED(pShellFolder->EnumObjects(State.hOwner,SHCONTF_FOLDERS|SHCONTF_NONFOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnumIDList)) && pEnumIDList)
	{
		ULONG uFetched=1;
		LPITEMIDLIST pidlItem;
		while (!State.lCancelled && pEnumIDList->Next(1,&pidlItem,&uFetched)==S_OK && uFetched==1)
		{
			AddListedItem(State,pShellFolder,pShellFolder2,pidlItem,bDesktop,NULL);
			CoTaskMemFree(pidlItem);
		}
		pEnumIDList->Release();
	}
}

static void EnumerateItems(EnumState_t &State)
{
	IShellFolder *pDesktopFolder;
	if (FAILED(SHGetDesktopFolder(&pDesktopFolder)))
		return;

	bool bDesktop=IsDesktop(State.pidlFolder)!=FALSE;
	IShellFolder *pShellFolder=NULL;
	HRESULT hr;
	if (bDesktop)
		hr=SHGetDesktopFolder(&pShellFolder);
	else
		hr=pDesktopFolder->BindToObject(State.pidlFolder,NULL,IID_IShellFolder,(LPVOID *)&pShellFolder);

	if (SUCCEEDED(hr))
	{
		IShellFolder2 *pShellFolder2=NULL;
		pShellFolder->QueryInterface(IID_IShellFolder2,(LPVOID *)&pShellFolder2);

		bool bListed=ListDiskFolder(State.Location,pShellFolder,&State.lCancelled,
			[&](LPCITEMIDLIST pidlItem,const WIN32_FIND_DATAW &wfd)
			{
				AddListedItem(State,pShellFolder,pShellFolder2,pidlItem,bDesktop,&wfd);
			});

		if (!bListed && !State.lCancelled)
			EnumerateShellItems(State,pShellFolder,pShellFolder2,bDesktop);

		if (pShellFolder2)
			pShellFolder2->Release();
		pShellFolder->Release();
	}
	pDesktopFolder->Release();
}

static unsigned __stdcall EnumThreadProc(void *pParam)
{
	std::shared_ptr<EnumState_t> *ppState=static_cast<std::shared_ptr<EnumState_t> *>(pParam);
	HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);

	HMODULE hModule=(*ppState)->hModule;

	if ((*ppState)->pProvider)
	{
		EnumerateLocation(**ppState);
		(*ppState)->pProvider->Release();
	}
	else
		EnumerateItems(**ppState);

	EnterCriticalSection(&(*ppState)->cs);
	(*ppState)->bDone=true;
	LeaveCriticalSection(&(*ppState)->cs);
	SetEvent((*ppState)->hDoneEvent);

	delete ppState;
	if (SUCCEEDED(hr))
		CoUninitialize();
	if (hModule)
		FreeLibrary(hModule);
	return 0;
}

static void CALLBACK EnumTimerProc(HWND hwnd,UINT uMsg,UINT_PTR idEvent,DWORD dwTime)
{
	UNREFERENCED_PARAMETER(uMsg);
	UNREFERENCED_PARAMETER(dwTime);
	SendMessage(hwnd,WM_USER_ENUMBATCH,(WPARAM)(idEvent-ENUM_TIMER_ID_BASE),0);
}

/* Starts listing a folder. If it is read quickly, its items are left waiting to be inserted when this returns. Otherwise the
browser is left in the enumerating state, and the items are inserted as they arrive. */
void CShellBrowser::BrowseVirtualFolder(LPITEMIDLIST pidlDirectory)
{
	std::wstring strParsingPath;
	m_bVirtualFolder=!GetFileSystemPath(pidlDirectory,strParsingPath);
	m_pidlDirectory=ILClone(pidlDirectory);
	m_Location=GetDiskLocation(pidlDirectory);

	std::shared_ptr<EnumState_t> pState=std::make_shared<EnumState_t>();
	pState->pidlFolder=ILClone(pidlDirectory);
	pState->bVirtualFolder=m_bVirtualFolder;
	pState->hOwner=m_hOwner;
	pState->Location=m_Location;

	StartEnumeration(pState);
}

void CShellBrowser::StartEnumeration(std::shared_ptr<EnumState_t> pState)
{
	m_pEnumState=pState;

	std::shared_ptr<EnumState_t> *ppState=new std::shared_ptr<EnumState_t>(pState);
	HANDLE hThread=(HANDLE)_beginthreadex(NULL,0,EnumThreadProc,ppState,0,NULL);
	if (hThread)
		CloseHandle(hThread);
	else
		EnumThreadProc(ppState); // No thread could be created, so the folder is read here

	if (WaitForSingleObject(pState->hDoneEvent,ENUM_WAIT_MS)==WAIT_OBJECT_0)
	{
		for (auto &Item : pState->items)
			AddEnumeratedItem(Item);
		pState->items.clear();
		m_pEnumState.reset();
	}
	else
	{
		m_bEnumerating=true;
		m_dwLastEnumSort=GetTickCount();
		m_dwLastEnumSortCost=0;
		SetTimer(m_hOwner,ENUM_TIMER_ID_BASE+m_ID,ENUM_TIMER_ELAPSE,EnumTimerProc);
	}
}

/* Stops a listing that is still running. The thread is not waited for: it stops at its next item, and frees what it shares. */
void CShellBrowser::CancelEnumeration()
{
	if (m_pEnumState)
	{
		InterlockedExchange(&m_pEnumState->lCancelled,1);
		m_pEnumState.reset();
	}
	if (m_bEnumerating)
	{
		KillTimer(m_hOwner,ENUM_TIMER_ID_BASE+m_ID);
		m_bEnumerating=false;
	}
	m_strPendingSelectName.clear();
	CoTaskMemFree(m_pidlPendingRename);
	m_pidlPendingRename=NULL;
}

/* Adds an item read by the listing to the items waiting to be inserted. Takes ownership of its pidl. */
void CShellBrowser::AddEnumeratedItem(EnumItem_t &Item)
{
	int iItemId=StoreItem(m_pidlDirectory,Item);
	if (iItemId!=-1)
		AddItemInternal(-1,iItemId,FALSE);
}

/* Keeps the data of an item. Takes ownership of its pidl. Returns the id of the item, or -1. */
int CShellBrowser::StoreItem(LPITEMIDLIST pidlDirectory,EnumItem_t &Item)
{
	m_nAwaitingAdd++;
	/* Items hidden by the filter use an entry too, although they are not counted as items of the list. */
	if (!GrowItemMemory(m_nTotalItems+(int)m_FilteredItemsList.size()+m_nAwaitingAdd))
	{
		CoTaskMemFree(Item.pidlRelative);
		return -1;
	}

	int uItemId=GenerateUniqueItemId();
	CItemObject *pItem=&m_pExtraItemInfo[uItemId];
	pItem->pridl=Item.pidlRelative;
	pItem->bIconRetrieved=FALSE;
	pItem->bHasPath=Item.bHasPath;
	pItem->bDeviceItem=false;
	pItem->bSizeKnown=Item.bSizeKnown;
	pItem->bDateKnown=Item.bDateKnown;
	pItem->bTypeKnown=Item.bTypeKnown;
	pItem->dwShellAttributes=Item.uAttributes;
	StringCchCopy(pItem->szDisplayName,MAX_PATH,Item.szDisplayName);
	StringCchCopy(pItem->szTypeName,SIZEOF_ARRAY(pItem->szTypeName),Item.szTypeName);
	m_pwfdFiles[uItemId]=Item.wfd;

	// Need to use this, since may be in a virtual folder (such as the recycle bin), but items still exist
	if (Item.bFound)
	{
		pItem->bReal=true;
		// Mark the user folder as virtual, for LV and TV sorting reasons (virtual folders and user home folder shown before the other items
		LPITEMIDLIST pidlItem=ILCombine(pidlDirectory,Item.pidlRelative);
		if (Item.pidlRelative && CompareIdls(m_pidlUserDir,pidlItem))
			pItem->bReal=false;
		CoTaskMemFree(pidlItem);
	}
	else
	{
		pItem->bReal=false;
		/* The shell is only asked for these attributes inside a virtual folder. Items that can be copied, deleted or renamed
		are content in a device, and not a purely virtual item. */
		if (!Item.bHasPath)
			pItem->bDeviceItem=((Item.uAttributes & (SFGAO_CANCOPY|SFGAO_CANDELETE|SFGAO_CANRENAME))!=0);
	}
	return uItemId;
}

/* Reads and keeps a single item, for items that are added to a folder after it has been listed. */
int CShellBrowser::SetItemInformation(LPITEMIDLIST pidlDirectory,LPITEMIDLIST pidlRelative,TCHAR *szFileName)
{
	EnumItem_t Item;
	ReadItem(pidlDirectory,pidlRelative,szFileName,0,NULL,&Item);
	return StoreItem(pidlDirectory,Item);
}

/* Fills the columns of a row from the data that is already held, so that rows can be shown complete while the folder is still
being listed. Columns that need more than that are filled once the listing is done. Returns false if there are any. */
bool CShellBrowser::FillColumnsForRow(int iRow)
{
	bool bComplete=true;
	int iColumnIndex=0;
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iRow;
	lvItem.iSubItem=0;
	if (!ListView_GetItem(m_hListView,&lvItem))
		return true;
	int iItemInternal=(int)lvItem.lParam;

	for (const auto &Column : *m_pActiveColumnList)
	{
		switch (Column.id)
		{
			case CM_NAME:
			case CM_SIZE:
			case CM_TYPE:
			case CM_DATEMODIFIED:
				SetColumnData(Column.id,iRow,iColumnIndex);
				break;

			case CM_ATTRIBUTES:
				if (m_pExtraItemInfo[iItemInternal].bHasPath)
				{
					TCHAR szAttributes[32];
					BuildFileAttributeStringInternal(m_pwfdFiles[iItemInternal].dwFileAttributes,szAttributes,SIZEOF_ARRAY(szAttributes));
					ListView_SetItemText(m_hListView,iRow,iColumnIndex,szAttributes);
				}
				break;

			default:
				bComplete=false;
				break;
		}
		iColumnIndex++;
	}
	return bComplete;
}

/* Queues the column thread to fill the columns of every row. Only used while the item data is not being added to. */
void CShellBrowser::QueueAllColumnData()
{
	/* The rows are read before the lock is taken, since reading them sends messages to the list view. */
	std::vector<ColumnQueueEntry_t> Entries;
	int nItems=ListView_GetItemCount(m_hListView);
	Entries.reserve(nItems);
	for (int i=0; i<nItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		lvItem.lParam=-1;
		ListView_GetItem(m_hListView,&lvItem);
		Entries.push_back({(int)lvItem.lParam,i});
	}

	EnterCriticalSection(&m_column_cs);
	m_pColumnInfoList.insert(m_pColumnInfoList.end(),Entries.begin(),Entries.end());
	LeaveCriticalSection(&m_column_cs);

	this->AddRef();
	QueueUserAPC(SetAllColumnDataAPC,m_hThread,(ULONG_PTR)this);
}

/* Inserts the items the listing thread has read since the last call. */
void CShellBrowser::OnEnumerationBatch()
{
	if (!m_bEnumerating || !m_pEnumState)
		return;

	std::vector<EnumItem_t> Items;
	bool bDone=false;

	EnterCriticalSection(&m_pEnumState->cs);
	if (m_pEnumState->items.size()<=ENUM_BATCH_SIZE)
	{
		Items.swap(m_pEnumState->items);
		bDone=m_pEnumState->bDone;
	}
	else
	{
		Items.assign(m_pEnumState->items.begin(),m_pEnumState->items.begin()+ENUM_BATCH_SIZE);
		m_pEnumState->items.erase(m_pEnumState->items.begin(),m_pEnumState->items.begin()+ENUM_BATCH_SIZE);
	}
	LeaveCriticalSection(&m_pEnumState->cs);

	if (!Items.empty())
	{
		SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);
		for (auto &Item : Items)
			AddEnumeratedItem(Item);
		InsertAwaitingItems();

		/* Sorting a long list takes a while, so the longer it takes, the less often it is done. It is not done while an item is
		being renamed, since the item would move away from under the user. */
		DWORD dwNow=GetTickCount();
		DWORD dwInterval=max(ENUM_SORT_INTERVAL_MS,m_dwLastEnumSortCost*10);
		if (!bDone && dwNow-m_dwLastEnumSort>=dwInterval && !ListView_GetEditControl(m_hListView))
		{
			SortFolder(m_SortMode);
			m_dwLastEnumSort=GetTickCount();
			m_dwLastEnumSortCost=m_dwLastEnumSort-dwNow;
		}
		SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);
	}

	if (bDone)
		FinishEnumeration();
	else if (!Items.empty())
		SendMessage(m_hOwner,WM_USER_DIRECTORYMODIFIED,m_ID,0);
}

void CShellBrowser::FinishEnumeration()
{
	KillTimer(m_hOwner,ENUM_TIMER_ID_BASE+m_ID);
	m_bEnumerating=false;
	m_pEnumState.reset();

	if (!ListView_GetEditControl(m_hListView))
		SortFolder(m_SortMode);

	if (ListView_GetNextItem(m_hListView,-1,LVNI_FOCUSED)==-1)
		ListView_SetItemState(m_hListView,0,LVIS_FOCUSED,LVIS_FOCUSED);

	/* Columns that could not be filled row by row (such as the free space of a drive). */
	bool bColumnsPending=false;
	if (m_ViewMode==VM_DETAILS)
	{
		for (const auto &Column : *m_pActiveColumnList)
		{
			if (Column.id!=CM_NAME && Column.id!=CM_SIZE && Column.id!=CM_TYPE && Column.id!=CM_DATEMODIFIED && Column.id!=CM_ATTRIBUTES)
				bColumnsPending=true;
		}
	}
	if (bColumnsPending && !m_bNotifiedOfTermination)
		QueueAllColumnData();

	/* Changes reported while the folder was being listed were held back, and are applied now. */
	DirectoryAltered();

	ApplyPendingSelection();
	TryStartPendingRename();

	SendMessage(m_hOwner,WM_USER_DIRECTORYMODIFIED,m_ID,0);
}

/* Selects the item that was asked for before it had been listed (pasted items are handled by DirectoryAltered()). */
void CShellBrowser::ApplyPendingSelection()
{
	if (!m_strPendingSelectName.empty())
	{
		std::wstring strName;
		strName.swap(m_strPendingSelectName);
		/* Not if the user has selected something in the meantime. */
		if (ListView_GetSelectedCount(m_hListView)==0)
			SelectFiles(&strName[0]);
	}
}

void CShellBrowser::TryStartPendingRename()
{
	if (!m_pidlPendingRename)
		return;

	LPITEMIDLIST pidlItem=m_pidlPendingRename;
	m_pidlPendingRename=NULL;
	QueueRename(pidlItem);
	CoTaskMemFree(pidlItem);
}
