#include "stdafx.h"
#include "ShellBrowser.h"
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"


#define SHIL_JUMBO	0x4

void CALLBACK	TimerProc(HWND hwnd,UINT uMsg,UINT_PTR idEvent,DWORD dwTime);
void CALLBACK	FindIconAPC(ULONG_PTR dwParam);
BOOL			RemoveFromIconFinderQueue(FolderListViewInfo_t *pListViewInfo,HANDLE hStopEvent);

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
	
	if(m_iRefCount == 0)
	{
		delete this;
		return 0;
	}

	return m_iRefCount;
}

CShellBrowser *CShellBrowser::CreateNew(HWND hOwner,HWND hListView,InitialSettings_t *pSettings, HANDLE hIconThread)
{
	return new CShellBrowser(hOwner,hListView,pSettings,hIconThread);
}

CShellBrowser::CShellBrowser(HWND hOwner,HWND hListView,InitialSettings_t *pSettings,HANDLE hIconThread)
{
	m_iRefCount = 1;

	m_hListView	= hListView;
	m_hOwner	= hOwner;

	InitializeDragDropHelpers();

	AllocateInitialItemMemory();

	m_pPathManager				=new CPathManager();

	m_SortMode						=FSM_NAME;
	m_ViewMode						=VM_ICONS;
	m_bSortAscending			=TRUE;
	m_bAutoArrange				=true;
	m_bFolderVisited			=FALSE;
	m_bApplyFilter				=FALSE;
	m_bFilterCaseSensitive=false;
	m_bFilterUseRegex			=false;
	m_bFilterUseStarFilenamePattern=true;

	/* Internal state. */
	m_bColumnsPlaced		=false;
	m_bOverFolder				=FALSE;
	m_bDragging					=FALSE;
	m_bVirtualFolder		=false;
	m_bThumbnailsSetup	=FALSE;
	m_iDirMonitorId			=-1;
	m_pActiveColumnList	=NULL;
	m_bPerformingDrag		=FALSE;
	m_bNotifiedOfTermination=false;
	m_bNewItemCreated		=FALSE;
	m_iDropped					=-1;
	m_iUniqueFolderIndex=0;
	m_pidlDirectory			=NULL;

	SetUserOptions(pSettings);

	NListView::SetAutoArrange(m_hListView,m_bAutoArrange);

	m_nAwaitingAdd = 0;

	m_pItemMap = (int *)malloc(m_iCurrentAllocation * sizeof(int));

	InitializeItemMap(0,m_iCurrentAllocation);

	InitializeCriticalSection(&m_csDirectoryAltered);
	InitializeCriticalSection(&m_column_cs);
	InitializeCriticalSection(&m_folder_cs);

	if(!g_bcsThumbnailInitialized)
	{
		InitializeCriticalSection(&g_csThumbnails);
		g_bcsThumbnailInitialized = TRUE;
	}

	m_hThread = hIconThread;

	m_iFolderIcon=GetDefaultIcon(DEFAULT_ICON_FOLDER);
	m_iFileIcon=GetDefaultIcon(DEFAULT_ICON_FILE);

	if(!g_bInitialized)
	{
		g_nAPCsRan = 0;
		g_nAPCsQueued = 0;
		InitializeCriticalSection(&g_icon_cs);
		g_bInitialized = TRUE;
	}

	m_hIconEvent = CreateEvent(NULL,TRUE,TRUE,NULL);
	m_hColumnQueueEvent = CreateEvent(NULL,TRUE,TRUE,NULL);
	m_hFolderQueueEvent = CreateEvent(NULL,TRUE,TRUE,NULL);
}

CShellBrowser::~CShellBrowser()
{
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

	delete m_pPathManager;
	free(m_pItemMap);
	free(m_pExtraItemInfo);
	free(m_pwfdFiles);
}

HRESULT CShellBrowser::SetCurrentViewMode(DWORD ViewMode)
{
	if(ViewMode == m_ViewMode)
		return S_FALSE;

	if(m_ViewMode == VM_THUMBNAILS && ViewMode != VM_THUMBNAILS)
		RemoveThumbnailsView();

	SetCurrentViewModeInternal(ViewMode);

	switch(ViewMode)
	{
		case VM_DETAILS:
			{
				for(int i=0; i<m_nTotalItems; i++)
					m_pColumnInfoList.push_back(i);

				this->AddRef();
				QueueUserAPC(SetAllColumnDataAPC,m_hThread,(ULONG_PTR)this);
			}
			break;

		case VM_TILES:
			SetTileViewInfo();
			break;
	}

	return S_OK;
}

/* Explicitly sets the view mode within in the listview.
This function also initializes any items needed to support
the current view mode. This MUST be done within this
function, as when a tab is first opened, the view settings
will need to be initialized. */
void CShellBrowser::SetCurrentViewModeInternal(DWORD ViewMode)
{
	DWORD dwStyle;

	switch(ViewMode)
	{
	case VM_EXTRALARGEICONS:
		{
			IImageList *pImageList = NULL;

			SHGetImageList(SHIL_JUMBO,IID_IImageList,(void **)&pImageList);
			ListView_SetImageList(m_hListView,(HIMAGELIST)pImageList,LVSIL_NORMAL);
			pImageList->Release();
		}
		break;

	case VM_LARGEICONS:
		{
			IImageList *pImageList = NULL;

			SHGetImageList(SHIL_EXTRALARGE,IID_IImageList,(void **)&pImageList);
			ListView_SetImageList(m_hListView,(HIMAGELIST)pImageList,LVSIL_NORMAL);
			pImageList->Release();
		}
		break;

	/* Do nothing. This will setup the listview by itself. */
	case VM_THUMBNAILS:
		break;

	case VM_TILES:
	case VM_ICONS:
	case VM_SMALLICONS:
	case VM_LIST:
	case VM_DETAILS:
		{
			IImageList *pImageList = NULL;

			SHGetImageList(SHIL_LARGE,IID_IImageList,(void **)&pImageList);
			ListView_SetImageList(m_hListView,(HIMAGELIST)pImageList,LVSIL_NORMAL);
			pImageList->Release();
		}
		break;
	}

	/* Delete all the tile view columns. */
	if(m_ViewMode == VM_TILES && ViewMode != VM_TILES)
		DeleteTileViewColumns();

	switch(ViewMode)
	{
		case VM_TILES:
			dwStyle = LV_VIEW_TILE;

			InsertTileViewColumns();
			break;

		case VM_EXTRALARGEICONS:
		case VM_LARGEICONS:
		case VM_ICONS:
			dwStyle = LV_VIEW_ICON;
			break;

		case VM_SMALLICONS:
			dwStyle = LV_VIEW_SMALLICON;
			break;

		case VM_LIST:
			dwStyle = LV_VIEW_LIST;
			break;

		case VM_DETAILS:
			dwStyle = LV_VIEW_DETAILS;

			if (!m_bColumnsPlaced)
			{
				PlaceColumns();
				m_bColumnsPlaced=true;
			}
			break;

		case VM_THUMBNAILS:
			dwStyle = LV_VIEW_ICON;

			if(!m_bThumbnailsSetup)
				SetupThumbnailsView();
			break;

		default:
			dwStyle = LV_VIEW_ICON;
			ViewMode = VM_ICONS;
			break;
	}

	m_ViewMode=ViewMode;
	SendMessage(m_hListView,LVM_SETVIEW,dwStyle,0);
}

HRESULT CShellBrowser::GetCurrentViewMode(UINT *pViewMode)
{
	if(pViewMode == NULL)
		return E_INVALIDARG;

	*pViewMode = m_ViewMode;

	return S_OK;
}

void CShellBrowser::InitializeItemMap(int iStart,int iEnd)
{
	int i = 0;

	for(i = iStart;i < iEnd;i++)
	{
		m_pItemMap[i] = 0;
	}

	m_iCachedPosition = 0;
}

HRESULT CShellBrowser::InitializeDragDropHelpers(void)
{
	HRESULT hr;

	/* Initialize the drag source helper, and use it to initialize the drop target helper. */
	hr = CoCreateInstance(CLSID_DragDropHelper,NULL,CLSCTX_INPROC_SERVER,
	IID_IDragSourceHelper,(LPVOID *)&m_pDragSourceHelper);

	if(SUCCEEDED(hr))
	{
		hr = m_pDragSourceHelper->QueryInterface(IID_IDropTargetHelper,(LPVOID *)&m_pDropTargetHelper);

		RegisterDragDrop(m_hListView,this);

		/* RegisterDragDrop calls AddRef on initialization. */
		Release();
	}

	return hr;
}

void CShellBrowser::SetUserOptions(InitialSettings_t *is)
{
	m_bAutoArrange				=is->bAutoArrange;
	m_bSortAscending			=is->bSortAscending;
	m_SortMode						=is->SortMode;
	m_ViewMode						=is->ViewMode;
	m_bApplyFilter				=is->bApplyFilter;
	m_bFilterCaseSensitive=is->bFilterCaseSensitive;
	m_bFilterUseRegex			=is->bFilterUseRegex;
	m_bFilterUseStarFilenamePattern=is->bFilterUseStarFilenamePattern;

	StringCchCopy(m_szFilterPattern,SIZEOF_ARRAY(m_szFilterPattern),is->szFilterPattern);

	m_ControlPanelColumnList=*is->pControlPanelColumnList;
	m_MyComputerColumnList=*is->pMyComputerColumnList;
	m_MyNetworkPlacesColumnList=*is->pMyNetworkPlacesColumnList;
	m_NetworkConnectionsColumnList=*is->pNetworkConnectionsColumnList;
	m_PrintersColumnList=*is->pPrintersColumnList;
	m_RealFolderColumnList=*is->pRealFolderColumnList;
}

void CShellBrowser::AllocateInitialItemMemory(void)
{
	m_pwfdFiles=(WIN32_FIND_DATA *)malloc(DEFAULT_MEM_ALLOC * sizeof(WIN32_FIND_DATA));
	m_pExtraItemInfo=(CItemObject *)malloc(DEFAULT_MEM_ALLOC * sizeof(CItemObject));
	m_iCurrentAllocation=DEFAULT_MEM_ALLOC;
}

void CShellBrowser::SetResourceModule(HINSTANCE hResourceModule)
{
	m_hResourceModule = hResourceModule;
}

void CShellBrowser::InsertTileViewColumns(void)
{
	LVTILEVIEWINFO lvtvi;
	LVCOLUMN lvColumn;

	/* Name. */
	lvColumn.mask		= LVCF_TEXT;
	lvColumn.pszText	= EMPTY_STRING;
	ListView_InsertColumn(m_hListView,1,&lvColumn);

	/* Type. */
	lvColumn.mask		= LVCF_TEXT;
	lvColumn.pszText	= EMPTY_STRING;
	ListView_InsertColumn(m_hListView,2,&lvColumn);

	/* File size. */
	lvColumn.mask		= LVCF_TEXT;
	lvColumn.pszText	= EMPTY_STRING;
	ListView_InsertColumn(m_hListView,3,&lvColumn);

	lvtvi.cbSize	= sizeof(lvtvi);
	lvtvi.dwMask	= LVTVIM_COLUMNS;
	lvtvi.dwFlags	= LVTVIF_AUTOSIZE;
	lvtvi.cLines	= 2;
	ListView_SetTileViewInfo(m_hListView,&lvtvi);
}

void CShellBrowser::DeleteTileViewColumns(void)
{
	ListView_DeleteColumn(m_hListView,3);
	ListView_DeleteColumn(m_hListView,2);
	ListView_DeleteColumn(m_hListView,1);
}

void CShellBrowser::SetTileViewInfo(void)
{
	LVITEM lvItem;
	BOOL bRes;
	int nItems;
	int i = 0;

	nItems = ListView_GetItemCount(m_hListView);

	for(i = 0;i < nItems;i++)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		bRes = ListView_GetItem(m_hListView,&lvItem);

		if(bRes)
		{
			SetTileViewItemInfo(i,(int)lvItem.lParam);
		}
	}
}

/* TODO: Make this function configurable. */
void CShellBrowser::SetTileViewItemInfo(int iItem,int iItemInternal)
{
	SHFILEINFO shfi;
	LVTILEINFO lvti;
	UINT uColumns[2] = {1,2};
	TCHAR FullFileName[MAX_PATH];

	lvti.cbSize		= sizeof(lvti);
	lvti.iItem		= iItem;
	lvti.cColumns	= 2;
	lvti.puColumns	= uColumns;
	ListView_SetTileInfo(m_hListView,&lvti);

	QueryFullItemName(iItem,FullFileName);

	SHGetFileInfo(FullFileName,0,
		&shfi,sizeof(SHFILEINFO),SHGFI_TYPENAME);

	ListView_SetItemText(m_hListView,iItem,1,shfi.szTypeName);

	if((m_pwfdFiles[iItemInternal].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) !=
		FILE_ATTRIBUTE_DIRECTORY)
	{
		TCHAR			lpszFileSize[32];
		ULARGE_INTEGER	lFileSize;

		lFileSize.LowPart = m_pwfdFiles[iItemInternal].nFileSizeLow;
		lFileSize.HighPart = m_pwfdFiles[iItemInternal].nFileSizeHigh;

		FormatSizeString(lFileSize,lpszFileSize,SIZEOF_ARRAY(lpszFileSize));

		ListView_SetItemText(m_hListView,iItem,2,lpszFileSize);
	}
}

void CShellBrowser::UpdateFileSelectionInfo(int iCacheIndex,BOOL Selected)
{
	ULARGE_INTEGER	ulFileSize;
	BOOL			IsFolder;

	IsFolder = (m_pwfdFiles[iCacheIndex].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
	== FILE_ATTRIBUTE_DIRECTORY;

	ulFileSize.LowPart = m_pwfdFiles[iCacheIndex].nFileSizeLow;
	ulFileSize.HighPart = m_pwfdFiles[iCacheIndex].nFileSizeHigh;

	if(Selected)
	{
		if(IsFolder)
			m_NumFoldersSelected++;
		else
			m_NumFilesSelected++;

		m_ulFileSelectionSize.QuadPart += ulFileSize.QuadPart;
	}
	else
	{
		if(IsFolder)
			m_NumFoldersSelected--;
		else
			m_NumFilesSelected--;

		m_ulFileSelectionSize.QuadPart -= ulFileSize.QuadPart;
	}
}

BOOL CShellBrowser::IsFilenameFiltered(TCHAR *FileName) const
{
	if (m_bFilterUseRegex)
	{
		if (regex_match(FileName,m_rxFilterPattern))
			return FALSE;
	}
	else
	{
		if (CheckWildcardMatch(m_szFilterPattern,FileName,m_bFilterCaseSensitive))
			return FALSE;
	}

	return TRUE;
}

int CShellBrowser::QueryDisplayName(int iItem,UINT BufferSize,TCHAR *Buffer)
{
	LVITEM lvItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	ListView_GetItem(m_hListView,&lvItem);

	StringCchCopy(Buffer,BufferSize,m_pwfdFiles[(int)lvItem.lParam].cFileName);

	return lstrlen(Buffer);
}

HRESULT CShellBrowser::QueryFullItemName(int iIndex,TCHAR *FullItemPath)
{
	LVITEM			lvItem;
	BOOL			bRes;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iIndex;
	lvItem.iSubItem	= 0;
	bRes = ListView_GetItem(m_hListView,&lvItem);

	if(bRes)
	{
		QueryFullItemNameInternal((int)lvItem.lParam,FullItemPath);

		return S_OK;
	}

	return E_FAIL;
}

void CShellBrowser::QueryFullItemNameInternal(int iItemInternal,TCHAR *szFullFileName)
{
	LPITEMIDLIST	pidlComplete = NULL;

	pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[iItemInternal].pridl);

	GetDisplayName(pidlComplete,szFullFileName,SHGDN_FORPARSING);

	CoTaskMemFree(pidlComplete);
}

UINT CShellBrowser::QueryCurrentDirectory(int BufferSize,TCHAR *Buffer)
{
	if(BufferSize < (lstrlen(m_CurDir) + 1))
	{
		Buffer = NULL;
		return lstrlen(m_CurDir);
	}

	StringCchCopy(Buffer,BufferSize,m_CurDir);

	return lstrlen(m_CurDir);
}

LPITEMIDLIST CShellBrowser::QueryCurrentDirectoryIdl(void)
{
	return ILClone(m_pidlDirectory);
}

HRESULT CShellBrowser::CreateHistoryPopup(IN HWND hParent,OUT LPITEMIDLIST *pidl,
IN POINT *pt,IN BOOL bBackOrForward)
{
	int iSel;

	iSel = m_pPathManager->CreateHistoryPopupMenu(hParent,pt,bBackOrForward);

	if(iSel == 0)
		return E_FAIL;

	if(bBackOrForward)
		iSel = -iSel;

	*pidl = m_pPathManager->RetrievePath(iSel);

	return S_OK;
}

BOOL CShellBrowser::IsBackHistory(void)
{
	int nBackPathsStored;

	nBackPathsStored = m_pPathManager->GetNumBackPathsStored();

	if(nBackPathsStored == 0)
		return FALSE;

	return TRUE;
}

BOOL CShellBrowser::IsForwardHistory(void)
{
	int nForwardPathsStored;

	nForwardPathsStored = m_pPathManager->GetNumForwardPathsStored();

	if(nForwardPathsStored == 0)
		return FALSE;

	return TRUE;
}

void CShellBrowser::GetBackHistory(std::list<LPITEMIDLIST> *lHistory)
{
	return m_pPathManager->GetBackHistory(lHistory);
}

void CShellBrowser::GetForwardHistory(std::list<LPITEMIDLIST> *lHistory)
{
	return m_pPathManager->GetForwardHistory(lHistory);
}

LPITEMIDLIST CShellBrowser::RetrieveHistoryItemWithoutUpdate(int iItem)
{
	return m_pPathManager->RetrievePathWithoutUpdate(iItem);
}

LPITEMIDLIST CShellBrowser::RetrieveHistoryItem(int iItem)
{
	return m_pPathManager->RetrievePath(iItem);
}

BOOL CShellBrowser::CanBrowseUp(void)
{
	return !IsNamespaceRoot(m_pidlDirectory);
}

int CShellBrowser::SelectFiles(TCHAR *FileNamePattern)
{
	int iItem;
	
	iItem = LocateFileItemIndex(FileNamePattern);

	if(iItem != -1)
	{
		NListView::FocusItem(m_hListView,iItem,TRUE);
		NListView::SelectItem(m_hListView,iItem,TRUE);
		ListView_EnsureVisible(m_hListView,iItem,FALSE);
		return 1;
	}

	return 0;
}

int CShellBrowser::LocateFileItemIndex(const TCHAR *szFileName)
{
	LV_FINDINFO	lvFind;
	int			iItem;
	int			iInternalIndex;

	iInternalIndex = LocateFileItemInternalIndex(szFileName);

	if(iInternalIndex != -1)
	{
		lvFind.flags	= LVFI_PARAM;
		lvFind.lParam	= iInternalIndex;
		iItem			= ListView_FindItem(m_hListView,-1,&lvFind);

		return iItem;
	}

	return -1;
}

int CShellBrowser::LocateFileItemInternalIndex(const TCHAR *szFileName)
{
	LVITEM	lvItem;
	int		i = 0;

	for(i = 0;i < m_nTotalItems;i++)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		ListView_GetItem(m_hListView,&lvItem);

		if((lstrcmp(m_pwfdFiles[(int)lvItem.lParam].cFileName,szFileName) == 0) ||
			(lstrcmp(m_pwfdFiles[(int)lvItem.lParam].cAlternateFileName,szFileName) == 0))
		{
			return (int)lvItem.lParam;
			break;
		}
	}

	return -1;
}

DWORD CShellBrowser::QueryFileAttributes(int iItem)
{
	LVITEM lvItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	ListView_GetItem(m_hListView,&lvItem);

	return m_pwfdFiles[(int)lvItem.lParam].dwFileAttributes;
}

WIN32_FIND_DATA *CShellBrowser::QueryFileFindData(int iItem)
{
	LVITEM lvItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	ListView_GetItem(m_hListView,&lvItem);

	return &m_pwfdFiles[(int)lvItem.lParam];
}

void CShellBrowser::DragStarted(int iFirstItem,POINT *ptCursor)
{
	DraggedFile_t	df;
	int				iSelected = -1;

	if(iFirstItem != -1)
	{
		POINT	ptOrigin;
		POINT	ptItem;

		ListView_GetItemPosition(m_hListView,iFirstItem,&ptItem);

		ListView_GetOrigin(m_hListView,&ptOrigin);

		m_ptDraggedOffset.x = ptOrigin.x + ptCursor->x - ptItem.x;
		m_ptDraggedOffset.y = ptOrigin.y + ptCursor->y - ptItem.y;
	}

	while((iSelected = ListView_GetNextItem(m_hListView,iSelected,LVNI_SELECTED)) != -1)
	{
		QueryDisplayName(iSelected,MAX_PATH,df.szFileName);

		m_DraggedFilesList.push_back(df);
	}

	m_bDragging = TRUE;
}

void CShellBrowser::DragStopped(void)
{
	m_DraggedFilesList.clear();

	m_bDragging = FALSE;
}

void CShellBrowser::OnListViewGetDisplayInfo(LPARAM lParam)
{
	NMLVDISPINFO	*pnmv = NULL;
	LVITEM			*plvItem = NULL;
	NMHDR			*nmhdr = NULL;

	pnmv	= (NMLVDISPINFO *)lParam;
	plvItem	= &pnmv->item;
	nmhdr	= &pnmv->hdr;

	/* Construct an image here using the items
	acual icon. This image will be shown initially.
	If the item also has a thumbnail image, this
	will be found later, and will overwrite any
	image settings made here.
	Note that the initial icon image MUST be drawn
	first, or else it may be possible for the
	thumbnail to be drawn before the initial
	image. */
	if(m_ViewMode == VM_THUMBNAILS)
	{
		plvItem->iImage = GetIconThumbnail((int)plvItem->lParam);
		plvItem->mask |= LVIF_DI_SETITEM;

		/* Finally, add this item to the thumbnail queue... */
		if (!m_bNotifiedOfTermination)
			AddToThumbnailFinderQueue(plvItem->lParam);

		return;
	}

	if((plvItem->mask & LVIF_IMAGE) == LVIF_IMAGE)
	{
		if((m_pwfdFiles[plvItem->lParam].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != FILE_ATTRIBUTE_DIRECTORY)
		{
			/* File. */
			plvItem->iImage	= m_iFileIcon;
		}
		else
		{
			/* Folder. */
			plvItem->iImage	= m_iFolderIcon;
		}

		if (!m_bNotifiedOfTermination)
			AddToIconFinderQueue(plvItem);
	}

	plvItem->mask |= LVIF_DI_SETITEM;
}

void CShellBrowser::AddToIconFinderQueue(LVITEM *plvItem)
{
	EnterCriticalSection(&g_icon_cs);

	FolderListViewInfo_t lvil;

	lvil.hListView	= m_hListView;
	lvil.iItem		= plvItem->iItem;
	lvil.pidlFull	= ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)plvItem->lParam].pridl);
	lvil.hEvent		= m_hIconEvent;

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
	if(g_nAPCsRan == g_nAPCsQueued)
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

	last = g_pListViewInfoList.end();

	for(first = g_pListViewInfoList.begin();first != g_pListViewInfoList.end();)
	{
		if(first->hListView == m_hListView)
		{
			CoTaskMemFree(first->pidlFull);
			first = g_pListViewInfoList.erase(first);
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

	if(hStopEvent != NULL)
	{
		// Set the event into the signaled state
		SetEvent(hStopEvent);
	}

	if(g_pListViewInfoList.empty() == TRUE)
	{
		bQueueNotEmpty = FALSE;
		g_nAPCsRan++;
	}
	else
	{
		std::list<FolderListViewInfo_t>::iterator itr;

		itr = g_pListViewInfoList.end();

		itr--;

		*pListViewInfo = *itr;

		/* Set the event to the non-signalled
		state. */
		ResetEvent(pListViewInfo->hEvent);

		g_pListViewInfoList.erase(itr);

		bQueueNotEmpty = TRUE;
	}

	LeaveCriticalSection(&g_icon_cs);

	return bQueueNotEmpty;
}

/* What happens when a ShellBrowser is destroyed in the middle of this procedure:
As this code only relies on the iItem, pidlFull and hListView members of the FolderListViewInfo_t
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
	DWORD_PTR		res = FALSE;
	BOOL			bQueueNotEmpty = TRUE;

	bQueueNotEmpty = RemoveFromIconFinderQueue(&pListViewInfo,NULL);

	while(bQueueNotEmpty)
	{
		/* This call may cause this thread to sleep. If another APC has been
		queued, it will be allowed through once this call has been made.
		Running another APC within the middle of this one will crash the program.
		Note: MUST use SHGFI_ICON here, rather than SHGFO_SYSICONINDEX, or else
		icon overlays won't be applied. */
		res = SHGetFileInfo((LPTSTR)pListViewInfo.pidlFull,0,&shfi,
			sizeof(SHFILEINFO),SHGFI_PIDL|SHGFI_ICON|SHGFI_OVERLAYINDEX);

		if(res != 0)
		{
			lvItem.mask			= LVIF_IMAGE|LVIF_STATE;
			lvItem.iItem		= pListViewInfo.iItem;
			lvItem.iSubItem		= 0;
			lvItem.iImage		= shfi.iIcon;
			lvItem.stateMask	= LVIS_OVERLAYMASK;

			/* Any icon overlay will be contained in the upper eight
			bits of shfi.iIcon. */
			lvItem.state		= INDEXTOOVERLAYMASK(shfi.iIcon >> 24);

			ListView_SetItem(pListViewInfo.hListView,&lvItem);

			DestroyIcon(shfi.hIcon);
			CoTaskMemFree(pListViewInfo.pidlFull);
		}

		bQueueNotEmpty = RemoveFromIconFinderQueue(&pListViewInfo,pListViewInfo.hEvent);
	}
}

LPITEMIDLIST CShellBrowser::QueryItemRelativeIdl(int iItem)
{
	LVITEM lvItem;
	BOOL bRet;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bRet = ListView_GetItem(m_hListView,&lvItem);

	if(bRet)
		return ILClone((ITEMIDLIST *)m_pExtraItemInfo[(int)lvItem.lParam].pridl);

	return NULL;
}

BOOL CShellBrowser::CanCreate(void)
{
	LPITEMIDLIST	pidl = NULL;
	HRESULT			hr;
	BOOL			bCanCreate = FALSE;

	hr = SHGetFolderLocation(NULL,CSIDL_DESKTOP,NULL,0,&pidl);

	if(SUCCEEDED(hr))
	{
		bCanCreate = !m_bVirtualFolder || CompareIdls(m_pidlDirectory,pidl);

		CoTaskMemFree(pidl);
	}

	return bCanCreate;
}

void CShellBrowser::SetDirMonitorId(int iDirMonitorId)
{
	m_iDirMonitorId = iDirMonitorId;
}

int CShellBrowser::GetDirMonitorId(void)
{
	return m_iDirMonitorId;
}

HRESULT CShellBrowser::RetrieveItemInfoTip(int iItem,TCHAR *szInfoTip,size_t cchMax)
{
	LVITEM	lvItem;
	BOOL	bItem;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bItem = ListView_GetItem(m_hListView,&lvItem);

	if(bItem)
	{
		return GetFileInfoTip(m_hOwner,m_pidlDirectory,
			const_cast<LPCITEMIDLIST *>(&m_pExtraItemInfo[(int)lvItem.lParam].pridl),
			szInfoTip,(UINT)cchMax);
	}
	else
	{
		return E_FAIL;
	}
}

int CShellBrowser::GenerateUniqueItemId(void)
{
	BOOL	bFound = FALSE;
	int		i = 0;

	/* Cache the last position and start searching
	from there next time. If no free spot is found,
	search from 0 up to the cached spot. */

	for(i = m_iCachedPosition;i < m_iCurrentAllocation;i++)
	{
		if(m_pItemMap[i] == 0)
		{
			m_pItemMap[i] = 1;
			bFound = TRUE;
			break;
		}
	}

	if(!bFound)
	{
		for(i = 0;i < m_iCachedPosition;i++)
		{
			if(m_pItemMap[i] == 0)
			{
				m_pItemMap[i] = 1;
				bFound = TRUE;
				break;
			}
		}
	}

	if(bFound)
	{
		m_iCachedPosition = i;
		return i;
	}
	else
	{
		m_iCachedPosition = 0;
		return -1;
	}
}

void CShellBrowser::PositionDroppedItems(void)
{
	std::list<DroppedFile_t>::iterator	itr;
	BOOL bDropItemSet = FALSE;
	int	iItem;

	/* LVNI_TOLEFT and LVNI_TORIGHT cause exceptions
	in details view. */
	if(m_ViewMode == VM_DETAILS)
	{
		m_DroppedFileNameList.clear();
		return;
	}

	if(!m_DroppedFileNameList.empty())
	{
		/* The auto arrange style must be off for the items
		to be moved. Therefore, if the style is on, turn it
		off, move the items, and the turn it back on. */
		if(m_bAutoArrange)
			NListView::SetAutoArrange(m_hListView,FALSE);

		for(itr = m_DroppedFileNameList.begin();itr != m_DroppedFileNameList.end();)
		{
			iItem = LocateFileItemIndex(itr->szFileName);

			if(iItem != -1)
			{
				if(!bDropItemSet)
					m_iDropped = iItem;

				if(m_bAutoArrange)
				{
					/* TODO: Merge this code with RepositionLocalFiles(). */
					LVFINDINFO lvfi;
					LVHITTESTINFO lvhti;
					RECT rcItem;
					POINT ptOrigin;
					POINT pt;
					POINT ptNext;
					BOOL bRowEnd = FALSE;
					BOOL bRowStart = FALSE;
					int iNext;
					int iHitItem;
					int nItems;

					pt = itr->DropPoint;

					ListView_GetOrigin(m_hListView,&ptOrigin);
					pt.x -= ptOrigin.x;
					pt.y -= ptOrigin.y;

					lvhti.pt = pt;
					iHitItem = ListView_HitTest(m_hListView,&lvhti);

					/* Based on NListView::HandleInsertionMark() code. */
					if(iHitItem != -1 && lvhti.flags & LVHT_ONITEM)
					{
						ListView_GetItemRect(m_hListView,lvhti.iItem,&rcItem,LVIR_BOUNDS);

						if((pt.x - rcItem.left) >
							((rcItem.right - rcItem.left)/2))
						{
							iNext = iHitItem;
						}
						else
						{
							/* Can just insert the item _after_ the item to the
							left, unless this is the start of a row. */
							iNext = ListView_GetNextItem(m_hListView,iHitItem,LVNI_TOLEFT);

							if(iNext == -1)
								iNext = iHitItem;

							bRowStart = (ListView_GetNextItem(m_hListView,iNext,LVNI_TOLEFT) == -1);
						}
					}
					else
					{
						lvfi.flags			= LVFI_NEARESTXY;
						lvfi.pt				= pt;
						lvfi.vkDirection	= VK_UP;
						iNext = ListView_FindItem(m_hListView,-1,&lvfi);

						if(iNext == -1)
						{
							lvfi.flags			= LVFI_NEARESTXY;
							lvfi.pt				= pt;
							lvfi.vkDirection	= VK_LEFT;
							iNext = ListView_FindItem(m_hListView,-1,&lvfi);
						}

						ListView_GetItemRect(m_hListView,iNext,&rcItem,LVIR_BOUNDS);

						if(pt.x > rcItem.left +
							((rcItem.right - rcItem.left)/2))
						{
							if(pt.y > rcItem.bottom)
							{
								int iBelow;

								iBelow = ListView_GetNextItem(m_hListView,iNext,LVNI_BELOW);

								if(iBelow != -1)
									iNext = iBelow;
							}

							bRowEnd = TRUE;
						}

						nItems = ListView_GetItemCount(m_hListView);

						ListView_GetItemRect(m_hListView,nItems - 1,&rcItem,LVIR_BOUNDS);

						if((pt.x > rcItem.left + ((rcItem.right - rcItem.left)/2)) &&
							pt.x < rcItem.right + ((rcItem.right - rcItem.left)/2) + 2 &&
							pt.y > rcItem.top)
						{
							iNext = nItems - 1;

							bRowEnd = TRUE;
						}

						if(!bRowEnd)
						{
							int iLeft;

							iLeft = ListView_GetNextItem(m_hListView,iNext,LVNI_TOLEFT);

							if(iLeft != -1)
								iNext = iLeft;
							else
								bRowStart = TRUE;
						}
					}

					ListView_GetItemPosition(m_hListView,iNext,&ptNext);

					/* Offset by 1 pixel in the x-direction. This ensures that
					the dropped item will always be placed AFTER iNext. */
					if(bRowStart)
					{
						/* If at the start of a row, simply place at x = 0
						so that dropped item will be placed before first
						item... */
						ListView_SetItemPosition32(m_hListView,
							iItem,0,ptNext.y);
					}
					else
					{
						ListView_SetItemPosition32(m_hListView,
							iItem,ptNext.x + 1,ptNext.y);
					}
				}
				else
				{
					ListView_SetItemPosition32(m_hListView,iItem,itr->DropPoint.x,itr->DropPoint.y);
				}

				NListView::SelectItem(m_hListView,iItem,TRUE);
				NListView::FocusItem(m_hListView,iItem,TRUE);

				itr = m_DroppedFileNameList.erase(itr);
			}
			else
			{
				++itr;
			}
		}

		if(m_bAutoArrange)
			NListView::SetAutoArrange(m_hListView,TRUE);
	}
}

int CShellBrowser::DetermineItemSortedPosition(LPARAM lParam)
{
	LVITEM	lvItem;
	BOOL	bItem;
	int		res = 1;
	int		nItems = 0;
	int		i = 0;

	nItems = ListView_GetItemCount(m_hListView);

	while(res > 0 && i < nItems)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		bItem = ListView_GetItem(m_hListView,&lvItem);

		if(bItem)
			res = SortItems(lParam,lvItem.lParam);
		else
			res = 0;

		i++;
	}

	/* The item will always be inserted BEFORE
	the item at position i that we specify here.
	For example, specifying 0, will place the item
	at 0 (and push 0 to 1), specifying 1 will place
	the item at 1 (and push 1 to 2).
	Therefore, to place in the last position, need
	to place AFTER last item. */
	if((i - 1) == nItems - 1 && res > 0)
	{
		i++;
	}

	return i - 1;
}

int CShellBrowser::SortItems(LPARAM lParam1,LPARAM lParam2)
{
	int iSort=DetermineRelativeItemPositions(lParam1,lParam2);

	if (!iSort)
	{
		iSort=StrCmpLogicalW(m_pExtraItemInfo[lParam1].szDisplayName,
							 m_pExtraItemInfo[lParam2].szDisplayName);
	}

	return iSort;
}

int CShellBrowser::DetermineRelativeItemPositions(LPARAM lParam1,LPARAM lParam2)
{
	switch(m_SortMode)
	{
	case FSM_NAME:
		return SortByNameStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_TYPE:
		return SortByTypeStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_SIZE:
		return SortBySizeStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_DATEMODIFIED:
		return SortByDateModifiedStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_TOTALSIZE:
		return SortByTotalSizeStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_FREESPACE:
		return SortByFreeSpaceStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_SHORTNAME:
		return SortByShortNameStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_OWNER:
		return SortByOwnerStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_VIRTUALTYPE:
		return SortByVirtualTypeStub(lParam1,lParam2,(LPARAM)this);
		break;

	case FSM_ATTRIBUTES:
	case FSM_FILESYSTEM:
	case FSM_VIRTUALCOMMENTS:
	case FSM_PRINTERCOMMENTS:
	case FSM_PRINTERLOCATION:
	case FSM_PRINTERSTATUS:
	case FSM_NUMPRINTERDOCUMENTS:
	case FSM_NETWORKADAPTER_STATUS:
		break;
	}

	return 0;
}

BOOL CShellBrowser::IsFileReal(int iItem)
{
	LVITEM	lvItem;
	lvItem.mask	   =LVIF_PARAM;
	lvItem.iItem   =iItem;
	lvItem.iSubItem=0;

	if (ListView_GetItem(m_hListView,&lvItem))
		return m_pExtraItemInfo[(int)lvItem.lParam].bReal;

	return FALSE;
}

BOOL CShellBrowser::GhostItem(int iItem)
{
	return GhostItemInternal(iItem,TRUE);
}

BOOL CShellBrowser::DeghostItem(int iItem)
{
	return GhostItemInternal(iItem,FALSE);
}

BOOL CShellBrowser::GhostItemInternal(int iItem,BOOL bGhost)
{
	LVITEM	lvItem;
	BOOL	bRet;

	lvItem.mask		= LVIF_PARAM;
	lvItem.iItem	= iItem;
	lvItem.iSubItem	= 0;
	bRet = ListView_GetItem(m_hListView,&lvItem);

	if(bRet)
	{
		/* If the file is hidden, prevent changes to its visibility state (i.e.
		hidden items will ALWAYS be ghosted). */
		if(m_pwfdFiles[(int)lvItem.lParam].dwFileAttributes & FILE_ATTRIBUTE_HIDDEN)
			return FALSE;

		if(bGhost)
		{
			ListView_SetItemState(m_hListView,iItem,LVIS_CUT,LVIS_CUT);
		}
		else
		{
			ListView_SetItemState(m_hListView,iItem,0,LVIS_CUT);
		}
	}

	return TRUE;
}

void CShellBrowser::RemoveFilteredItems(void)
{
	LVITEM			lvItem;
	int				nItems;
	int				i = 0;

	if(!m_bApplyFilter)
		return;

	nItems = ListView_GetItemCount(m_hListView);

	for(i = nItems - 1;i >= 0;i--)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		ListView_GetItem(m_hListView,&lvItem);

		if(IsFilenameFiltered(m_pExtraItemInfo[(int)lvItem.lParam].szDisplayName))
		{
			RemoveFilteredItem(i,(int)lvItem.lParam);
		}
	}

	SendMessage(m_hOwner,WM_USER_UPDATEWINDOWS,0,0);
}

void CShellBrowser::RemoveFilteredItem(int iItem,int iItemInternal)
{
	ULARGE_INTEGER	ulFileSize;

	if(ListView_GetItemState(m_hListView,iItem,LVIS_SELECTED)
		== LVIS_SELECTED)
	{
		ulFileSize.LowPart = m_pwfdFiles[iItemInternal].nFileSizeLow;
		ulFileSize.HighPart = m_pwfdFiles[iItemInternal].nFileSizeHigh;

		m_ulFileSelectionSize.QuadPart -= ulFileSize.QuadPart;
	}

	/* Take the file size of the removed file away from the total
	directory size. */
	ulFileSize.LowPart = m_pwfdFiles[iItemInternal].nFileSizeLow;
	ulFileSize.HighPart = m_pwfdFiles[iItemInternal].nFileSizeHigh;

	m_ulTotalDirSize.QuadPart -= ulFileSize.QuadPart;

	/* Remove the item from the m_hListView. */
	ListView_DeleteItem(m_hListView,iItem);

	m_nTotalItems--;

	m_FilteredItemsList.push_back(iItemInternal);
}

int CShellBrowser::QueryNumItems(void)
{
	return m_nTotalItems;
}

int CShellBrowser::QueryNumSelectedFiles(void)
{
	return m_NumFilesSelected;
}

int CShellBrowser::QueryNumSelectedFolders(void)
{
	return m_NumFoldersSelected;
}

int CShellBrowser::QueryNumSelected(void)
{
	return m_NumFilesSelected + m_NumFoldersSelected;
}

ULARGE_INTEGER CShellBrowser::QuerySelectionSize()
{
	return m_ulFileSelectionSize;
}

void CShellBrowser::DetermineFolderVirtual(LPITEMIDLIST pidlDirectory)
{
	TCHAR szParsingPath[MAX_PATH];
	m_bVirtualFolder=!SHGetPathFromIDList(pidlDirectory,szParsingPath);
}

void CShellBrowser::SetFilterPattern(TCHAR *szFilterPattern)
{
	StringCchCopy(m_szFilterPattern,SIZEOF_ARRAY(m_szFilterPattern),szFilterPattern);

	if (m_bFilterUseRegex)
	{
		try
		{
			if (m_bFilterCaseSensitive)
				m_rxFilterPattern.assign(szFilterPattern);
			else
				m_rxFilterPattern.assign(szFilterPattern,std::regex_constants::icase);
		}
		catch (...)
		{
		}
	}
}

void CShellBrowser::GetFilterPattern(TCHAR *szFilterPattern,int cchMax)
{
	StringCchCopy(szFilterPattern,cchMax,m_szFilterPattern);
}

void CShellBrowser::ApplyFilter(BOOL bFilterStatus)
{
	m_bApplyFilter = bFilterStatus;
	UpdateFiltering();
}

BOOL CShellBrowser::GetFilterStatus(void)
{
	return m_bApplyFilter;
}

void CShellBrowser::UpdateFiltering(void)
{
	UnfilterAllItems();

	if(m_bApplyFilter)
	{
		RemoveFilteredItems();

		SendMessage(m_hOwner,WM_USER_FILTERINGAPPLIED,m_ID,TRUE);
	}
	else
	{
		if(m_nTotalItems == 0)
			SendMessage(m_hOwner,WM_USER_FOLDEREMPTY,m_ID,TRUE);
		else
			SendMessage(m_hOwner,WM_USER_FILTERINGAPPLIED,m_ID,FALSE);
	}
}

void CShellBrowser::UnfilterAllItems(void)
{
	std::list<int>::iterator	itr;
	AwaitingAdd_t		AwaitingAdd;

	for(itr = m_FilteredItemsList.begin();itr != m_FilteredItemsList.end();itr++)
	{
		int iSorted = DetermineItemSortedPosition(*itr);

		AwaitingAdd.iItem			= iSorted;
		AwaitingAdd.bPosition		= TRUE;
		AwaitingAdd.iAfter			= iSorted - 1;
		AwaitingAdd.iItemInternal	= *itr;

		m_AwaitingAddList.push_back(AwaitingAdd);
	}

	m_FilteredItemsList.clear();
	InsertAwaitingItems();
	SendMessage(m_hOwner,WM_USER_UPDATEWINDOWS,0,0);
}

void CShellBrowser::VerifySortMode(void)
{
	std::list<Column_t> *pActiveColumnList=GetCurrentColumnsList();

	bool bValid=false;
	for each (Column_t column in *pActiveColumnList)
	{
		if (column.bChecked && m_SortMode==column.id)
		{
			bValid=true;
			break;
		}
	}

	if (!bValid)
		m_SortMode=FSM_NAME;

}

BOOL CShellBrowser::ToggleSortAscending(void)
{
	m_bSortAscending = !m_bSortAscending;
	return m_bSortAscending;
}

BOOL CShellBrowser::ToggleAutoArrange(void)
{
	m_bAutoArrange = !m_bAutoArrange;
	NListView::SetAutoArrange(m_hListView,m_bAutoArrange);
	return m_bAutoArrange;
}

void CShellBrowser::ResetFolderMemoryAllocations(void)
{
	HIMAGELIST himl;
	HIMAGELIST himlOld;
	int nItems;
	int i = 0;

	for(i = 0;i < m_iCurrentAllocation;i++)
	{
		if(m_pItemMap[i] == 1)
		{
			CoTaskMemFree(m_pExtraItemInfo[i].pridl);
		}
	}

	/* If we're in thumbnails view, destroy the current
	imagelist, and create a new one. */
	if(m_ViewMode == VM_THUMBNAILS)
	{
		EnterCriticalSection(&g_csThumbnails);

		himlOld = ListView_GetImageList(m_hListView,LVSIL_NORMAL);

		nItems = ListView_GetItemCount(m_hListView);

		/* Create and set the new imagelist. */
		himl = ImageList_Create(THUMBNAIL_ITEM_WIDTH,THUMBNAIL_ITEM_HEIGHT,
			ILC_COLOR32,nItems,nItems + 100);
		ListView_SetImageList(m_hListView,himl,LVSIL_NORMAL);

		ImageList_Destroy(himlOld);

		LeaveCriticalSection(&g_csThumbnails);
	}

	EnterCriticalSection(&m_csDirectoryAltered);
	m_AlteredList.clear();
	LeaveCriticalSection(&m_csDirectoryAltered);

	m_iCurrentAllocation = DEFAULT_MEM_ALLOC;

	m_pwfdFiles = (WIN32_FIND_DATA *)realloc(m_pwfdFiles,
		m_iCurrentAllocation * (sizeof(WIN32_FIND_DATA)));

	m_pExtraItemInfo = (CItemObject *)realloc(m_pExtraItemInfo,
		m_iCurrentAllocation * sizeof(CItemObject));

	m_pItemMap = (int *)realloc(m_pItemMap,m_iCurrentAllocation * sizeof(int));

	InitializeItemMap(0,m_iCurrentAllocation);

	CoTaskMemFree(m_pidlDirectory);

	m_FilteredItemsList.clear();
	m_AwaitingAddList.clear();
}

BOOL CShellBrowser::QueryDragging(void)
{
	return m_bPerformingDrag;
}

void CShellBrowser::SetTerminationStatus(void)
{
	EmptyIconFinderQueue();
	EmptyThumbnailsQueue();
	EmptyColumnQueue();
	EmptyFolderQueue();
	m_bNotifiedOfTermination=true;
}

void CShellBrowser::QueryCurrentSortModes(std::list<int> *pSortModes)
{
	for (auto itr=m_pActiveColumnList->begin(); itr!=m_pActiveColumnList->end(); itr++)
	{
		if (itr->bChecked)
			pSortModes->push_back(itr->id);
	}
}

void CShellBrowser::ExportCurrentColumns(std::list<Column_t> &Columns)
{
	int iColumn = 0;
	for (auto itr=m_pActiveColumnList->begin(); itr!=m_pActiveColumnList->end(); itr++)
	{
		if(m_ViewMode == VM_DETAILS && itr->bChecked)
		{
			itr->iWidth = ListView_GetColumnWidth(m_hListView,iColumn);
			iColumn++;
		}
	}

	Columns=*m_pActiveColumnList;
}

void CShellBrowser::ImportColumns(const std::list<Column_t> &Columns,const bool bColumnsSwapped)
{
	int iColumn=0;
	bool bResortFolder=false;
	for each (Column_t column in Columns)
	{
		/* Check if this column represents the current sorting mode. If it does, 
		and it is been removed, set the sort mode back to the first checked column. */
		if (!column.bChecked && column.id==m_SortMode)
			bResortFolder=true;

		Column_t *pac=GetColumnFromId(*m_pActiveColumnList,column.id);
		if (column.bChecked)
		{
			if (m_ViewMode==VM_DETAILS)
			{
				if (pac && !pac->bChecked)
				{
					InsertColumn(column.id,iColumn,column.iWidth);

					for (int i=0; i<m_nTotalItems; i++)
					{
						SetColumnData(column.id,i,iColumn);
					}
				}
			}

			iColumn++;
		}
		else
		{
			if (pac && pac->bChecked)
				ListView_DeleteColumn(m_hListView,iColumn);
		}
	}

	*m_pActiveColumnList=Columns;

	// The folder will need to be resorted if the sorting column was removed
	if (bResortFolder)
	{
		// Find the first checked column
		for each (Column_t column in *m_pActiveColumnList)
		{
			if (column.bChecked)
			{
				m_SortMode=column.id;
				break;
			}
		}
		SortFolder(m_SortMode);
	}

	m_bColumnsPlaced=false;
}


void CShellBrowser::QueueRename(LPCITEMIDLIST pidlItem)
{
	TCHAR szItem[MAX_PATH];
	LPITEMIDLIST pidlComplete = NULL;
	LVITEM lvItem;
	BOOL bItemFound = FALSE;
	int nItems;
	int i = 0;

	GetDisplayName(pidlItem,szItem,SHGDN_INFOLDER);

	nItems = ListView_GetItemCount(m_hListView);

	for(i = 0;i < nItems;i++)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		ListView_GetItem(m_hListView,&lvItem);

		pidlComplete = ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lvItem.lParam].pridl);

		if(CompareIdls(pidlItem,pidlComplete))
		{
			CoTaskMemFree(pidlComplete);

			bItemFound = TRUE;

			ListView_EditLabel(m_hListView,i);
			break;
		}

		CoTaskMemFree(pidlComplete);
	}

	if(!bItemFound)
	{
		m_bNewItemCreated = TRUE;
		m_pidlNewItem = ILClone(pidlItem);
	}
}

void CShellBrowser::SelectItems(const std::list<std::wstring> &PastedFileList)
{
	int i = 0;

	m_FileSelectionList.clear();

	for each(auto PastedFile in PastedFileList)
	{
		int iIndex = LocateFileItemIndex(PastedFile.c_str());

		if(iIndex != -1)
		{
			NListView::SelectItem(m_hListView,iIndex,TRUE);

			if(i == 0)
			{
				/* Focus on the first item, and ensure it is visible. */
				NListView::FocusItem(m_hListView,iIndex,TRUE);
				ListView_EnsureVisible(m_hListView,iIndex,FALSE);

				i++;
			}
		}
		else
		{
			m_FileSelectionList.push_back(PastedFile);
		}
	}
}

/* Refreshes all icons in the current
window. This may be needed when a file
association changes, for example. */
void CShellBrowser::RefreshAllIcons(void)
{
	LVITEM lvItem;
	int i = 0;

	for(i = 0;i < m_nTotalItems;i++)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		ListView_GetItem(m_hListView,&lvItem);

		/* BUG: If any items' index changes
		while the icons are been updated, it
		may not be updated. Need to loop through
		all active items (in internal structure,
		find in listview, and update). */
		AddToIconFinderQueue(&lvItem);
	}
}

void CShellBrowser::OnDeviceChange(WPARAM wParam,LPARAM lParam)
{
	if (CompareVirtualFolders(m_CurDir,CSIDL_DRIVES))
	{
		switch(wParam)
		{
			// Device has being added/inserted. Update the drives toolbar as necessary
			case DBT_DEVICEARRIVAL:
				{
					DEV_BROADCAST_HDR *dbh=(DEV_BROADCAST_HDR*)lParam;
					if (dbh->dbch_devicetype==DBT_DEVTYP_VOLUME)
					{
						DEV_BROADCAST_VOLUME *pdbv=(DEV_BROADCAST_VOLUME*)dbh;

						TCHAR chDrive, szDrive[4];
						int iBitIndex=-1;
						chDrive=GetFirstDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
						while (iBitIndex!=-1)
						{
							StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:\\"),chDrive);

							if(pdbv->dbcv_flags & DBTF_MEDIA)
							{	// Media changed (es. new CD)
								UpdateDriveIcon(szDrive);
							}
							else
							{	// Drive inserted
								OnFileActionAdded(szDrive);
							}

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

						TCHAR chDrive, szDrive[4];
						int iBitIndex=-1;
						chDrive=GetFirstDriveNameFromMask(pdbv->dbcv_unitmask,iBitIndex);
						while (iBitIndex!=-1)
						{
							StringCchPrintf(szDrive,SIZEOF_ARRAY(szDrive),_T("%c:\\"),chDrive);

							if(pdbv->dbcv_flags & DBTF_MEDIA)
							{	// Media changed (es. new CD)
								UpdateDriveIcon(szDrive);
							}
							else
							{	// Drive removed
								RemoveDrive(szDrive);
							}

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
	LPITEMIDLIST			pidlDrive = NULL;
	LPITEMIDLIST			pidlItem = NULL;
	LVITEM					lvItem;
	SHFILEINFO				shfi;
	TCHAR					szDisplayName[MAX_PATH];
	HRESULT					hr;
	int						iItem = -1;
	int						iItemInternal = -1;
	int						i = 0;

	/* Look for the item using its display name, NOT
	its drive letter/name. */
	GetDisplayName(szDrive,szDisplayName,SHGDN_INFOLDER);

	hr = GetIdlFromParsingName(szDrive,&pidlDrive);

	if(SUCCEEDED(hr))
	{
		for(i = 0;i < m_nTotalItems;i++)
		{
			lvItem.mask		= LVIF_PARAM;
			lvItem.iItem	= i;
			lvItem.iSubItem	= 0;
			ListView_GetItem(m_hListView,&lvItem);

			pidlItem = ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lvItem.lParam].pridl);

			if(CompareIdls(pidlDrive,pidlItem))
			{
				iItem = i;
				iItemInternal = (int)lvItem.lParam;

				CoTaskMemFree(pidlItem);

				break;
			}

			CoTaskMemFree(pidlItem);
		}

		CoTaskMemFree(pidlDrive);
	}

	if(iItem != -1)
	{
		SHGetFileInfo(szDrive,0,&shfi,sizeof(shfi),SHGFI_SYSICONINDEX);

		StringCchCopy(m_pExtraItemInfo[iItemInternal].szDisplayName,
			SIZEOF_ARRAY(m_pExtraItemInfo[iItemInternal].szDisplayName),
			szDisplayName);

		/* Update the drives icon and display name. */
		lvItem.mask		= LVIF_TEXT|LVIF_IMAGE;
		lvItem.iImage	= shfi.iIcon;
		lvItem.iItem	= iItem;
		lvItem.iSubItem	= 0;
		lvItem.pszText	= m_pExtraItemInfo[iItemInternal].szDisplayName;
		ListView_SetItem(m_hListView,&lvItem);
	}
}

void CShellBrowser::RemoveDrive(TCHAR *szDrive)
{
	LVITEM lvItem;
	int iItemInternal = -1;
	int i = 0;

	for(i = 0;i < m_nTotalItems;i++)
	{
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= i;
		lvItem.iSubItem	= 0;
		ListView_GetItem(m_hListView,&lvItem);

		if(m_pExtraItemInfo[(int)lvItem.lParam].bDrive)
		{
			if(lstrcmp(szDrive,m_pExtraItemInfo[(int)lvItem.lParam].szDrive) == 0)
			{
				iItemInternal = (int)lvItem.lParam;
				break;
			}
		}
	}

	if(iItemInternal != -1)
		RemoveItem(iItemInternal);
}

int CShellBrowser::GetFolderIndex(void)
{
	return m_iUniqueFolderIndex;
}

std::list<Column_t>* CShellBrowser::GetCurrentColumnsList()
{
	if (CompareVirtualFolders(m_CurDir,CSIDL_DRIVES))
		return &m_MyComputerColumnList;
	else if (CompareVirtualFolders(m_CurDir,CSIDL_CONTROLS))
		return &m_ControlPanelColumnList;
	else if (CompareVirtualFolders(m_CurDir,CSIDL_CONNECTIONS))
		return &m_NetworkConnectionsColumnList;
	else if (CompareVirtualFolders(m_CurDir,CSIDL_NETWORK))
		return &m_MyNetworkPlacesColumnList;
	else if (CompareVirtualFolders(m_CurDir,CSIDL_PRINTERS))
		return &m_PrintersColumnList;
	else 
		return &m_RealFolderColumnList;
}
