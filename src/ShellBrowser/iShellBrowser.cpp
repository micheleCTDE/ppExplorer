#include "stdafx.h"
#include "ShellBrowser.h"
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/ShellFileOperations.h"
#include <algorithm>
#include <vector>


void CALLBACK	TimerProc(HWND hwnd,UINT uMsg,UINT_PTR idEvent,DWORD dwTime);
void CALLBACK	FindIconAPC(ULONG_PTR dwParam);
BOOL					RemoveFromIconFinderQueue(FolderListViewInfo_t *pListViewInfo,HANDLE hStopEvent);

std::list<FolderListViewInfo_t>	g_pListViewInfoList;
int					g_nInfoListAllocation;
CRITICAL_SECTION	g_icon_cs;
int					g_nAPCsRan;
int					g_nAPCsQueued;
BOOL				g_bInitialized=FALSE;


/* IUnknown interface members. */
HRESULT __stdcall CShellBrowser::QueryInterface(REFIID iid, void **ppvObject)
{
	if (iid==IID_IUnknown)
	{
		*ppvObject=this;
		AddRef();
		return S_OK;
	}

	return E_NOINTERFACE;
}

ULONG __stdcall CShellBrowser::AddRef(void)
{
	return ++m_iRefCount;
}

ULONG __stdcall CShellBrowser::Release(void)
{
	m_iRefCount--;
	
	if (m_iRefCount==0)
	{
		delete this;
		return 0;
	}

	return m_iRefCount;
}

CShellBrowser::CShellBrowser(HWND hOwner,HWND hListView,InitialSettings_t *pSettings,HANDLE hIconThread)
{
	m_iRefCount=1;

	m_hOwner=hOwner;
	m_hListView=hListView;

	InitializeDragDropHelpers();
	AllocateInitialItemMemory();

	m_pHistoryManager=new CHistoryManager();

	m_SortMode=pSettings->SortMode;
	m_ThumbnailSize=pSettings->ThumbnailSize;
	m_ViewMode=pSettings->ViewMode;
	m_bSortAscending=pSettings->bSortAscending;
	m_bApplyFilter=pSettings->bApplyFilter;
	m_bFilterCaseSensitive=pSettings->bFilterCaseSensitive;
	m_bFilterUseRegex=pSettings->bFilterUseRegex;
	m_bFilterUseStarPattern=pSettings->bFilterUseStarPattern;
	StringCchCopy(m_szFilterPattern,SIZEOF_ARRAY(m_szFilterPattern),pSettings->szFilterPattern);
	if (!CompileFilterRegex())
	{
		// The stored pattern is no longer a valid regex, so show all files rather than none.
		StringCchCopy(m_szFilterPattern,SIZEOF_ARRAY(m_szFilterPattern),EMPTY_STRING);
		m_bApplyFilter=false;
		m_bFilterUseRegex=false;
	}
	
	// Internal state
	m_bFolderVisited=FALSE;
	m_bColumnsPlaced=false;
	m_bOverFolder=FALSE;
	m_bDragging=FALSE;
	m_bVirtualFolder=false;
	m_bThumbnailsSetup=FALSE;
	m_uThumbnailGeneration=0;
	m_iDirMonitorId=-1;
	m_pActiveColumnList=NULL;
	m_bPerformingDrag=FALSE;
	m_bRemovingItem=false;
	m_bNotifiedOfTermination=false;
	m_bNewItemCreated=FALSE;
	m_bExpectNewItem=false;
	m_dwExpectNewItemUntil=0;
	m_bNewShellItemAdded=false;
	m_iNewShellItemId=-1;
	m_iDropped=-1;
	m_iUniqueFolderIndex=0;
	m_pidlDirectory=NULL;
	m_pDeviceProvider=NULL;
	TCHAR szUserDir[MAX_PATH];
	if (!(GetUserHomeDir(szUserDir,SIZEOF_ARRAY(szUserDir)) && SUCCEEDED(GetIdlFromParsingName(szUserDir,&m_pidlUserDir))))
		m_pidlUserDir=NULL;
	m_OldRenamedItem=-1;
	m_bNewFileRenamed=false;
	m_bBatchingAdds=false;
	m_bEnumerating=false;
	m_dwLastEnumSort=0;
	m_dwLastEnumSortCost=0;
	m_pidlPendingRename=NULL;
	m_bFileNameIndexValid=false;

	m_RealFolderColumnList=pSettings->RealFolderColumnList;
	m_MyComputerColumnList=pSettings->MyComputerColumnList;
	m_PrintersColumnList=pSettings->PrintersColumnList;
	m_OthersColumnList=pSettings->OthersColumnList;

	NListView::SetAutoArrange(m_hListView,TRUE);

	m_nAwaitingAdd=0;
	m_pItemMap=(int *)malloc(m_iCurrentAllocation*sizeof(int));

	InitializeItemMap(0,m_iCurrentAllocation);
	InitializeCriticalSection(&m_csDirectoryAltered);
	InitializeCriticalSection(&m_column_cs);
	InitializeCriticalSection(&m_folder_cs);

	if (!g_bcsThumbnailInitialized)
	{
		InitializeCriticalSection(&g_csThumbnails);
		g_bcsThumbnailInitialized=TRUE;
	}

	m_hThread=hIconThread;
	m_iFolderIcon=GetDefaultIcon(DEFAULT_ICON_FOLDER);
	m_iFileIcon=GetDefaultIcon(DEFAULT_ICON_FILE);

	if (!g_bInitialized)
	{
		g_nAPCsRan=0;
		g_nAPCsQueued=0;
		InitializeCriticalSection(&g_icon_cs);
		g_bInitialized=TRUE;
	}

	m_hIconEvent=CreateEvent(NULL,TRUE,TRUE,NULL);
	m_hColumnQueueEvent=CreateEvent(NULL,TRUE,TRUE,NULL);
	m_hFolderQueueEvent=CreateEvent(NULL,TRUE,TRUE,NULL);
}

CShellBrowser::~CShellBrowser()
{
	CancelEnumeration();
	EmptyIconFinderQueue();
	EmptyThumbnailsQueue();
	EmptyColumnQueue();
	EmptyFolderQueue();

	/* Wait for any current processing to finish. */
	WaitForSingleObject(m_hIconEvent,INFINITE);

	/* Release the drag and drop helpers. */
	m_pDropTargetHelper->Release();
	m_pDragSourceHelper->Release();

	DeleteCriticalSection(&m_folder_cs);
	DeleteCriticalSection(&m_column_cs);
	DeleteCriticalSection(&m_csDirectoryAltered);

	int nItems=ListView_GetItemCount(m_hListView);
	for (int i=0; i<nItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);
		CoTaskMemFree((LPVOID)m_pExtraItemInfo[lvItem.lParam].pridl);
	}
	CoTaskMemFree(m_pidlDirectory);
	CoTaskMemFree(m_pidlUserDir);
	delete m_pHistoryManager;
	free(m_pItemMap);
	free(m_pExtraItemInfo);
	free(m_pwfdFiles);
}

void CShellBrowser::SetCurrentViewMode(int ViewMode)
{
	if (ViewMode==m_ViewMode)
		return;

	if (m_ViewMode==VM_THUMBNAILS && ViewMode!=VM_THUMBNAILS)
		RemoveThumbnailsView();

	SetCurrentViewModeInternal(ViewMode);
	switch (ViewMode)
	{
		case VM_DETAILS:
			{
				/* While the folder is being listed, the column thread must not read the item data, so the rows are filled here. */
				if (m_bEnumerating)
				{
					int nItems=ListView_GetItemCount(m_hListView);
					for (int i=0; i<nItems; i++)
						FillColumnsForRow(i);
				}
				else
					QueueAllColumnData();
			}
			break;
	}
}

void CShellBrowser::SetCurrentViewModeInternal(DWORD ViewMode)
{
	DWORD dwStyle=LV_VIEW_DETAILS;
	switch (ViewMode)
	{
		case VM_THUMBNAILS:
			dwStyle=LV_VIEW_ICON;
			if (!m_bThumbnailsSetup)
				SetupThumbnailsView();
		break;

		case VM_DETAILS:
			{
				dwStyle=LV_VIEW_DETAILS;
				if (!m_bColumnsPlaced)
				{
					PlaceColumns();
					m_bColumnsPlaced=true;
				}
			}
		break;
	}
	m_ViewMode=ViewMode;
	SendMessage(m_hListView,LVM_SETVIEW,dwStyle,0);
}

HRESULT CShellBrowser::InitializeDragDropHelpers(void)
{
	HRESULT hr;
	hr=CoCreateInstance(CLSID_DragDropHelper,NULL,CLSCTX_INPROC_SERVER,
	IID_IDragSourceHelper,(LPVOID *)&m_pDragSourceHelper);
	if (SUCCEEDED(hr))
	{
		hr=m_pDragSourceHelper->QueryInterface(IID_IDropTargetHelper,(LPVOID *)&m_pDropTargetHelper);
		RegisterDragDrop(m_hListView,this);
		Release();
	}
	return hr;
}

void CShellBrowser::AllocateInitialItemMemory(void)
{
	m_pwfdFiles=(WIN32_FIND_DATA *)malloc(DEFAULT_MEM_ALLOC*sizeof(WIN32_FIND_DATA));
	m_pExtraItemInfo=(CItemObject *)malloc(DEFAULT_MEM_ALLOC*sizeof(CItemObject));
	m_iCurrentAllocation=DEFAULT_MEM_ALLOC;
}

void CShellBrowser::UpdateFileSelectionInfo(int iCacheIndex,BOOL Selected)
{
	ULARGE_INTEGER ulFileSize;
	ulFileSize.LowPart=m_pwfdFiles[iCacheIndex].nFileSizeLow;
	ulFileSize.HighPart=m_pwfdFiles[iCacheIndex].nFileSizeHigh;
	bool IsFolder=(m_pwfdFiles[iCacheIndex].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)!=0;
	if (Selected)
	{
		m_ulFileSelectionSize.QuadPart+=ulFileSize.QuadPart;
		if (IsFolder)
			m_NumFoldersSelected++;
		else
			m_NumFilesSelected++;
	}
	else
	{
		m_ulFileSelectionSize.QuadPart-=ulFileSize.QuadPart;
		if (IsFolder)
			m_NumFoldersSelected--;
		else
			m_NumFilesSelected--;
	}
}

bool CShellBrowser::FilenameMatchPattern(TCHAR *FileName) const
{
	if (lstrcmp(m_szFilterPattern,EMPTY_STRING)==0)
		return false;

	if (m_bFilterUseRegex)
	{
		try
		{
			// "Use *...* pattern" ticked: match anywhere in the name. Unticked: match the whole name.
			if (m_bFilterUseStarPattern)
				return std::regex_search(FileName,m_rxFilterPattern);
			else
				return std::regex_match(FileName,m_rxFilterPattern);
		}
		catch (const std::regex_error &)
		{
			return false;
		}
	}
	else
		return CheckWildcardMatch(m_szFilterPattern,FileName,m_bFilterCaseSensitive,m_bFilterUseStarPattern);
}

void CShellBrowser::QueryDisplayName(int iItem,UINT BufferSize,TCHAR *Buffer)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	ListView_GetItem(m_hListView,&lvItem);
	StringCchCopy(Buffer,BufferSize,m_pwfdFiles[(int)lvItem.lParam].cFileName);
}

bool CShellBrowser::QueryFullItemName(int iIndex,TCHAR *FullItemPath)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iIndex;
	lvItem.iSubItem=0;
	/* An item of a device driver has no path that anything outside the driver understands. */
	if (IsLocationFolder())
	{
		FullItemPath[0]=_T('\0');
		return false;
	}

	if (ListView_GetItem(m_hListView,&lvItem))
	{
		LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lvItem.lParam].pridl);
		GetDisplayName(pidlComplete,FullItemPath,SHGDN_FORPARSING);
		CoTaskMemFree(pidlComplete);
		return true;
	}
	return false;
}

std::shared_ptr<HistoryEntry_t> CShellBrowser::CreateHistoryPopup(HWND hParent,POINT *pt,bool bBackOrForward)
{
	int iSel=m_pHistoryManager->CreateHistoryPopupMenu(hParent,pt,bBackOrForward);
	if (!iSel)
		return nullptr;

	if (bBackOrForward)
		iSel=-iSel;

	return m_pHistoryManager->RetrievePath(iSel);
}

void CShellBrowser::SelectFiles(TCHAR *FileNamePattern)
{
	int iItem=LocateFileItemIndex(FileNamePattern);
	if (iItem!=-1)
	{
		NListView::FocusItem(m_hListView,iItem,true);
		NListView::SelectItem(m_hListView,iItem,true);
		ListView_EnsureVisible(m_hListView,iItem,FALSE);
	}
	else if (m_bEnumerating)
		m_strPendingSelectName=FileNamePattern;
}

int CShellBrowser::LocateFileItemIndex(const TCHAR *szFileName)
{
	int iInternalIndex=LocateFileItemInternalIndex(szFileName);
	if (iInternalIndex!=-1)
	{
		LV_FINDINFO	lvFind;
		lvFind.flags=LVFI_PARAM;
		lvFind.lParam=iInternalIndex;
		int iItem=ListView_FindItem(m_hListView,-1,&lvFind);
		return iItem;
	}
	return -1;
}

int CShellBrowser::LocateFileItemInternalIndex(const TCHAR *szFileName)
{
	/* While a batch of directory changes is applied, the index is used instead of searching the list view. */
	if (m_bFileNameIndexValid)
	{
		auto itr=m_FileNameIndex.find(szFileName);
		if (itr!=m_FileNameIndex.end())
			return itr->second;

		auto altItr=m_AltFileNameIndex.find(szFileName);
		if (altItr!=m_AltFileNameIndex.end())
			return altItr->second;

		return -1;
	}

	for (int i=0; i<m_nTotalItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);
		if ((lstrcmp(m_pwfdFiles[(int)lvItem.lParam].cFileName,szFileName)==0) ||
			  (lstrcmp(m_pwfdFiles[(int)lvItem.lParam].cAlternateFileName,szFileName)==0))
			return (int)lvItem.lParam;
	}
	return -1;
}

DWORD CShellBrowser::QueryFileAttributes(int iItem)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	ListView_GetItem(m_hListView,&lvItem);
	return m_pwfdFiles[(int)lvItem.lParam].dwFileAttributes;
}

WIN32_FIND_DATA *CShellBrowser::QueryFileFindData(int iItem)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	ListView_GetItem(m_hListView,&lvItem);
	return &m_pwfdFiles[(int)lvItem.lParam];
}

void CShellBrowser::DragStarted(int iFirstItem,POINT *ptCursor)
{
	if (iFirstItem!=-1)
	{
		POINT	ptOrigin;
		POINT	ptItem;
		ListView_GetItemPosition(m_hListView,iFirstItem,&ptItem);
		ListView_GetOrigin(m_hListView,&ptOrigin);
		m_ptDraggedOffset.x=ptOrigin.x+ptCursor->x-ptItem.x;
		m_ptDraggedOffset.y=ptOrigin.y+ptCursor->y-ptItem.y;
	}

	int iSelected=-1;
	while ((iSelected=ListView_GetNextItem(m_hListView,iSelected,LVNI_SELECTED))!=-1)
	{
		DraggedFile_t	df;
		QueryDisplayName(iSelected,MAX_PATH,df.szFileName);
		m_DraggedFilesList.push_back(df);
	}
	m_bDragging=TRUE;
}

void CShellBrowser::OnListViewGetDisplayInfo(LPARAM lParam)
{
	/* Construct an image here using the items actual icon. This image will be shown initially. If the item also has a thumbnail image,
	this will be found later, and will overwrite any image settings made here. Note that the initial icon image MUST be drawn
	first, or else it may be possible for the	thumbnail to be drawn before the initial image. */
	NMLVDISPINFO *pnmv=(NMLVDISPINFO*)lParam;
	LVITEM *plvItem=&pnmv->item;
	if (m_ViewMode==VM_THUMBNAILS)
	{
		plvItem->iImage=GetIconThumbnail(THUMBNAIL_TYPE_ICON,(int)plvItem->lParam,NULL);
		plvItem->mask|=LVIF_DI_SETITEM;
		if (!m_bNotifiedOfTermination)
			AddToThumbnailFinderQueue(plvItem->lParam);
		return;
	}
	if ((plvItem->mask & LVIF_IMAGE) && IsLocationFolder())
		plvItem->iImage=GetFileTypeIcon((int)plvItem->lParam); // By file type, which is quick
	else if (plvItem->mask & LVIF_IMAGE)
	{
		if (!(m_pwfdFiles[plvItem->lParam].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			plvItem->iImage=m_iFileIcon;
		else
			plvItem->iImage=m_iFolderIcon;
		if (!m_bNotifiedOfTermination)
			AddToIconFinderQueue(plvItem);
	}
	plvItem->mask|=LVIF_DI_SETITEM;
}

void CShellBrowser::AddToIconFinderQueue(LVITEM *plvItem)
{
	/* The icons of a device folder are already set, and there is no PIDL to ask with. */
	if (IsLocationFolder())
		return;

	EnterCriticalSection(&g_icon_cs);

	FolderListViewInfo_t lvil;

	lvil.hListView=m_hListView;
	lvil.iItem=plvItem->iItem;
	lvil.iItemInternal=(int)plvItem->lParam;
	lvil.pidlFull=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)plvItem->lParam].pridl);
	lvil.hEvent=m_hIconEvent;

	g_pListViewInfoList.push_back(lvil);

	/* This code CANNOT run at the same time as the
	queue remover code. Therefore, if this runs before
	the remover code is called, the number of APCs
	queued/ran will mismatch, and no APC will be queued.
	If it is run after the remover code is called, the
	number of APCs queued/ran will be the same. At this
	point, there is no way to stop the currently running
	APC from exiting. A new APC will thus be queued (and
	MUST be queued).
	The awake/asleep status of the thread therefore does
	NOT matter. */
	if (g_nAPCsRan==g_nAPCsQueued)
	{
		g_nAPCsQueued++;
		QueueUserAPC(FindIconAPC,m_hThread,(ULONG_PTR)this);
	}

	LeaveCriticalSection(&g_icon_cs);
}

void CShellBrowser::EmptyIconFinderQueue(void)
{
	EnterCriticalSection(&g_icon_cs);

	std::list<FolderListViewInfo_t>::iterator last;
	std::list<FolderListViewInfo_t>::iterator first;

	last=g_pListViewInfoList.end();

	for (first=g_pListViewInfoList.begin(); first!=g_pListViewInfoList.end(); )
	{
		if (first->hListView==m_hListView)
		{
			CoTaskMemFree(first->pidlFull);
			first=g_pListViewInfoList.erase(first);
		}
		else
		{
			++first;
		}
	}

	LeaveCriticalSection(&g_icon_cs);
}

BOOL RemoveFromIconFinderQueue(FolderListViewInfo_t *pListViewInfo,HANDLE hStopEvent)
{
	BOOL bQueueNotEmpty;

	EnterCriticalSection(&g_icon_cs);

	if (hStopEvent)
	{
		// Set the event into the signaled state
		SetEvent(hStopEvent);
	}

	if (g_pListViewInfoList.empty()==TRUE)
	{
		bQueueNotEmpty=FALSE;
		g_nAPCsRan++;
	}
	else
	{
		std::list<FolderListViewInfo_t>::iterator itr;

		itr=g_pListViewInfoList.end();

		itr--;

		*pListViewInfo=*itr;

		/* Set the event to the non-signalled
		state. */
		ResetEvent(pListViewInfo->hEvent);

		g_pListViewInfoList.erase(itr);

		bQueueNotEmpty=TRUE;
	}

	LeaveCriticalSection(&g_icon_cs);

	return bQueueNotEmpty;
}

/* What happens when a ShellBrowser is destroyed in the middle of this procedure:
As this code only relies on the iItem, iItemInternal, pidlFull and hListView members of the FolderListViewInfo_t
structure, there is no inherent danger in deleting a ShellBrowser in the middle of this code.
Since the FolderListViewInfo_t structure in use CANNOT be freed or destroyed outside of this code, there is
no danger in the pidlFull member becoming corrupted whilst this code is running.
At worst, the iItem, pidlFull and hListView members will become invalid when the ShellBrowser object is
destroyed, however the Win32 API will reject the call to ListView_SetItem if the ListView argument
is invalid, and so this is not expected to be a problem. */
void CALLBACK FindIconAPC(ULONG_PTR dwParam)
{
	FolderListViewInfo_t	pListViewInfo;
	LVITEM			lvItem;
	SHFILEINFO		shfi;
	DWORD_PTR		res=FALSE;
	BOOL			bQueueNotEmpty=TRUE;

	bQueueNotEmpty=RemoveFromIconFinderQueue(&pListViewInfo,NULL);

	while (bQueueNotEmpty)
	{
		/* This call may cause this thread to sleep. If another APC has been
		queued, it will be allowed through once this call has been made.
		Running another APC within the middle of this one will crash the program.
		Note: MUST use SHGFI_ICON here, rather than SHGFO_SYSICONINDEX, or else
		icon overlays won't be applied. */
		res=SHGetFileInfo((LPTSTR)pListViewInfo.pidlFull,0,&shfi,
			sizeof(SHFILEINFO),SHGFI_PIDL|SHGFI_ICON|SHGFI_OVERLAYINDEX);

		int iRow=LocateItemRow(pListViewInfo.hListView,pListViewInfo.iItem,pListViewInfo.iItemInternal);
		if (res!=0)
		{
			lvItem.mask=LVIF_IMAGE|LVIF_STATE;
			lvItem.iItem=iRow;
			lvItem.iSubItem=0;
			lvItem.iImage=shfi.iIcon;
			lvItem.stateMask=LVIS_OVERLAYMASK;

			/* Any icon overlay will be contained in the upper eight
			bits of shfi.iIcon. */
			lvItem.state=INDEXTOOVERLAYMASK(shfi.iIcon >> 24);

			if (iRow!=-1)
			ListView_SetItem(pListViewInfo.hListView,&lvItem);

			DestroyIcon(shfi.hIcon);
		}

		/* The PIDL belongs to the queue entry, so it is freed whether or not an icon was retrieved. */
		CoTaskMemFree(pListViewInfo.pidlFull);

		bQueueNotEmpty=RemoveFromIconFinderQueue(&pListViewInfo,pListViewInfo.hEvent);
	}
}

LPITEMIDLIST CShellBrowser::QueryItemRelativeIdl(int iItem)
{
	LVITEM lvItem;
	BOOL bRet;

	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	bRet=ListView_GetItem(m_hListView,&lvItem);

	if (bRet)
		return ILClone((ITEMIDLIST *)m_pExtraItemInfo[(int)lvItem.lParam].pridl);

	return NULL;
}

bool CShellBrowser::CanCreate(void)
{
	bool bCanCreate=false;

	/* The device folders of a driver are only read so far. */
	if (IsLocationFolder())
		return false;

	LPITEMIDLIST pidl;
	if (SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DESKTOP,NULL,0,&pidl)))
	{
		bCanCreate=!m_bVirtualFolder || CompareIdls(m_pidlDirectory,pidl) || NShellFileOperations::IsFolderWritable(m_pidlDirectory);
		CoTaskMemFree(pidl);
	}
	return bCanCreate;
}

void CShellBrowser::SetDirMonitorId(int iDirMonitorId)
{
	m_iDirMonitorId=iDirMonitorId;
}

int CShellBrowser::GetDirMonitorId(void)
{
	return m_iDirMonitorId;
}

int CShellBrowser::GenerateUniqueItemId(void)
{
	BOOL	bFound=FALSE;
	int		i=0;

	/* Cache the last position and start searching
	from there next time. If no free spot is found,
	search from 0 up to the cached spot. */

	for (i=m_iCachedPosition; i<m_iCurrentAllocation; i++)
	{
		if (m_pItemMap[i]==0)
		{
			m_pItemMap[i]=1;
			bFound=TRUE;
			break;
		}
	}

	if (!bFound)
	{
		for (i=0; i<m_iCachedPosition; i++)
		{
			if (m_pItemMap[i]==0)
			{
				m_pItemMap[i]=1;
				bFound=TRUE;
				break;
			}
		}
	}

	if (bFound)
	{
		m_iCachedPosition=i;
		return i;
	}
	else
	{
		m_iCachedPosition=0;
		return -1;
	}
}

void CShellBrowser::PositionDroppedItems(void)
{
	std::list<DroppedFile_t>::iterator	itr;
	BOOL bDropItemSet=FALSE;
	int	iItem;

	// LVNI_TOLEFT and LVNI_TORIGHT cause exceptions in details view
	if (m_ViewMode==VM_DETAILS)
	{
		m_DroppedFileNameList.clear();
		return;
	}

	if (!m_DroppedFileNameList.empty())
	{
		// The auto arrange style must be off for the items to be moved
		NListView::SetAutoArrange(m_hListView,FALSE);

		for (itr=m_DroppedFileNameList.begin(); itr!=m_DroppedFileNameList.end(); )
		{
			iItem=LocateFileItemIndex(itr->szFileName);

			if (iItem!=-1)
			{
				if (!bDropItemSet)
					m_iDropped=iItem;

				/* TODO: Merge this code with RepositionLocalFiles(). */
				LVFINDINFO lvfi;
				LVHITTESTINFO lvhti;
				RECT rcItem;
				POINT ptOrigin;
				POINT pt;
				POINT ptNext;
				BOOL bRowEnd=FALSE;
				BOOL bRowStart=FALSE;
				int iNext;
				int iHitItem;
				int nItems;

				pt=itr->DropPoint;

				ListView_GetOrigin(m_hListView,&ptOrigin);
				pt.x -= ptOrigin.x;
				pt.y -= ptOrigin.y;

				lvhti.pt=pt;
				iHitItem=ListView_HitTest(m_hListView,&lvhti);

				/* Based on NListView::HandleInsertionMark() code. */
				if (iHitItem!=-1 && lvhti.flags & LVHT_ONITEM)
				{
					ListView_GetItemRect(m_hListView,lvhti.iItem,&rcItem,LVIR_BOUNDS);
					if ((pt.x-rcItem.left)>((rcItem.right-rcItem.left)/2))
						iNext=iHitItem;
					else
					{
						iNext=ListView_GetNextItem(m_hListView,iHitItem,LVNI_TOLEFT);
						if (iNext==-1)
							iNext=iHitItem;
						bRowStart=(ListView_GetNextItem(m_hListView,iNext,LVNI_TOLEFT)==-1);
					}
				}
				else
				{
					lvfi.flags=LVFI_NEARESTXY;
					lvfi.pt=pt;
					lvfi.vkDirection=VK_UP;
					iNext=ListView_FindItem(m_hListView,-1,&lvfi);

					if (iNext==-1)
					{
						lvfi.flags=LVFI_NEARESTXY;
						lvfi.pt=pt;
						lvfi.vkDirection=VK_LEFT;
						iNext=ListView_FindItem(m_hListView,-1,&lvfi);
					}

					ListView_GetItemRect(m_hListView,iNext,&rcItem,LVIR_BOUNDS);

					if (pt.x>rcItem.left+((rcItem.right-rcItem.left)/2))
					{
						if (pt.y>rcItem.bottom)
						{
							int iBelow=ListView_GetNextItem(m_hListView,iNext,LVNI_BELOW);
							if (iBelow!=-1)
								iNext=iBelow;
						}
						bRowEnd=TRUE;
					}
					nItems=ListView_GetItemCount(m_hListView);
					ListView_GetItemRect(m_hListView,nItems-1,&rcItem,LVIR_BOUNDS);

					if ((pt.x>rcItem.left+((rcItem.right-rcItem.left)/2)) && pt.x<rcItem.right+((rcItem.right-rcItem.left)/2)+2 && pt.y>rcItem.top)
					{
						iNext=nItems-1;
						bRowEnd=TRUE;
					}

					if (!bRowEnd)
					{
						int iLeft=ListView_GetNextItem(m_hListView,iNext,LVNI_TOLEFT);
						if (iLeft!=-1)
							iNext=iLeft;
						else
							bRowStart=TRUE;
					}
				}

				ListView_GetItemPosition(m_hListView,iNext,&ptNext);

				/* Offset by 1 pixel in the x-direction. This ensures that
				the dropped item will always be placed AFTER iNext. */
				if (bRowStart)
				{
					ListView_SetItemPosition32(m_hListView,iItem,0,ptNext.y);
				}
				else
				{
					ListView_SetItemPosition32(m_hListView,iItem,ptNext.x+1,ptNext.y);
				}
				NListView::SelectItem(m_hListView,iItem,true);
				NListView::FocusItem(m_hListView,iItem,true);
				itr=m_DroppedFileNameList.erase(itr);
			}
			else
				++itr;
		}
		NListView::SetAutoArrange(m_hListView,TRUE);
	}
}

int CShellBrowser::DetermineItemSortedPosition(LPARAM lParam)
{
	/* The rows are in sorted order, so the position is found with a binary search rather than by comparing against
	every row. The result is the index of the first row that does not sort before the item, or the number of rows
	if there is none. */
	int iLow=0;
	int iHigh=ListView_GetItemCount(m_hListView);
	while (iLow<iHigh)
	{
		int iMid=iLow+(iHigh-iLow)/2;

		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=iMid;
		lvItem.iSubItem=0;
		if (ListView_GetItem(m_hListView,&lvItem) && SortItems(lParam,lvItem.lParam)>0)
			iLow=iMid+1;
		else
			iHigh=iMid;
	}
	return iLow;
}

bool CShellBrowser::HasFileSystemPath(int iItem)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	if (ListView_GetItem(m_hListView,&lvItem))
		return m_pExtraItemInfo[(int)lvItem.lParam].bHasPath;
	return false;
}

bool CShellBrowser::IsDeviceItem(int iItem)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	if (ListView_GetItem(m_hListView,&lvItem))
		return m_pExtraItemInfo[(int)lvItem.lParam].bDeviceItem;
	return false;
}

bool CShellBrowser::IsFileReal(int iItem)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	if (ListView_GetItem(m_hListView,&lvItem))
		return m_pExtraItemInfo[(int)lvItem.lParam].bReal;
	return false;
}

void CShellBrowser::SetGhostStatus(int iItem,bool bGhost)
{
	LVITEM lvItem;
	lvItem.mask=LVIF_PARAM;
	lvItem.iItem=iItem;
	lvItem.iSubItem=0;
	if (ListView_GetItem(m_hListView,&lvItem))
	{
		ListView_SetItemState(m_hListView,iItem,(bGhost ? LVIS_CUT : 0),LVIS_CUT);
	}
}

void CShellBrowser::FilterItem(int iItem,int iItemInternal)
{
	ULARGE_INTEGER ulFileSize;
	ulFileSize.LowPart=m_pwfdFiles[iItemInternal].nFileSizeLow;
	ulFileSize.HighPart=m_pwfdFiles[iItemInternal].nFileSizeHigh;
	m_ulTotalDirSize.QuadPart-=ulFileSize.QuadPart;
	if (NListView::IsItemSelected(m_hListView,iItem))
		m_ulFileSelectionSize.QuadPart-=ulFileSize.QuadPart;

	ListView_DeleteItem(m_hListView,iItem);
	m_nTotalItems--;
	m_FilteredItemsList.push_back(iItemInternal);
}

bool CShellBrowser::CompileFilterRegex(void)
{
	if (!m_bFilterUseRegex || lstrcmp(m_szFilterPattern,EMPTY_STRING)==0)
		return true;

	try
	{
		std::wregex rxPattern;
		if (m_bFilterCaseSensitive)
			rxPattern.assign(m_szFilterPattern);
		else
			rxPattern.assign(m_szFilterPattern,std::regex_constants::icase);
		m_rxFilterPattern=rxPattern;
	}
	catch (const std::regex_error &)
	{
		return false;
	}
	return true;
}

bool CShellBrowser::SetFilterPattern(TCHAR *szFilterPattern)
{
	TCHAR szPreviousPattern[SIZEOF_ARRAY(m_szFilterPattern)];
	StringCchCopy(szPreviousPattern,SIZEOF_ARRAY(szPreviousPattern),m_szFilterPattern);
	StringCchCopy(m_szFilterPattern,SIZEOF_ARRAY(m_szFilterPattern),szFilterPattern);
	if (!CompileFilterRegex())
	{
		// Keep the previous filter intact when the new pattern is invalid
		StringCchCopy(m_szFilterPattern,SIZEOF_ARRAY(m_szFilterPattern),szPreviousPattern);
		return false;
	}
	return true;
}

void CShellBrowser::ApplyFilter(bool bFilterStatus)
{
	m_bApplyFilter=bFilterStatus;

	/* The visible items are already in sorted order in the list view. The hidden items are not in the list view,
	so they are sorted here and merged in. This gives the full sorted order in one pass, without re-enumerating
	the folder and without any per-item list view operations. */
	int nVisible=ListView_GetItemCount(m_hListView);
	std::vector<int> VisibleItems;
	VisibleItems.reserve(nVisible);
	for (int i=0; i<nVisible; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);
		VisibleItems.push_back((int)lvItem.lParam);
	}

	std::vector<int> HiddenItems(m_FilteredItemsList.begin(),m_FilteredItemsList.end());
	std::stable_sort(HiddenItems.begin(),HiddenItems.end(),[this](int a,int b) { return SortItems(a,b)<0; });

	std::vector<int> AllItems;
	AllItems.reserve(VisibleItems.size()+HiddenItems.size());
	std::merge(VisibleItems.begin(),VisibleItems.end(),HiddenItems.begin(),HiddenItems.end(),
		std::back_inserter(AllItems),[this](int a,int b) { return SortItems(a,b)<0; });

	EmptyIconFinderQueue();
	EmptyThumbnailsQueue();
	EmptyColumnQueue();
	EmptyFolderQueue();

	/* Update the list view once: no redraw while the items are removed and re-inserted. */
	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);
	ListView_DeleteAllItems(m_hListView);

	/* Deleting the items sends selection notifications, so these are reset after the delete. */
	m_NumFilesSelected=0;
	m_NumFoldersSelected=0;
	m_ulTotalDirSize.QuadPart=0;
	m_ulFileSelectionSize.QuadPart=0;
	m_nTotalItems=0;

	m_FilteredItemsList.clear();
	m_AwaitingAddList.clear();

	/* Every thumbnail insert adds a new image to the image list, so start with a fresh one (as BrowseFolder does). */
	if (m_ViewMode==VM_THUMBNAILS)
		ResetThumbnailImageList((int)AllItems.size());

	int iItem=0;
	EnterCriticalSection(&m_column_cs);
	EnterCriticalSection(&m_folder_cs);
	for (int iItemInternal : AllItems)
	{
		if (FileToBeFiltered(iItemInternal))
		{
			m_FilteredItemsList.push_back(iItemInternal);
			continue;
		}

		AwaitingAdd_t	AwaitingAdd;
		AwaitingAdd.iItem=iItem;
		AwaitingAdd.iItemInternal=iItemInternal;
		AwaitingAdd.bPosition=FALSE;
		AwaitingAdd.iAfter=iItem-1;
		m_AwaitingAddList.push_back(AwaitingAdd);
		m_pColumnInfoList.push_back({iItemInternal,iItem});
		m_pFolderInfoList.push_back({iItemInternal,iItem});
		iItem++;
	}
	LeaveCriticalSection(&m_folder_cs);
	LeaveCriticalSection(&m_column_cs);

	/* The items are inserted in sorted order, so no sort is needed here. */
	InsertAwaitingItems();

	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);
	SendMessage(m_hOwner,WM_USER_UPDATEWINDOWS,0,0);
}

void CShellBrowser::ResetThumbnailImageList(int nItems)
{
	EnterCriticalSection(&g_csThumbnails);
	HIMAGELIST himlOld=ListView_GetImageList(m_hListView,LVSIL_NORMAL);
	// Create and set the new imagelist
	HIMAGELIST himl=ImageList_Create(m_ThumbnailSize,m_ThumbnailSize,ILC_COLOR32,nItems,nItems+100);
	ListView_SetImageList(m_hListView,himl,LVSIL_NORMAL);
	ImageList_Destroy(himlOld);
	LeaveCriticalSection(&g_csThumbnails);
}

void CShellBrowser::VerifySortMode(void)
{
	std::list<Column_t> *pActiveColumnList=GetCurrentColumnsList();
	bool bValid=false;
	for each (Column_t column in *pActiveColumnList)
	{
		if (m_SortMode==column.id)
		{
			bValid=true;
			break;
		}
	}
	if (!bValid)
		m_SortMode=CM_NAME;
}

void CShellBrowser::ResetFolderMemoryAllocations(void)
{
	for (int i=0; i<m_iCurrentAllocation; i++)
		if (m_pItemMap[i]==1)
			CoTaskMemFree(m_pExtraItemInfo[i].pridl);

	// If we're in thumbnails view, destroy the current imagelist, and create a new one
	if (m_ViewMode==VM_THUMBNAILS)
		ResetThumbnailImageList(ListView_GetItemCount(m_hListView));
	EnterCriticalSection(&m_csDirectoryAltered);
	m_AlteredList.clear();
	LeaveCriticalSection(&m_csDirectoryAltered);
	m_iCurrentAllocation=DEFAULT_MEM_ALLOC;
	m_pwfdFiles=(WIN32_FIND_DATA*)realloc(m_pwfdFiles,m_iCurrentAllocation*(sizeof(WIN32_FIND_DATA)));
	m_pExtraItemInfo=(CItemObject*)realloc(m_pExtraItemInfo,m_iCurrentAllocation*sizeof(CItemObject));
	m_pItemMap=(int *)realloc(m_pItemMap,m_iCurrentAllocation*sizeof(int));
	InitializeItemMap(0,m_iCurrentAllocation);
	CoTaskMemFree(m_pidlDirectory);
	m_FilteredItemsList.clear();
	m_AwaitingAddList.clear();
}

void CShellBrowser::SetTerminationStatus(void)
{
	CancelEnumeration();
	EmptyIconFinderQueue();
	EmptyThumbnailsQueue();
	EmptyColumnQueue();
	EmptyFolderQueue();
	m_bNotifiedOfTermination=true;
}

void CShellBrowser::ExportCurrentColumns(std::list<Column_t> &Columns)
{
	int iColumn=0;
	for (auto itr=m_pActiveColumnList->begin(); itr!=m_pActiveColumnList->end(); itr++)
	{
		if (m_ViewMode==VM_DETAILS)
		{
			itr->iWidth=ListView_GetColumnWidth(m_hListView,iColumn);
			iColumn++;
		}
	}
	Columns=*m_pActiveColumnList;
}

void CShellBrowser::QueueRename(LPCITEMIDLIST pidlItem)
{
	bool bItemFound=false;
	TCHAR szItem[MAX_PATH];
	GetDisplayName(pidlItem,szItem,SHGDN_INFOLDER);
	int nItems=ListView_GetItemCount(m_hListView);
	for (int i=0; i<nItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);
		LPITEMIDLIST pidlComplete=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lvItem.lParam].pridl);
		if (CompareIdls(pidlItem,pidlComplete))
		{
			CoTaskMemFree(pidlComplete);
			bItemFound=true;
			NListView::EditItemLabel(m_hListView,i);
			break;
		}
		CoTaskMemFree(pidlComplete);
	}
	if (!bItemFound && m_bEnumerating)
	{
		/* The item may not have been listed yet, so this is tried again once the folder has been. */
		CoTaskMemFree(m_pidlPendingRename);
		m_pidlPendingRename=ILClone(pidlItem);
	}
	else if (!bItemFound)
	{
		m_bNewItemCreated=TRUE;
		m_pidlNewItem=ILClone(pidlItem);
	}
}

/* The shell is about to create an item in this folder (through the "New" menu). The next item that is added to the folder is put into
edit mode, once it shows in the list. */
void CShellBrowser::ExpectNewItem()
{
	m_bExpectNewItem=true;
	m_dwExpectNewItemUntil=GetTickCount()+5000;
}

void CShellBrowser::SelectItems(const std::list<std::wstring> &PastedFileList)
{
	bool bFocused=false;
	std::list<std::wstring> NotFound;

	/* A large paste makes this loop long. Rows are found through the name index, and the list view is not
	redrawn, nor is the status bar updated, for each item. */
	BuildFileNameIndex();
	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)FALSE,(LPARAM)NULL);
	SendMessage(m_hOwner,WM_USER_SELECTINGITEMS,TRUE,m_ID);

	for (const auto &PastedFile : PastedFileList)
	{
		int iIndex=LocateFileItemIndex(PastedFile.c_str());
		if (iIndex!=-1)
		{
			NListView::SelectItem(m_hListView,iIndex,true);
			if (!bFocused)
			{
				/* Focus on the first item, and ensure it is visible. */
				NListView::FocusItem(m_hListView,iIndex,true);
				ListView_EnsureVisible(m_hListView,iIndex,FALSE);
				bFocused=true;
			}
		}
		else
			NotFound.push_back(PastedFile);
	}

	SendMessage(m_hOwner,WM_USER_SELECTINGITEMS,FALSE,m_ID);
	SendMessage(m_hListView,WM_SETREDRAW,(WPARAM)TRUE,(LPARAM)NULL);
	ClearFileNameIndex();

	/* Items that are not in the list yet are selected when they are added (see DirectoryAltered). */
	EnterCriticalSection(&m_csDirectoryAltered);
	m_FileSelectionList.swap(NotFound);
	LeaveCriticalSection(&m_csDirectoryAltered);
}

void CShellBrowser::RefreshAllIcons(void)
{
	LVITEM lvItem;
	int i=0;

	for (i=0; i<m_nTotalItems; i++)
	{
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);

		/* BUG: If any items' index changes while the icons are been updated, it may not be updated. Need to loop through
		all active items (in internal structure, find in listview, and update). */
		AddToIconFinderQueue(&lvItem);
	}
}

void CShellBrowser::OnDeviceChange(WPARAM wParam,LPARAM lParam)
{
	if (CompareVirtualFolders(m_CurDir,CSIDL_DRIVES))
	{
		switch (wParam)
		{
			// Device has being added/inserted. Update the drives toolbar as necessary
			case DBT_DEVICEARRIVAL:
				{
					DEV_BROADCAST_HDR *dbh=(DEV_BROADCAST_HDR*)lParam;
					if (dbh->dbch_devicetype==DBT_DEVTYP_VOLUME)
					{
						DEV_BROADCAST_VOLUME *pdbv=(DEV_BROADCAST_VOLUME*)dbh;

						TCHAR chDrive,szDrive[3];
						int iBitIndex=-1;
						chDrive=GetFirstDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
						while (iBitIndex!=-1)
						{
							StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:"),chDrive);

							if (pdbv->dbcv_flags & DBTF_MEDIA)
								UpdateDriveIcon(szDrive);		// Media changed (es. new CD)
							else
								OnFileActionAdded(szDrive);	// Drive inserted

							chDrive=GetNextDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
						}
					}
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
							if (pdbv->dbcv_flags & DBTF_MEDIA)
								UpdateDriveIcon(szDrive);	// Media changed (es. new CD)
							else
								RemoveDrive(szDrive);			// Drive removed
							chDrive=GetNextDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
						}
					}
				}
				break;
		}
	}
}

void CShellBrowser::UpdateDriveIcon(TCHAR *szDrive)
{
	for (int i=0; i<m_nTotalItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);
		if (wcsncmp(szDrive,m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,2)==0)
		{
			SHFILEINFO shfi;
			SHGetFileInfo(szDrive,0,&shfi,sizeof(shfi),SHGFI_SYSICONINDEX);
			lvItem.mask=LVIF_IMAGE;
			lvItem.iImage=shfi.iIcon;
			lvItem.iItem=(int)lvItem.lParam;
			lvItem.iSubItem=0;
			ListView_SetItem(m_hListView,&lvItem);
			break;
		}
	}
}

void CShellBrowser::RemoveDrive(TCHAR *szDrive)
{
	for (int i=0; i<m_nTotalItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_PARAM;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		ListView_GetItem(m_hListView,&lvItem);
		if (wcsncmp(szDrive,m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName,2)==0)
		{
			RemoveItem((int)lvItem.lParam);
			break;
		}
	}
}

std::list<Column_t>* CShellBrowser::GetCurrentColumnsList()
{
	if (CompareVirtualFolders(m_CurDir,CSIDL_DRIVES))
		return &m_MyComputerColumnList;
	else if (CompareVirtualFolders(m_CurDir,CSIDL_PRINTERS))
		return &m_PrintersColumnList;
	else if (CompareVirtualFolders(m_CurDir,CSIDL_CONTROLS) ||
					 CompareVirtualFolders(m_CurDir,CSIDL_CONNECTIONS) ||
					 CompareVirtualFolders(m_CurDir,CSIDL_NETWORK))
		return &m_OthersColumnList;
	else 
		return &m_RealFolderColumnList;
}

std::list<Column_t>::iterator CShellBrowser::GetColumnFromPosition(std::list<Column_t> &ColumnList,const int columnPos)
{
	int iCurrentPos=0;
	for (auto itr=ColumnList.begin(); itr!=ColumnList.end(); itr++)
	{
		if (iCurrentPos==columnPos)
			return itr;
		iCurrentPos++;
	}
	return ColumnList.end();
}

