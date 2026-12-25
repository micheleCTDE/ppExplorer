#ifndef SHELLBROWSER_INCLUDED
#define SHELLBROWSER_INCLUDED

#include <list>
#include <memory>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>
#include "HistoryManager.h"
#include "../Storage/Location.h"
#include "../Storage/Storage.h"
#include "../Helper/Helper.h"
#include "../Helper/DropHandler.h"


#define WM_USER_UPDATEWINDOWS				(WM_APP+17)
#define WM_USER_FILESADDED					(WM_APP+51)
#define WM_USER_NEWITEMINSERTED			(WM_APP+200)
#define WM_USER_GETCOLUMNNAMEINDEX	(WM_APP+203)
#define WM_USER_DIRECTORYMODIFIED		(WM_APP+204)
#define WM_USER_SELECTINGITEMS			(WM_APP+205)
#define WM_USER_REFRESHTAB				(WM_APP+206)
#define WM_USER_PASTEDFILES				(WM_APP+207)
#define WM_USER_DEVICEDROPPED			(WM_APP+208)
/* Sent while a folder is being listed, to insert the items read so far. wParam is the id of the tab. */
#define WM_USER_ENUMBATCH					(WM_APP+209)

#define DEFAULT_MEM_ALLOC						 250
#define MEM_ALLOCATION_LEVEL_LOW		1000
#define MEM_ALLOCATION_LEVEL_MEDIUM	5000

/* Posted by a thumbnail thread. wParam is the tab, and lParam a ThumbnailResult_t, which the receiver owns. */
#define WM_USER_THUMBNAILREADY				(WM_APP+210)

#define THUMBNAIL_TYPE_ICON				0
#define THUMBNAIL_TYPE_EXTRACTED	1

/* {CCBA1097-DF3D-4d4f-AD2D-41EF5D79AEA6} */
DEFINE_GUID(IID_IShellBrowser, 
0xccba1097, 0xdf3d, 0x4d4f, 0xad, 0x2d, 0x41, 0xef, 0x5d, 0x79, 0xae, 0xa6);

/* {EA626B86-B1C3-4c0d-BE71-8369FDD8EFE0} */
DEFINE_GUID(IID_IShellFolder, 
0xea626b86, 0xb1c3, 0x4c0d, 0xbe, 0x71, 0x83, 0x69, 0xfd, 0xd8, 0xef, 0xe0);

struct Column_t
{
	int  id;
	int  iWidth;
	Column_t(int __id,int __iWidth) : id(__id), iWidth(__iWidth) {}
};

struct InitialSettings_t
{
	UINT SortMode;
	UINT ViewMode;
	UINT ThumbnailSize;
	bool bSortAscending;
	bool bApplyFilter;
	bool bFilterCaseSensitive;
	bool bFilterUseRegex;
	bool bFilterUseStarPattern;
	TCHAR	szFilterPattern[512];

	// Initial columns
	std::list<Column_t>	RealFolderColumnList;
	std::list<Column_t>	MyComputerColumnList;
	std::list<Column_t>	PrintersColumnList;
	std::list<Column_t>	OthersColumnList;
};

enum VIEW_MODES
{
	VM_DETAILS				=1,
	VM_THUMBNAILS			=2
};

enum ColumnsNames
{
	CM_NAME									=1,
	CM_SIZE									=2,
	CM_TYPE									=3,
	CM_DATEMODIFIED					=4,
	CM_ATTRIBUTES						=5,
	CM_TOTALSIZE						=8,
	CM_FREESPACE						=9,
	CM_NUMPRINTERDOCUMENTS	=13,
	CM_PRINTERSTATUS				=14
};

struct DroppedFile_t
{
	TCHAR szFileName[MAX_PATH];
	POINT DropPoint;
};

struct AlteredFile_t
{
	TCHAR	szFileName[MAX_PATH];
	DWORD	dwAction;
	int		iFolderIndex;
};

struct AwaitingAdd_t
{
	int		iItem;
	int		iItemInternal;
	BOOL	bPosition;
	int		iAfter;
};

struct ColumnQueueEntry_t
{
	int iItemInternal;	// Stable item id (the list view item's lParam)
	int iRowHint;		// Row when the entry was queued. Only a hint: it is checked before use.
};

struct DraggedFile_t
{
	TCHAR szFileName[MAX_PATH];
};


struct CItemObject
{
	LPITEMIDLIST pridl;
	TCHAR szDisplayName[MAX_PATH];
	bool bReal;
	/* True if the item has a file system path. Items without one (for example on a phone) get their size, date and type from the shell. */
	bool bHasPath;
	/* True if the item is inside a device (for example a phone): it has no file system path, but it is content that can be copied
	and deleted, unlike a purely virtual item such as an entry of the Control Panel. */
	bool bDeviceItem;
	bool bSizeKnown;
	bool bDateKnown;
	/* True while szTypeName holds the type name of the item. */
	bool bTypeKnown;
	DWORD dwShellAttributes;
	TCHAR szTypeName[128];
	BOOL bIconRetrieved;
	int iIcon;
};

/* An item read by the thread that lists a folder. Everything the list needs is read there, since each read can be slow. */
struct EnumItem_t
{
	LPITEMIDLIST pidlRelative;
	TCHAR szDisplayName[MAX_PATH];
	WIN32_FIND_DATA wfd;
	ULONG uAttributes;
	bool bHasPath;
	bool bFound;	// The data of the file was read from disk
	bool bSizeKnown;
	bool bDateKnown;
	bool bTypeKnown;
	TCHAR szTypeName[128];
};

/* Shared by the browser and the thread that lists a folder. The thread never touches the browser, so the browser can move on
(or be destroyed) while the thread is still waiting for the folder. */
struct EnumState_t
{
	EnumState_t();
	~EnumState_t();

	CRITICAL_SECTION cs;
	std::vector<EnumItem_t> items;	// Items read and not yet taken by the browser
	bool bDone;
	volatile LONG lCancelled;
	HANDLE hDoneEvent;
	bool bVirtualFolder;
	NStorage::Location_t Location;	// Empty if the folder has no path
	HWND hOwner;
	LPITEMIDLIST pidlFolder;
	NStorage::IStorageProvider *pProvider; // Only for a folder of a device driver. Released by the listing thread
	HMODULE hModule;       // The DLL of that provider
};

/* Lists a folder of a device driver. Called on the listing thread. */
void EnumerateLocation(EnumState_t &State);

/* Returns false if the location is not a folder that the driver can show now. */
bool QueryDeviceFolder(NStorage::IStorageProvider *pProvider,const NStorage::Location_t &Location,std::wstring *pstrName,
	std::wstring *pstrDisplayPath);

struct FolderListViewInfo_t
{
	HWND hListView;
	LPITEMIDLIST pidlFull;
	int iItem;
	CItemObject *m_pExtraItemInfo;
	HANDLE hEvent;
	int iItemInternal;
};

// Global variables
extern std::list<FolderListViewInfo_t> g_pListViewInfoList;
extern int g_nInfoListAllocation;
extern CRITICAL_SECTION g_icon_cs;
extern int g_nAPCsRan;
extern int g_nAPCsQueued;
extern CRITICAL_SECTION g_csThumbnails;
extern BOOL g_bcsThumbnailInitialized;

/* Thumbnails. */
void CALLBACK SetAllColumnDataAPC(ULONG_PTR dwParam);

/* Returns the row that holds an item, or -1 if the item is not in the list view. The row it was queued at is checked first. */
int LocateItemRow(HWND hListView,int iRowHint,int iItemInternal);

/* A thumbnail extracted by a thumbnail thread, on its way to the list it was asked for. */
struct ThumbnailResult_t
{
	unsigned int uGeneration;
	int iItemInternal;
	HBITMAP hBitmap;
};

class CShellBrowser : public IDropTarget,public IDropFilesCallback
{
public:

	CShellBrowser(HWND hOwner,HWND hListView,InitialSettings_t *pSettings,HANDLE hIconThread);
	~CShellBrowser();

	/* IUnknown methods. */
	HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
	ULONG __stdcall		AddRef();
	ULONG __stdcall		Release();

	/* Navigation. */
	HRESULT BrowseFolder(LPITEMIDLIST pidlDirectory,UINT wFlags);

	/* Folders of a device driver (such as a phone) have no PIDL, so they are passed around as places. */
	void    SetDeviceProvider(NStorage::IStorageProvider *pProvider) { m_pDeviceProvider=pProvider; }
	bool    IsLocationFolder() const { return !m_pidlDirectory && !m_Location.IsEmpty(); }
	HRESULT BrowsePlace(const HistoryEntry_t &Place,UINT wFlags);
	HRESULT Refresh();
	std::shared_ptr<HistoryEntry_t> QueryCurrentPlace() const;
	std::shared_ptr<HistoryEntry_t> QueryParentPlace() const;
	std::shared_ptr<HistoryEntry_t> QueryChildPlace(int iItem);
	const std::wstring &QueryLocationName() const { return m_strLocationName; }
	const std::wstring &QueryLocationDisplayPath() const { return m_strLocationDisplayPath; }

	/* Drag and Drop. */
	void				DragStarted(int iFirstItem,POINT *ptCursor);
	HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragLeave();
	HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect);

	void SortFolder(int SortMode);
	void SetCurrentViewMode(int ViewMode);

	/* Directory modification support. */
	void				FilesModified(DWORD Action,TCHAR *FileName,int EventId,int iFolderIndex);
	void				DirectoryAltered();
	void				SetDirMonitorId(int iDirMonitorId);
	int					GetDirMonitorId();

	/* Item information. */
	LPWIN32_FIND_DATA	QueryFileFindData(int iItem);
	LPITEMIDLIST			QueryItemRelativeIdl(int iItem);
	DWORD				QueryFileAttributes(int iItem);
	void				QueryDisplayName(int iItem,UINT BufferSize,TCHAR *Buffer);
	bool				IsFileReal(int iItem);
	/* True while the items of the folder are still being listed. */
	bool				IsEnumerating() const { return m_bEnumerating; }
	/* Called on the main thread to insert the items the listing thread has read. */
	void				OnEnumerationBatch();

	/* Takes ownership of the result. */
	void				OnThumbnailReady(ThumbnailResult_t *pResult);
	static void		DiscardThumbnail(ThumbnailResult_t *pResult);
				bool					HasFileSystemPath(int iItem);
	bool					IsDeviceItem(int iItem);
	bool				QueryFullItemName(int iIndex,TCHAR *FullItemPath);
	
	// Column support
	void SetAllColumnData();
	void ExportCurrentColumns(std::list<Column_t> &Columns);

	// Filtering
	bool SetFilterPattern(TCHAR *szFilterPattern);
	void ApplyFilter(bool bFilterStatus);
	bool FileToBeFiltered(int iItemInternal) const;
	bool FilenameMatchPattern(TCHAR *FileName) const;

	void				UpdateFileSelectionInfo(int,BOOL);
	std::shared_ptr<HistoryEntry_t> CreateHistoryPopup(HWND hParent,POINT *pt,bool bBackOrForward);
	void				SelectFiles(TCHAR *FileNamePattern);
	int					LocateFileItemIndex(const TCHAR *szFileName);
	void				OnListViewGetDisplayInfo(LPARAM lParam);
	void				AddToIconFinderQueue(LVITEM *plvItem);
	void				EmptyIconFinderQueue();
	void				AddToThumbnailFinderQueue(LPARAM lParam);
	void				EmptyThumbnailsQueue();
	bool				CanCreate();

	/* Column queueing. */
	void				EmptyColumnQueue();
	BOOL				RemoveFromColumnQueue(ColumnQueueEntry_t *pEntry);

	/* Folder size queueing. */
	void				EmptyFolderQueue();
	BOOL				RemoveFromFolderQueue(ColumnQueueEntry_t *pEntry);

	// Listview sorting
	int	 SortItems(LPARAM lParam1,LPARAM lParam2);
	int  SortByName(LPARAM lParam1,LPARAM lParam2);
	int  SortBySize(LPARAM lParam1,LPARAM lParam2);
	int  SortByType(LPARAM lParam1,LPARAM lParam2);
	int  SortByDateModified(LPARAM lParam1,LPARAM lParam2);
	int  SortByAttributes(LPARAM lParam1,LPARAM lParam2);
	int  SortByTotalSize(LPARAM lParam1,LPARAM lParam2,BOOL bTotalSize);

	void				ColumnClicked(int iClickedColumn);
	void				OnDeviceChange(WPARAM wParam,LPARAM lParam);
	void				QueueRename(LPCITEMIDLIST pidlItem);
	void				ExpectNewItem();
	void				RefreshAllIcons();
	void				SetGhostStatus(int iItem,bool bGhost);
	void				SetTerminationStatus();
	void				SelectItems(const std::list<std::wstring> &PastedFileList);

	// Device change support
	void RemoveDrive(TCHAR *szDrive);
	void UpdateDriveIcon(TCHAR *szDrive);

	int  GetIconThumbnail(int iType,int iInternalIndex,HBITMAP hThumbnailBitmap);

	// Inline public functions
	inline LPITEMIDLIST	QueryCurrentDirectoryIdl();
	inline void	DragStopped();
	/* Empty for folders that only the shell knows, and for those inside a device. */
	const NStorage::Location_t &QueryCurrentLocation() const { return m_Location; }
	inline UINT	QueryCurrentDirectory(int BufferSize,TCHAR *Buffer);
	inline void RefreshThumbnails();


	// --- Public members ---
	int	 m_ID;
	int	 m_SortMode;
	int	 m_nTotalItems;
	int	 m_NumFilesSelected;
	int	 m_NumFoldersSelected;
	int	 m_ViewMode;
	int	 m_iUniqueFolderIndex;
	int  m_ThumbnailSize;
	bool m_bSortAscending;
	bool m_bVirtualFolder;
	bool m_bFilterCaseSensitive;
	bool m_bFilterUseRegex;
	bool m_bFilterUseStarPattern;
	bool m_bNotifiedOfTermination;
	bool m_bPerformingDrag;
	bool m_bRemovingItem;
	bool m_bApplyFilter;
	ULARGE_INTEGER m_ulTotalDirSize;
	ULARGE_INTEGER m_ulFileSelectionSize;
	CHistoryManager* m_pHistoryManager;		// Manages browsing history
	TCHAR	m_szFilterPattern[512];
	HINSTANCE	m_hResourceModule;


private:

	int					GenerateUniqueItemId();
	void				VerifySortMode();
	void				AllocateInitialItemMemory();

	/* Browsing support. */
	void    BrowseVirtualFolder(LPITEMIDLIST pidlDirectory);
	void    StartEnumeration(std::shared_ptr<EnumState_t> pState);
	void    PrepareNavigation();
	void    ShowFolder();
	bool    FindDeviceLocation(LPCITEMIDLIST pidlDirectory,NStorage::Location_t *pLocation) const;
	HRESULT NavigateLocation(const NStorage::Location_t &Location,bool bStoreHistory);
	HRESULT NavigateLocationParent(UINT wFlags);
	int     GetFileTypeIcon(int iItemInternal) const;
	HRESULT			ParsePath(LPITEMIDLIST *pidlDirectory,UINT uFlags,BOOL *bWriteHistory);
	void				InsertAwaitingItems();
	HRESULT			AddItemInternal(int iItemIndex,int iItemId,BOOL bPosition);

	/* Folders are listed by a thread, so that a large or slow folder does not freeze the window (see EnumerationHandler.cpp). */
	void				CancelEnumeration();
	void				AddEnumeratedItem(EnumItem_t &Item);
	int					StoreItem(LPITEMIDLIST pidlDirectory,EnumItem_t &Item);
	bool				FillColumnsForRow(int iRow);
	void				QueueAllColumnData();
	void				FinishEnumeration();
	void				ApplyPendingSelection();
	void				TryStartPendingRename();
	int					SetItemInformation(LPITEMIDLIST pidlDirectory,LPITEMIDLIST pidlRelative,TCHAR *szFileName);
	void				QueryItemTypeName(int iItemInternal,TCHAR *szTypeName,int cchTypeName);
	bool GrowItemMemory(int nRequired);
	void				ResetFolderMemoryAllocations();
	void				SetCurrentViewModeInternal(DWORD ViewMode);
	std::list<Column_t>* GetCurrentColumnsList();
	std::list<Column_t>::iterator GetColumnFromPosition(std::list<Column_t> &ColumnList,const int columnPos);

	/* Listview column support. */
	void				PlaceColumns();
	void				SetColumnData(int ColumnId,int iItem,int iColumnIndex);
	void				InsertColumn(int ColumnId,int iColumndIndex,int iWidth);
	void				SetActiveColumnSet();

	/* Listview columns-set column data. */
	int					SetNameColumnData(HWND hListView,int iItem,int iColumn);
	int					SetSizeColumnData(HWND hListView,int iItem,int iColumn);
	int					SetTypeColumnData(HWND hListView,int iItem,int iColumn);
	void				SetTotalSizeColumnData(int iItem,int iColumn,BOOL bTotalSize);
	int					SetDateModifiedColumnData(HWND hListView,int iItem,int iColumn);
	int					SetAttributeColumnData(HWND hListView,int iItem,int iColumn);
	void				SetNumPrinterDocumentsColumnData(int iItem,int iColumn);
	void				SetPrinterStatusColumnData(int iItem,int iColumn);

	/* Directory altered support. */
	void				OnFileActionAdded(TCHAR *szFileName);
	void				RemoveItem(int iItemInternal);
	void				RemoveItemInternal(TCHAR *szFileName);
	int				ModifyItemInternal(TCHAR *FileName);
	void				OnFileActionRenamedOldName(TCHAR *szFileName);
	void				OnFileActionRenamedNewName(TCHAR *szFileName);
	void				RenameItem(int iItemInternal,TCHAR *szNewFileName);
	void					SetItemFileName(int iItemInternal,const TCHAR *szNewFileName);
	void					UpdateFileNameIndex(int iItemInternal,const TCHAR *szOldFileName);
	void					BuildFileNameIndex(void);
	void					ClearFileNameIndex(void);
	void					EraseFileNameIndexEntries(int iItemInternal);
	void					RecalculateFileSelectionSize(void);
	int					DetermineItemSortedPosition(LPARAM lParam);

	/* Filtering support. */
	void				FilterItem(int iItem,int iItemInternal);
	bool				CompileFilterRegex();

	/* Thumbnails view. */
	void				ResetThumbnailImageList(int nItems);
	void				SetupThumbnailsView();
	void				RemoveThumbnailsView();
	void				DrawIconThumbnailInternal(HDC hdcBacking,int iInternalIndex);
	void				DrawThumbnailInternal(HDC hdcBacking,HBITMAP hThumbnailBitmap);

	/* Drag and Drop support. */
	HRESULT			InitializeDragDropHelpers();
	DWORD				CheckItemLocations(IDataObject *pDataObject,int iDroppedItem);
	void				HandleDragSelection(POINT *ppt);
	void				RepositionLocalFiles(POINT *ppt);
	void				ScrollListViewFromCursor(HWND hListView,POINT *CursorPos);
	void				PositionDroppedItems();
	void				OnDropFile(const std::list<std::wstring> &PastedFileList,POINT *ppt);

	// Miscellaneous
	int					LocateFileItemInternalIndex(const TCHAR *szFileName);
	void				ApplyHeaderSortArrow();

	// Inline private functions
	inline void	InitializeItemMap(int iStart,int iEnd);


	// Private menbers
	int					m_iRefCount;
	HWND				m_hListView;
	HWND				m_hOwner;
	HIMAGELIST	m_hListViewImageList;
	HANDLE			m_hThread;
	WIN32_FIND_DATA *m_pwfdFiles;
	CItemObject *m_pExtraItemInfo;
	LPITEMIDLIST m_pidlUserDir;
	LPITEMIDLIST	m_pidlDirectory;
	NStorage::Location_t m_Location;
	NStorage::IStorageProvider *m_pDeviceProvider; // NULL if no device driver is in use
	std::wstring  m_strLocationName;  // Only for a folder of a device driver
	std::wstring  m_strLocationDisplayPath;
	HANDLE   m_hIconEvent;
	std::wstring		m_CurDir;
	BOOL				m_bFolderVisited;
	int					m_iCurrentAllocation;
	int					m_iCachedPosition;
	int					m_iDirMonitorId;
	int					m_iFolderIcon;
	int		 			m_iFileIcon;
	int				 *m_pItemMap;
	int					m_iDropped;
	int					m_OldRenamedItem;
	bool				m_bNewFileRenamed;
	bool m_bBatchingAdds;

	/* Listing of the folder in the background. Only the main thread touches these, apart from the shared state. */
	std::shared_ptr<EnumState_t> m_pEnumState;
	bool				m_bEnumerating;
	DWORD				m_dwLastEnumSort;
	DWORD				m_dwLastEnumSortCost;
	std::wstring	m_strPendingSelectName;
	LPITEMIDLIST	m_pidlPendingRename;

	/* Name index of the items that have a list view row. Only valid while a batch of directory changes is applied. */
	std::unordered_map<std::wstring,int> m_FileNameIndex;
	std::unordered_map<std::wstring,int> m_AltFileNameIndex;
	bool					m_bFileNameIndexValid;



	CRITICAL_SECTION	m_csDirectoryAltered;
	std::list<AlteredFile_t> m_AlteredList;
	std::list<std::wstring>	m_FilesAdded;
	std::list<AwaitingAdd_t> m_AwaitingAddList;
	int						m_nAwaitingAdd;

	// Shell new
	BOOL					m_bNewItemCreated;
	LPITEMIDLIST	m_pidlNewItem;
	int						m_iIndexNewItem;
	/* An item created by the shell (through the "New" menu) is not known by its PIDL. The first item that the directory monitor
	adds within a few seconds of the menu command is the one to put into edit mode. */
	bool					m_bExpectNewItem;
	DWORD					m_dwExpectNewItemUntil;
	bool					m_bNewShellItemAdded;
	int						m_iNewShellItemId;

	/* File selection. */
	std::list<std::wstring>	m_FileSelectionList;

	/* Column gathering information. */
	std::list<ColumnQueueEntry_t>		m_pColumnInfoList;
	CRITICAL_SECTION	m_column_cs;
	HANDLE						m_hColumnQueueEvent;

	/* Folder size information. */
	std::list<ColumnQueueEntry_t>		m_pFolderInfoList;
	CRITICAL_SECTION	m_folder_cs;
	HANDLE						m_hFolderQueueEvent;

	/* Thumbnails. */
	BOOL							m_bThumbnailsSetup;
	unsigned int			m_uThumbnailGeneration;	// Changes when pending thumbnails are no longer wanted

	/* Column related data. */
	std::list<Column_t> *m_pActiveColumnList;
	std::list<Column_t>	m_RealFolderColumnList;
	std::list<Column_t>	m_MyComputerColumnList;
	std::list<Column_t>	m_PrintersColumnList;
	std::list<Column_t>	m_OthersColumnList;
	bool m_bColumnsPlaced;
	int	 m_iPreviousSortedColumnId;

	/* Drag and drop related data. */
	IDragSourceHelper *m_pDragSourceHelper;
	IDropTargetHelper *m_pDropTargetHelper;
	std::list<DroppedFile_t>	m_DroppedFileNameList;
	std::list<DraggedFile_t>	m_DraggedFilesList;
	DragTypes_t	m_DragType;
	POINT				m_ptDraggedOffset;
	BOOL				m_bDataAccept;
	BOOL				m_bDragging;
	BOOL				m_bDeselectDropFolder;
	BOOL				m_bOnSameDrive;
	int					m_bOverFolder;
	int					m_iDropFolder;

	/* Filtering related data. */
	std::list<int>m_FilteredItemsList;
	std::wregex	m_rxFilterPattern;
	BOOL 				m_bBrowsing;
};


// ----- Inline functions definition -----
inline LPITEMIDLIST CShellBrowser::QueryCurrentDirectoryIdl(void)
{
	return ILClone(m_pidlDirectory);
}

inline void CShellBrowser::DragStopped(void)
{
	m_DraggedFilesList.clear();
	m_bDragging=FALSE;
}

inline UINT CShellBrowser::QueryCurrentDirectory(int BufferSize,TCHAR *Buffer)
{
	StringCchCopy(Buffer,BufferSize,m_CurDir.c_str());
	return (UINT)m_CurDir.size();
}

inline void CShellBrowser::InitializeItemMap(int iStart,int iEnd)
{
	memset(&m_pItemMap[iStart],0,(iEnd-iStart)*sizeof(m_pItemMap[0]));
	m_iCachedPosition=0;
}

inline void CShellBrowser::RefreshThumbnails()
{
	RemoveThumbnailsView();
	SetupThumbnailsView();
}

#endif