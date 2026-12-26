#ifndef TREEVIEW_INCLUDED
#define TREEVIEW_INCLUDED

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "../Helper/DirectoryMonitor.h"
#include "../Helper/DropHandler.h"
#include "../Storage/Storage.h"

#define WM_USER_TREEVIEW_GAINEDFOCUS	WM_APP+72
#define WM_USER_TREEVIEW_DROPPED		WM_APP+73
#define WM_USER_TREEVIEW_ENUMDONE	WM_APP+74

/* Timer that retries the insertion of finished listings (other timers of the tree are for directory changes). */
#define TV_ENUM_TIMER_ID			0x5400

struct TVEnumItem_t
{
	LPITEMIDLIST	pidlRelative;	// NULL for a folder of a device driver
	std::wstring	strName;
};

/* What a listing of the folders under a node shares between its thread and the tree. The items belong to the thread until lDone is
set. The removed lists are only used by the main thread. */
struct TVEnumState_t
{
	TVEnumState_t();
	~TVEnumState_t();

	volatile LONG				lCancelled;
	volatile LONG				lDone;
	bool						bEnumerated;
	HANDLE						hDoneEvent;
	HWND						hTreeView;
	LPITEMIDLIST				pidlFolder;
	std::vector<TVEnumItem_t>	items;
	std::vector<LPITEMIDLIST>	removedPidls;
	std::vector<std::wstring>	removedPaths;

	/* Set when the folder is listed by a device driver, in place of pidlFolder. The DLL is held on to for as long as the
	provider is. */
	NStorage::IStorageProvider	*pProvider;
	HMODULE						hModule;
	std::wstring				strDevicePath;
};

class CMyTreeView : public IDropTarget, public IDropSource
{
public:

	/* IUnknown methods. */
	HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
	ULONG __stdcall		AddRef();
	ULONG __stdcall		Release();

	CMyTreeView(HWND hTreeView,HWND hParent,CDirectoryMonitor *pDirMon,HANDLE hIconsThread);
	~CMyTreeView();
	static void	 DirectoryAlteredCallback(TCHAR *szFileName,DWORD dwAction,void *pData);

	// User functions
	LRESULT CALLBACK TreeViewProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam);
	DWORD WINAPI	Thread_SubFolders(LPVOID pParam);
	int						SortRootChildren(LPARAM lParam1,LPARAM lParam2);
	void					AddDirectory(HTREEITEM hParent,LPITEMIDLIST pidlDirectory);
	LPITEMIDLIST	BuildPath(HTREEITEM hTreeItem);
	void					EraseItems(HTREEITEM hParent);
	TVHITTESTINFO	GetHitItem();
	HTREEITEM			LocateOldItem(IN TCHAR *szFullFileName);
	HTREEITEM			LocateItem(const TCHAR *szParsingPath);
	HTREEITEM			LocateItem(LPITEMIDLIST pidlDirectory,BOOL bOnlyLocateVisibleItem);
	HTREEITEM			LocateItemByPath(TCHAR *szItemPath);
	HTREEITEM			LocateTVRootSubchild(TCHAR *szFullFileName);
	void					MonitorDrive(TCHAR *szDrive);
	void					RefreshAllIcons();
	void					RefreshNode(HTREEITEM hItem);
	void					RefreshTree();

	/* Updates for items that have no file system path (for example inside a phone). No directory monitor reports changes to
	these, so the caller reports them. They work from PIDLs, and change the tree in the same way that the directory monitor does
	for a folder on disk. */
	void					AddItemByPidl(LPITEMIDLIST pidlComplete);
	void					RemoveItemByPidl(LPITEMIDLIST pidlComplete);
	void					RenameItemByPidl(LPITEMIDLIST pidlOld,LPITEMIDLIST pidlNew);
	void					RefreshItemByPidl(LPITEMIDLIST pidl);
	void					SynchronizeItemByPidl(LPITEMIDLIST pidl);

	/* The phones of a device driver. Their nodes have no pidl, so BuildPath() returns NULL for them. */
	void					SetDeviceProvider(NStorage::IStorageProvider *pProvider);
	void					RefreshDevices();
	bool					GetDevicePath(HTREEITEM hItem,std::wstring &strPath) const;
	HTREEITEM			LocateDeviceFolder(const std::wstring &strPath);

	/* A device is shown under This PC and under the Desktop node. These make the tree follow the one that the user is working in. */
	bool					IsSelectionInDeviceAlias();
	HTREEITEM			LocateItemForSelection(LPITEMIDLIST pidlDirectory,BOOL bOnlyLocateVisibleItem);
	void					SelectItemRelativePos(const int iPosition);
	void					ToggleNode(HTREEITEM hItem);

	// Drag and Drop
	HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragLeave();
	HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	GiveFeedback(DWORD dwEffect);
	HRESULT _stdcall	QueryContinueDrag(BOOL fEscapePressed,DWORD gfrKeyState);

	// Inline public functions
	inline HTREEITEM GetRoot() const;
	inline void	RefreshSelectedNode();
	inline void	ToggleSelectedNode();


	// --- Public members ---
	int					m_iProcessing;
	HTREEITEM		m_hDragOverItem;
	BOOL				m_bDragging;


private:

	/* Message handlers. */
	LRESULT CALLBACK	OnNotify(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	LRESULT						OnSetCursor();

	void							AddRoot();
	void							AddItem(TCHAR *szFullFileName);
	void							AddItemInternal(HTREEITEM hParent,TCHAR *szFullFileName);
	LRESULT CALLBACK	OnDeviceChange(WPARAM wParam,LPARAM lParam);
	void							OnGetDisplayInfo(LPARAM lParam);
	void							RenameItem(HTREEITEM hItem,TCHAR *szFullFileName);
	void							SortChildren(HTREEITEM hParent);
	void							UpdateChildren(HTREEITEM hParent,LPITEMIDLIST pidlParent);
	LPITEMIDLIST			UpdateItemInfo(LPITEMIDLIST pidlParent,int iItemId);
	void							UpdateParent(HTREEITEM hParent);

	/* Directory modification. */
	void			DirectoryAltered();
	void			DirectoryAlteredAddFile(TCHAR *szFullFileName);
	void			DirectoryAlteredRemoveFile(TCHAR *szFullFileName);
	void			DirectoryAlteredRenameFile(TCHAR *szFullFileName);
	void			DirectoryModified(DWORD dwAction,TCHAR *szFullFileName);

	/* Icons. */
	void			AddToIconFinderQueue(TVITEM *plvItem);
	void			EmptyIconFinderQueue();

	/* Item id's. */
	int				GenerateUniqueItemId();

	/* Drag and drop. */
	HRESULT		InitializeDragDropHelpers();
	void			RestoreState();
	DWORD			GetCurrentDragEffect(DWORD grfKeyState,DWORD dwCurrentEffect,POINTL *ptl);
	BOOL			CheckItemLocations(IDataObject *pDataObject,HTREEITEM hItem,int iDroppedItem);
	HRESULT		OnBeginDrag(int iItemId,DragTypes_t DragType);

	/* Icon refresh. */
	void			RefreshAllIconsInternal(HTREEITEM hFirstSibling);

	HTREEITEM	LocateExistingItem(TCHAR *szParsingPath);
	HTREEITEM	LocateExistingItem(LPITEMIDLIST pidlDirectory);
	void			MonitorAllDrives();

	/* A device (for example a phone) is a folder of This PC that has no file system path. It is shown directly under the Desktop node
	as well. That entry (an alias) has the same pidl as the device under This PC, and is a second way to reach it. The locating
	functions only ever find the nodes under This PC, unless they are told to look inside a given alias. */
	int				SynchronizeDesktopDevices(HTREEITEM hDesktop);
	bool			IsDeviceAliasItem(HTREEITEM hItem);
	HTREEITEM	FindSelectedDeviceAlias();
	HTREEITEM	FindDeviceAlias(LPITEMIDLIST pidl);
	HTREEITEM	LocateItemInSubtree(HTREEITEM hSubtreeRoot,LPITEMIDLIST pidlDirectory,BOOL bOnlyLocateVisibleItem);
	void			AddItemByPidlInternal(LPITEMIDLIST pidlComplete);
	void			RemoveItemByPidlInternal(LPITEMIDLIST pidlComplete);
	void			RenameItemByPidlInternal(LPITEMIDLIST pidlOld,LPITEMIDLIST pidlNew);
	void			RefreshItemByPidlInternal(LPITEMIDLIST pidl);
	void			SynchronizeItemByPidlInternal(LPITEMIDLIST pidl);

	/* Devices. */
	HTREEITEM	LocateDrivesItem();
	HTREEITEM	FindDeviceChild(HTREEITEM hParent,const std::wstring &strPath) const;
	HTREEITEM	InsertDeviceNode(HTREEITEM hParent,const std::wstring &strPath,const std::wstring &strName,int iIcon);
	void			SynchronizeDeviceNodes(HTREEITEM hParent,const std::vector<std::wstring> &Devices);

	/* Listing of folders on a worker thread. */
	void			StartListing(HTREEITEM hParent,const std::shared_ptr<TVEnumState_t> &pState,bool bListHere);
	void			InsertDeviceListing(HTREEITEM hParent,TVEnumState_t &State);
	void			InsertListing(HTREEITEM hParent,TVEnumState_t &State);
	bool			InsertFolderNode(HTREEITEM hParent,LPITEMIDLIST pidlComplete,LPCITEMIDLIST pidlRelative,const TCHAR *szName);
	void			StartSubFoldersThread(HTREEITEM hParent,LPITEMIDLIST pidlDirectory);
	void			OnListingDone();
	bool			IsListingPending(HTREEITEM hItem) const;
	void			CancelListing(HTREEITEM hItem);
	void			CancelAllListings();
	void			EnsurePendingChild(HTREEITEM hParent,LPITEMIDLIST pidlTarget);
	void			NoteRemovedItem(LPITEMIDLIST pidl);
	void			NoteRemovedPath(const TCHAR *szPath);
	bool			WasRemovedDuringListing(const TVEnumState_t &State,LPITEMIDLIST pidlComplete);

	// Inline private functions
	inline void RemoveItem(HTREEITEM hItem);


	/* ------ Internal state. ------ */
	typedef struct
	{
		TCHAR szFileName[MAX_PATH];
		DWORD dwAction;
	} AlteredFile_t;

	typedef struct
	{
		LPITEMIDLIST pidl;
		LPITEMIDLIST pridl;
	} ItemInfo_t;

	typedef struct
	{
		TCHAR szPath[MAX_PATH];
		CMyTreeView *pMyTreeView;
	} TVDirectoryAltered_t;

	typedef struct
	{
		TCHAR	szDrive[MAX_PATH];
		HANDLE	hDrive;
		int		iMonitorId;
	} DriveEvent_t;

	HWND				m_hTreeView;
	HWND				m_hParent;
	int					m_iRefCount;
	CDirectoryMonitor	*m_pDirMon;
	TCHAR				m_szOldName[MAX_PATH];

	/* Subfolder thread. */
	CRITICAL_SECTION	m_csSubFolders;

	/* Icon thread. */
	HANDLE				m_hThread;

	/* Item id's and info. */
	int					*m_uItemMap;
	ItemInfo_t			*m_pItemInfo;
	int					m_iCurrentItemAllocation;
	int					m_iFolderIcon;

	/* Drag and drop. */
	IDragSourceHelper	*m_pDragSourceHelper;
	IDropTargetHelper	*m_pDropTargetHelper;
	IDataObject			*m_pDataObject;
	BOOL				m_bDragCancelled;
	BOOL				m_bDragAllowed;
	BOOL				m_bDataAccept;
	DragTypes_t	m_DragType;
	POINT				m_DragStartPos;

	std::list<AlteredFile_t> m_AlteredList;
	std::list<AlteredFile_t> m_AlteredTrackingList;
	CRITICAL_SECTION m_cs;
	TCHAR	m_szAlteredOldFileName[MAX_PATH];
	LPITEMIDLIST m_oldPidl;
	std::map<HTREEITEM,std::shared_ptr<TVEnumState_t>> m_PendingListings;
	HTREEITEM m_hLocateScope;	// When not NULL, LocateExistingItem() only looks inside this node (an alias of a device)
	std::list<DriveEvent_t>	m_pDriveList;
	NStorage::IStorageProvider	*m_pDeviceProvider;	// NULL if no driver is in use
	std::map<int,std::wstring>	m_DevicePaths;	// The nodes of the driver, by item id
};


typedef struct
{
	HWND			hTreeView;
	HTREEITEM		hParent;
	LPITEMIDLIST	pidl;
	CMyTreeView		*pMyTreeView;
	IShellFolder	*pShellFolder;
} ThreadInfo_t;


// Map of all treeviews
extern std::unordered_map<HWND,CMyTreeView*> g_Trees;


// ----- Inline functions definition -----
inline HTREEITEM CMyTreeView::GetRoot() const
{
	return TreeView_GetRoot(m_hTreeView);
}

inline void CMyTreeView::RefreshSelectedNode(void)
{
	HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView);
	RefreshNode(hSelection);
}

inline void CMyTreeView::ToggleSelectedNode(void)
{
	HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView);
	ToggleNode(hSelection);
}

inline void CMyTreeView::RemoveItem(HTREEITEM hItem)
{
	EraseItems(hItem);
	TreeView_DeleteItem(m_hTreeView,hItem);
}


#endif