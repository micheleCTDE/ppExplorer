#include "stdafx.h"
#include <process.h>
#include "MyTreeView.h"
#include "../Helper/DiskListing.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"

/* The folders under a node are listed by a thread of their own, so that a large or slow folder does not freeze the window. The
thread only reads from the shell. The nodes are inserted on the main thread, once the whole folder has been read.

Code that expands a node in order to reach one of the folders under it cannot wait for that. While the listing is running, the
one folder it needs is inserted straight away (see EnsurePendingChild()), and the listing adds the others when it is done. */

/* How long expanding a node waits for the listing to finish. Most folders finish within it, and are then shown at once. */
static const DWORD TV_ENUM_WAIT_MS=200;

TVEnumState_t::TVEnumState_t() :
	lCancelled(0),
	lDone(0),
	bEnumerated(false),
	hTreeView(NULL),
	pidlFolder(NULL),
	pProvider(NULL),
	hModule(NULL)
{
	hDoneEvent=CreateEvent(NULL,TRUE,FALSE,NULL);
}

TVEnumState_t::~TVEnumState_t()
{
	for (auto &Item : items)
		CoTaskMemFree(Item.pidlRelative);
	for (auto pidl : removedPidls)
		CoTaskMemFree(pidl);
	CoTaskMemFree(pidlFolder);
	CloseHandle(hDoneEvent);

	if (pProvider)
		pProvider->Release();

	if (hModule)
		FreeLibrary(hModule);
}

/* Returns the name shown for a folder, or false if the folder is not shown on the tree. */
static bool GetNodeName(IShellFolder *pShellFolder,LPCITEMIDLIST pidlRelative,std::wstring &strName)
{
	ULONG uAttributes=SFGAO_FOLDER|SFGAO_STREAM;
	if (FAILED(pShellFolder->GetAttributesOf(1,&pidlRelative,&uAttributes)) ||
		!(uAttributes & SFGAO_FOLDER) || (uAttributes & SFGAO_STREAM))
		return false;

	STRRET str;
	TCHAR szName[MAX_PATH];
	if (FAILED(pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_NORMAL,&str)) ||
		FAILED(StrRetToBuf(&str,pidlRelative,szName,SIZEOF_ARRAY(szName))))
		return false;

	TCHAR szFullName[MAX_PATH];
	if (SUCCEEDED(pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_FORPARSING,&str)) &&
		SUCCEEDED(StrRetToBuf(&str,pidlRelative,szFullName,SIZEOF_ARRAY(szFullName))) &&
		PathIsRoot(szFullName) && !PathIsUNC(szFullName))
		StringCchPrintf(szName,SIZEOF_ARRAY(szName),_T("%.2s"),szFullName);

	// Hides "$RECYCLE.BIN" and "System Volume Information" folder
	if (lstrcmpi(szName,_T("$RECYCLE.BIN"))==0 || lstrcmpi(szName,_T("RECYCLER"))==0 || lstrcmpi(szName,_T("RECYCLE BIN"))==0 ||
		lstrcmpi(szName,_T("System Volume Information"))==0)
		return false;

	strName=szName;
	return true;
}

/* Reads the folders of a folder on disk through its storage provider. Returns false if the shell has to list it instead. */
static bool EnumerateDiskFolders(TVEnumState_t &State,IShellFolder *pShellFolder)
{
	return ListDiskFolder(GetDiskLocation(State.pidlFolder),pShellFolder,&State.lCancelled,
		[&State,pShellFolder](LPCITEMIDLIST pidlRelative,const WIN32_FIND_DATAW &)
		{
			TVEnumItem_t Item;
			if (GetNodeName(pShellFolder,pidlRelative,Item.strName))
			{
				Item.pidlRelative=ILClone(pidlRelative);
				State.items.push_back(Item);
			}
		},true);
}

/* Reads the folders in a folder that only the shell can list (This PC or a phone, for example). */
static void EnumerateShellFolders(TVEnumState_t &State,IShellFolder *pShellFolder)
{
	IEnumIDList *pEnumIDList=NULL;
	if (SUCCEEDED(pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnumIDList)) && pEnumIDList)
	{
		State.bEnumerated=true;
		ULONG uFetched=0;
		LPITEMIDLIST pidlItem;
		while (!State.lCancelled && pEnumIDList->Next(1,&pidlItem,&uFetched)==S_OK && uFetched==1)
		{
			TVEnumItem_t Item;
			if (GetNodeName(pShellFolder,pidlItem,Item.strName))
			{
				Item.pidlRelative=pidlItem;
				State.items.push_back(Item);
			}
			else
				CoTaskMemFree(pidlItem);
		}
		pEnumIDList->Release();
	}
}

/* Collects the folders that a device driver lists. */
class CDeviceFolderSink : public NStorage::IItemSink, public NStorage::ICancel
{
public:

	explicit CDeviceFolderSink(TVEnumState_t &State) :
		m_State(State)
	{
	}

	void OnItem(const NStorage::ItemInfo_t &Info) override
	{
		if (Info.dwFlags & NStorage::ITEM_FOLDER)
		{
			TVEnumItem_t Item;
			Item.pidlRelative=NULL;
			Item.strName=Info.pszName;
			m_State.items.push_back(Item);
		}
	}

	bool IsCancelled() override
	{
		return m_State.lCancelled!=0;
	}

private:

	TVEnumState_t &m_State;
};

/* Reads the folders in a folder. It can be called from any thread, since it only uses shell objects of its own. */
static void EnumerateFolders(TVEnumState_t &State)
{
	if (State.pProvider)
	{
		CDeviceFolderSink Sink(State);
		State.bEnumerated=SUCCEEDED(State.pProvider->Enumerate(State.strDevicePath.c_str(),&Sink,&Sink));
		return;
	}

	IShellFolder *pDesktopFolder;
	if (FAILED(SHGetDesktopFolder(&pDesktopFolder)))
		return;

	IShellFolder *pShellFolder=NULL;
	HRESULT hr;
	if (IsDesktop(State.pidlFolder))
		hr=SHGetDesktopFolder(&pShellFolder);
	else
		hr=pDesktopFolder->BindToObject(State.pidlFolder,NULL,IID_IShellFolder,(LPVOID *)&pShellFolder);

	if (SUCCEEDED(hr))
	{
		if (EnumerateDiskFolders(State,pShellFolder))
			State.bEnumerated=true;
		else
			EnumerateShellFolders(State,pShellFolder);
		pShellFolder->Release();
	}
	pDesktopFolder->Release();
}

static unsigned __stdcall TVEnumThreadProc(void *pParam)
{
	std::shared_ptr<TVEnumState_t> *ppState=static_cast<std::shared_ptr<TVEnumState_t> *>(pParam);
	HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);

	TVEnumState_t &State=**ppState;
	EnumerateFolders(State);
	InterlockedExchange(&State.lDone,1);
	SetEvent(State.hDoneEvent);
	if (!State.lCancelled)
		PostMessage(State.hTreeView,WM_USER_TREEVIEW_ENUMDONE,0,0);

	delete ppState;
	if (SUCCEEDED(hr))
		CoUninitialize();
	return 0;
}

/* Lists the folders under a node, and inserts them, either before this returns or once they have all been read. */
void CMyTreeView::AddDirectory(HTREEITEM hParent,LPITEMIDLIST pidlDirectory)
{
	if (IsListingPending(hParent))
		return;

	std::shared_ptr<TVEnumState_t> pState=std::make_shared<TVEnumState_t>();
	pState->hTreeView=m_hTreeView;

	/* A node of a device driver has no pidl, and is listed by the driver. */
	if (!pidlDirectory)
	{
		if (GetDevicePath(hParent,pState->strDevicePath))
		{
			pState->pProvider=m_pDeviceProvider;
			pState->pProvider->AddRef();
			GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,*reinterpret_cast<LPCTSTR *>(m_pDeviceProvider),&pState->hModule);
			StartListing(hParent,pState,false);
		}

		return;
	}

	pState->pidlFolder=ILClone(pidlDirectory);

	/* The Desktop and This PC are always listed here, since other code relies on the drives being in the tree. */
	bool bListHere=IsDesktop(pidlDirectory);
	LPITEMIDLIST pidlDrives=NULL;
	if (!bListHere && SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
	{
		bListHere=CompareIdls(pidlDrives,pidlDirectory);
		CoTaskMemFree(pidlDrives);
	}

	StartListing(hParent,pState,bListHere);
}

void CMyTreeView::StartListing(HTREEITEM hParent,const std::shared_ptr<TVEnumState_t> &pState,bool bListHere)
{
	if (!bListHere)
	{
		std::shared_ptr<TVEnumState_t> *ppState=new std::shared_ptr<TVEnumState_t>(pState);
		HANDLE hThread=(HANDLE)_beginthreadex(NULL,0,TVEnumThreadProc,ppState,0,NULL);
		if (hThread)
		{
			CloseHandle(hThread);
			if (WaitForSingleObject(pState->hDoneEvent,TV_ENUM_WAIT_MS)!=WAIT_OBJECT_0)
			{
				m_PendingListings[hParent]=pState;
				m_iProcessing++;	// Shows the busy cursor over the tree
				return;
			}
		}
		else
		{
			// No thread could be created, so the folder is read here
			delete ppState;
			bListHere=true;
		}
	}

	if (bListHere)
		EnumerateFolders(*pState);

	InsertListing(hParent,*pState);
}

void CMyTreeView::InsertDeviceListing(HTREEITEM hParent,TVEnumState_t &State)
{
	if (!State.bEnumerated)
		return;

	SendMessage(m_hTreeView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);

	for (auto &Item : State.items)
	{
		std::wstring strPath=State.strDevicePath+L"\\"+Item.strName;

		if (!FindDeviceChild(hParent,strPath))
			InsertDeviceNode(hParent,strPath,Item.strName,m_iFolderIcon);
	}

	if (TreeView_GetChild(m_hTreeView,hParent))
		SortChildren(hParent);
	else
	{
		TVITEM tvParent;
		tvParent.mask=TVIF_HANDLE|TVIF_CHILDREN;
		tvParent.hItem=hParent;
		tvParent.cChildren=0;
		TreeView_SetItem(m_hTreeView,&tvParent);
	}

	SendMessage(m_hTreeView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);
}

/* Inserts the folders that have been read under a node. Nodes that are there already are left as they are. */
void CMyTreeView::InsertListing(HTREEITEM hParent,TVEnumState_t &State)
{
	if (State.pProvider)
	{
		InsertDeviceListing(hParent,State);
		return;
	}

	SendMessage(m_hTreeView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);

	/* Folders that were inserted, or added by a change notification, while the listing was running.
	Adding items can move the item data, so the pidls are kept as copies. */
	std::vector<LPITEMIDLIST> ExistingCopies;
	for (HTREEITEM hChild=TreeView_GetChild(m_hTreeView,hParent); hChild; hChild=TreeView_GetNextSibling(m_hTreeView,hChild))
	{
		TVITEMEX tvItem;
		tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
		tvItem.hItem=hChild;
		if (TreeView_GetItem(m_hTreeView,&tvItem) && m_pItemInfo[(int)tvItem.lParam].pidl)
			ExistingCopies.push_back(ILClone(m_pItemInfo[(int)tvItem.lParam].pidl));
	}

	for (auto &Item : State.items)
	{
		LPITEMIDLIST pidlComplete=ILCombine(State.pidlFolder,Item.pidlRelative);
		bool bSkip=WasRemovedDuringListing(State,pidlComplete);
		for (size_t i=0; i<ExistingCopies.size() && !bSkip; i++)
			bSkip=CompareIdls(ExistingCopies[i],pidlComplete);
		if (!bSkip)
			InsertFolderNode(hParent,pidlComplete,Item.pidlRelative,Item.strName.c_str());
		CoTaskMemFree(pidlComplete);
	}

	for (auto pidl : ExistingCopies)
		CoTaskMemFree(pidl);

	if (State.bEnumerated)
	{
		/* The devices that This PC lists (for example a phone) are shown directly under the Desktop node as well */
		if (IsDesktop(State.pidlFolder))
			SynchronizeDesktopDevices(hParent);

		/* The shell's entries for the phones of the driver are replaced, where this listing adds them. */
		LPITEMIDLIST pidlDrives=NULL;
		if (SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		{
			if (IsDesktop(State.pidlFolder) || CompareIdls(pidlDrives,State.pidlFolder))
				RefreshDevices();
			CoTaskMemFree(pidlDrives);
		}

		if (TreeView_GetChild(m_hTreeView,hParent))
			SortChildren(hParent);
		else
		{ // Reset the number of children of the node to remove the '+' sign if present
			TVITEM tvParent;
			tvParent.mask=TVIF_HANDLE|TVIF_CHILDREN;
			tvParent.hItem=hParent;
			tvParent.cChildren=0;
			TreeView_SetItem(m_hTreeView,&tvParent);
		}
	}
	SendMessage(m_hTreeView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);

	StartSubFoldersThread(hParent,State.pidlFolder);
}

bool CMyTreeView::InsertFolderNode(HTREEITEM hParent,LPITEMIDLIST pidlComplete,LPCITEMIDLIST pidlRelative,const TCHAR *szName)
{
	int iItemId=GenerateUniqueItemId();
	if (iItemId==-1)
		return false;
	m_pItemInfo[iItemId].pidl=ILClone(pidlComplete);
	m_pItemInfo[iItemId].pridl=ILClone(pidlRelative);

	TVINSERTSTRUCT tvis;
	tvis.hParent=hParent;
	tvis.hInsertAfter=TVI_LAST;
	tvis.itemex.mask=TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE|TVIF_PARAM|TVIF_CHILDREN;
	tvis.itemex.pszText=const_cast<TCHAR *>(szName);
	tvis.itemex.iImage=I_IMAGECALLBACK;
	tvis.itemex.iSelectedImage=I_IMAGECALLBACK;
	tvis.itemex.cChildren=1;
	tvis.itemex.lParam=(LPARAM)iItemId;
	return TreeView_InsertItem(m_hTreeView,&tvis)!=NULL;
}

/* Inserts the listings that have finished, and expands their nodes. */
void CMyTreeView::OnListingDone()
{
	/* Sorting the nodes would move the edit box of a rename away from its item, so this is left until later. */
	if (TreeView_GetEditControl(m_hTreeView))
	{
		SetTimer(m_hTreeView,TV_ENUM_TIMER_ID,TV_ENUM_WAIT_MS,NULL);
		return;
	}

	for (;;)
	{
		auto itr=m_PendingListings.begin();
		while (itr!=m_PendingListings.end() && !itr->second->lDone)
			itr++;
		if (itr==m_PendingListings.end())
			break;

		HTREEITEM hItem=itr->first;
		std::shared_ptr<TVEnumState_t> pState=itr->second;
		InsertListing(hItem,*pState);

		/* The node is still marked as pending, so that expanding it does not list it again. */
		if (TreeView_GetChild(m_hTreeView,hItem))
			TreeView_Expand(m_hTreeView,hItem,TVE_EXPAND);
		CancelListing(hItem);
	}
}

bool CMyTreeView::IsListingPending(HTREEITEM hItem) const
{
	return m_PendingListings.find(hItem)!=m_PendingListings.end();
}

/* Forgets the listing of a node. The thread is not waited for: it stops at its next folder, and frees what it shares. */
void CMyTreeView::CancelListing(HTREEITEM hItem)
{
	auto itr=m_PendingListings.find(hItem);
	if (itr!=m_PendingListings.end())
	{
		InterlockedExchange(&itr->second->lCancelled,1);
		m_PendingListings.erase(itr);
		m_iProcessing--;
	}
}

void CMyTreeView::CancelAllListings()
{
	while (!m_PendingListings.empty())
		CancelListing(m_PendingListings.begin()->first);
}

/* Makes sure that, under a node that is still being listed, there is a node on the way to pidlTarget. */
void CMyTreeView::EnsurePendingChild(HTREEITEM hParent,LPITEMIDLIST pidlTarget)
{
	auto itr=m_PendingListings.find(hParent);
	if (itr==m_PendingListings.end())
		return;

	for (HTREEITEM hChild=TreeView_GetChild(m_hTreeView,hParent); hChild; hChild=TreeView_GetNextSibling(m_hTreeView,hChild))
	{
		TVITEMEX tvItem;
		tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
		tvItem.hItem=hChild;
		if (TreeView_GetItem(m_hTreeView,&tvItem))
		{
			LPCITEMIDLIST pidlChild=m_pItemInfo[(int)tvItem.lParam].pidl;
			if (pidlChild && (CompareIdls(pidlChild,pidlTarget) || ILIsParent(pidlChild,pidlTarget,FALSE)))
				return;
		}
	}

	// Cut the target down to the folder that is directly under the parent
	UINT uParentDepth=0;
	for (LPCITEMIDLIST pidl=itr->second->pidlFolder; pidl->mkid.cb; pidl=ILGetNext(pidl))
		uParentDepth++;
	UINT uDepth=0;
	for (LPCITEMIDLIST pidl=pidlTarget; pidl->mkid.cb; pidl=ILGetNext(pidl))
		uDepth++;
	if (uDepth<=uParentDepth)
		return;

	LPITEMIDLIST pidlChild=ILClone(pidlTarget);
	for (; uDepth>uParentDepth+1; uDepth--)
		ILRemoveLastID(pidlChild);

	IShellFolder *pShellFolder;
	LPCITEMIDLIST pidlRelative;
	if (SUCCEEDED(SHBindToParent(pidlChild,IID_IShellFolder,(void **)&pShellFolder,&pidlRelative)))
	{
		std::wstring strName;
		if (GetNodeName(pShellFolder,pidlRelative,strName) &&
			InsertFolderNode(hParent,pidlChild,pidlRelative,strName.c_str()))
			TreeView_Expand(m_hTreeView,hParent,TVE_EXPAND);
		pShellFolder->Release();
	}
	CoTaskMemFree(pidlChild);
}

/* A listing that is still running may have read a folder before it was removed or renamed, so the listing is told about it. */
void CMyTreeView::NoteRemovedItem(LPITEMIDLIST pidl)
{
	for (auto &Listing : m_PendingListings)
	{
		if (Listing.second->pidlFolder && ILIsParent(Listing.second->pidlFolder,pidl,TRUE))
			Listing.second->removedPidls.push_back(ILClone(pidl));
	}
}

void CMyTreeView::NoteRemovedPath(const TCHAR *szPath)
{
	for (auto &Listing : m_PendingListings)
		Listing.second->removedPaths.push_back(szPath);
}

bool CMyTreeView::WasRemovedDuringListing(const TVEnumState_t &State,LPITEMIDLIST pidlComplete)
{
	for (auto pidlRemoved : State.removedPidls)
	{
		if (CompareIdls(pidlRemoved,pidlComplete))
			return true;
	}

	if (!State.removedPaths.empty())
	{
		std::wstring strPath;
		if (GetFileSystemPath(pidlComplete,strPath))
		{
			for (const auto &strRemoved : State.removedPaths)
			{
				if (lstrcmpi(strRemoved.c_str(),strPath.c_str())==0)
					return true;
			}
		}
	}
	return false;
}
