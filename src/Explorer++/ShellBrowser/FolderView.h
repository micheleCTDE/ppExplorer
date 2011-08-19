#ifndef FOLDERVIEW_INCLUDED
#define FOLDERVIEW_INCLUDED

#include <windows.h>
#include <unknwn.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <list>
#include <regex>
#include "iPathManager.h"
#include "../Helper/Helper.h"
#include "../Helper/DropHandler.h"


#define WM_USER_UPDATEWINDOWS		(WM_APP + 17)
#define WM_USER_FILESADDED			(WM_APP + 51)
#define WM_USER_RELEASEBROWSER		(WM_APP + 52)
#define WM_USER_STARTEDBROWSING		(WM_APP + 55)
#define WM_USER_NEWITEMINSERTED		(WM_APP + 200)
#define WM_USER_FOLDEREMPTY			(WM_APP + 201)
#define WM_USER_FILTERINGAPPLIED	(WM_APP + 202)
#define WM_USER_GETCOLUMNNAMEINDEX	(WM_APP + 203)
#define WM_USER_DIRECTORYMODIFIED	(WM_APP + 204)

#define KBYTE					1024
#define MBYTE					1024 * 1024
#define GBYTE					1024 * 1024 *1024

#define DEFAULT_MEM_ALLOC			 250

#define MEM_ALLOCATION_LEVEL_LOW	1000
#define MEM_ALLOCATION_LEVEL_MEDIUM	5000

/* Used for testing what version of Windows we're running on. */
#define WINDOWS_VISTA_MAJORVERSION	6
#define WINDOWS_XP_MAJORVERSION		5

#define THUMBNAIL_ITEM_WIDTH				120
#define THUMBNAIL_ITEM_HEIGHT				120
#define THUMBNAIL_ITEM_HORIZONTAL_SPACING	20
#define THUMBNAIL_ITEM_VERTICAL_SPACING		20

#define THUMBNAIL_TYPE_ICON			0
#define THUMBNAIL_TYPE_EXTRACTED	1

/* {CCBA1097-DF3D-4d4f-AD2D-41EF5D79AEA6} */
DEFINE_GUID(IID_IShellBrowser, 
0xccba1097, 0xdf3d, 0x4d4f, 0xad, 0x2d, 0x41, 0xef, 0x5d, 0x79, 0xae, 0xa6);

/* {EA626B86-B1C3-4c0d-BE71-8369FDD8EFE0} */
DEFINE_GUID(IID_IShellFolder, 
0xea626b86, 0xb1c3, 0x4c0d, 0xbe, 0x71, 0x83, 0x69, 0xfd, 0xd8, 0xef, 0xe0);

struct ColumnExport_t
{
	std::list<Column_t>	RealFolderColumnList;
	std::list<Column_t>	MyComputerColumnList;
	std::list<Column_t>	ControlPanelColumnList;
	std::list<Column_t>	PrintersColumnList;
	std::list<Column_t>	NetworkConnectionsColumnList;
	std::list<Column_t>	MyNetworkPlacesColumnList;
};

struct InitialSettings_t
{
	UINT	SortMode;
	UINT	ViewMode;
	bool	bSortAscending;
	BOOL	bShowInGroups;
	BOOL	bAutoArrange;
	BOOL	bGridlinesActive;
	BOOL	bApplyFilter;
	BOOL	bFilterCaseSensitive;
	BOOL	bFilterUseRegex;
	BOOL	bHideRecycleBin;
	BOOL	bHideSysVolInfo;
	BOOL	bForceSize;
	TCHAR	szFilterPattern[512];

	/* Initial columns. */
	std::list<Column_t>	*pRealFolderColumnList;
	std::list<Column_t>	*pMyComputerColumnList;
	std::list<Column_t>	*pControlPanelColumnList;
	std::list<Column_t>	*pPrintersColumnList;
	std::list<Column_t>	*pNetworkConnectionsColumnList;
	std::list<Column_t>	*pMyNetworkPlacesColumnList;
};

struct FolderInfo_t
{
	ULARGE_INTEGER TotalSelectionSize;
};

enum VIEW_MODES
{
	VM_ICONS				= 1,
	VM_SMALLICONS			= 2,
	VM_LIST					= 3,
	VM_DETAILS				= 4,
	VM_TILES				= 5,
	VM_THUMBNAILS			= 6,
	VM_EXTRALARGEICONS		= 7,
	VM_LARGEICONS			= 8,
};

enum ColumnsNames
{
	CM_NAME					= 1,
	CM_SIZE					= 2,
	CM_TYPE					= 3,
	CM_DATEMODIFIED			= 4,
	CM_ATTRIBUTES			= 5,
	CM_SHORTNAME			= 6,   //8.3 name
	CM_OWNER				= 7,
	CM_TOTALSIZE			= 8,
	CM_FREESPACE			= 9,
	CM_FILESYSTEM			= 10,
	CM_VIRTUALTYPE			= 11,
	CM_VIRTUALCOMMENTS		= 12,
	CM_NUMPRINTERDOCUMENTS	= 13,
	CM_PRINTERSTATUS		= 14,
	CM_PRINTERCOMMENTS		= 15,
	CM_PRINTERLOCATION		= 16,
	CM_PRINTERMODEL			= 17,
	CM_NETWORKADAPTER_STATUS= 18
};

enum SORT_MODES
{
	FSM_NAME				= 1,
	FSM_SIZE				= 2,
	FSM_TYPE				= 3,
	FSM_DATEMODIFIED		= 4,
	FSM_ATTRIBUTES			= 5,
	FSM_SHORTNAME			= 6,
	FSM_OWNER				= 7,
	FSM_TOTALSIZE			= 8,
	FSM_FREESPACE			= 9,
	FSM_FILESYSTEM			= 10,
	FSM_VIRTUALTYPE			= 11,
	FSM_VIRTUALCOMMENTS		= 12,
	FSM_NUMPRINTERDOCUMENTS	= 13,
	FSM_PRINTERSTATUS		= 14,
	FSM_PRINTERCOMMENTS		= 15,
	FSM_PRINTERLOCATION		= 16,
	FSM_NETWORKADAPTER_STATUS	= 18
};

struct Filter_t
{
	TCHAR *pszFilter;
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

struct TypeGroup_t
{
	TCHAR szHeader[512];
	int iGroupId;

	/* Used to record the number of items in this group.
	Mimics the feature available in Windows Vista and later. */
	int nItems;
};

struct AwaitingAdd_t
{
	int		iItem;
	int		iItemInternal;

	BOOL	bPosition;
	int		iAfter;
};

struct AwaitingRename_t
{
	int		iItemInternal;
	TCHAR	szNewFileName[MAX_PATH];
};

struct DraggedFile_t
{
	TCHAR szFileName[MAX_PATH];
};

struct Columns_t
{
	int iColumnId;
	TCHAR ColumnText[256];
	BOOL bActive;
};

class CItemObject
{
public:

	LPITEMIDLIST	pridl;
	TCHAR			szDisplayName[MAX_PATH];
	BOOL			bReal;
	BOOL			bIconRetrieved;
	BOOL			bThumbnailRetreived;
	int				iIcon;

	/* These are only used for drives. They are
	needed for when a drive is removed from the
	system, in which case the drive name is needed
	so that the removed drive can be found. */
	BOOL			bDrive;
	TCHAR			szDrive[4];

	/* Used for temporary sorting in details mode (i.e.
	when items need to be rearranged). */
	int				iRelativeSort;
};

struct FolderListViewInfo_t
{
	HWND			hListView;
	LPITEMIDLIST	pidlFull;
	int				iItem;
	CItemObject		*m_pExtraItemInfo;
	HANDLE			hEvent;
};

struct Added_t
{
	TCHAR szFileName[MAX_PATH];
};

extern std::list<FolderListViewInfo_t>	g_pListViewInfoList;
extern int					g_nItemsInInfoList;
extern int					g_nInfoListAllocation;
extern CRITICAL_SECTION		g_icon_cs;
extern BOOL					g_bIconThreadSleeping;
extern int					g_nAPCsRan;
extern int					g_nAPCsQueued;

/* Sort Modes. */
static const int RealFolderSortModes[] =
{FSM_NAME,FSM_SIZE,FSM_TYPE,FSM_DATEMODIFIED,FSM_ATTRIBUTES,FSM_SHORTNAME,FSM_OWNER};

static const int ControlPanelSortModes[] =
{FSM_NAME,FSM_VIRTUALCOMMENTS};

static const int MyComputerSortModes[] =
{FSM_NAME,FSM_VIRTUALTYPE,FSM_TOTALSIZE,FSM_FREESPACE,
FSM_VIRTUALCOMMENTS,FSM_FILESYSTEM};

static const int PrintersSortModes[] =
{FSM_NAME,FSM_NUMPRINTERDOCUMENTS,FSM_PRINTERSTATUS,
FSM_PRINTERCOMMENTS,FSM_PRINTERLOCATION};

static const int NetworkConnectionsSortModes[] =
{FSM_NAME,FSM_VIRTUALTYPE,FSM_NETWORKADAPTER_STATUS,FSM_OWNER};

extern CRITICAL_SECTION g_csThumbnails;
extern BOOL g_bcsThumbnailInitialized;

/* Thumbnails. */
void CALLBACK FindThumbnailAPC(ULONG_PTR dwParam);
void CALLBACK SetAllColumnDataAPC(ULONG_PTR dwParam);

int CALLBACK SortByDateModifiedStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByTypeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortBySizeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByNameStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByTotalSizeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByFreeSpaceStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByShortNameStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByOwnerStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);
int CALLBACK SortByVirtualTypeStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);

class CFolderView : public IDropTarget,public IDropFilesCallback
{
public:

	CFolderView(HWND hOwner,HWND hListView,InitialSettings_t *pSettings,
	HANDLE hIconThread);
	~CFolderView();

	/* IUnknown methods. */
	HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
	ULONG __stdcall		AddRef(void);
	ULONG __stdcall		Release(void);

	/* Navigation. */
	HRESULT				BrowseFolder(LPITEMIDLIST pidlDirectory,UINT wFlags);
	HRESULT				BrowseFolder(TCHAR *szPath,UINT wFlags);

	/* Drag and Drop. */
	void				DragStarted(int iFirstItem,POINT *ptCursor);
	void				DragStopped(void);
	HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragLeave(void);
	HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect);

	/* Get/Set current state. */
	LPITEMIDLIST	QueryCurrentDirectoryIdl(void);
	UINT				QueryCurrentDirectory(int BufferSize,TCHAR *Buffer);
	BOOL				GetAutoArrange(void);
	HRESULT			SortFolder(UINT SortMode);
	HRESULT			SetCurrentViewMode(DWORD ViewMode);
	HRESULT			GetCurrentViewMode(UINT *pViewMode);
	const int		GetSortMode() const;
	HRESULT			SetSortMode(UINT SortMode);
	BOOL				IsSortAscending(void);
	BOOL				IsGroupViewEnabled(void);
	BOOL				ToggleSortAscending(void);
	bool				GetSortAscending(void);
	void				SetSortAscending(const bool bAscending);
	BOOL				ToggleAutoArrange(void);
	BOOL				QuerySortAscending(void);
	BOOL				QueryAutoArrange(void);
	BOOL				IsBackHistory(void);
	BOOL				IsForwardHistory(void);
	void				GetBackHistory(std::list<LPITEMIDLIST> *lHistory);
	void				GetForwardHistory(std::list<LPITEMIDLIST> *lHistory);
	LPITEMIDLIST	RetrieveHistoryItemWithoutUpdate(int iItem);
	LPITEMIDLIST	RetrieveHistoryItem(int iItem);
	BOOL				CanBrowseUp(void);
	int					QueryNumItems(void);
	int					QueryNumSelectedFiles(void);
	int					QueryNumSelectedFolders(void);
	int					QueryNumSelected(void);

	/* Settings. */
	void				SetUserOptions(InitialSettings_t *is);
	InitialSettings_t	*QueryUserOptions(void);

	/* ID. */
	int					GetId(void);
	void				SetId(int ID);

	/* Directory modification support. */
	void				FilesModified(DWORD Action,TCHAR *FileName,int EventId,int iFolderIndex);
	void				ParentModified(DWORD Action,TCHAR *FileName);
	void				DirectoryAltered(void);
	void				SetDirMonitorId(int iDirMonitorId);
	void				SetParentDirMointorId(int iParentDirMonitorId);
	int					GetDirMonitorId(void);
	int					GetParentDirMointorId(void);
	int					GetFolderIndex(void);

	/* Item information. */
	LPWIN32_FIND_DATA	QueryItemInfo(int iItem);
	LPWIN32_FIND_DATA	QueryFileFindData(int iItem);
	LPITEMIDLIST	QueryItemRelativeIdl(int iItem);
	HRESULT			GetStoredName(int,TCHAR *,unsigned int);
	DWORD				QueryFileAttributes(int iItem);
	int					QueryDisplayName(int iItem,UINT BufferSize,TCHAR *Buffer);
	BOOL				IsFileReal(int iItem);
	void				QueryName(int iIndex,TCHAR *FileName);
	HRESULT			QueryFullItemName(int iIndex,TCHAR *FullItemPath);
	HICON				GetItemIcon(int iItem);
	
	/* Column support. */
	int					SetAllColumnData(void);
	void				ExportCurrentColumns(std::list<Column_t> &Columns);
	void				ImportColumns(const std::list<Column_t> &Columns,const bool bColumnsSwapped);

	/* Thumbnails view. */
	int					GetExtractedThumbnail(HBITMAP hThumbnailBitmap);

	/* Filtering. */
	void				GetFilterPattern(TCHAR *szFilterPattern,int cchMax);
	void				SetFilterPattern(TCHAR *szFilterPattern);
	BOOL				GetFilterStatus(void);
	void				ApplyFilter(BOOL bFilterStatus);
	BOOL				GetFilterCaseSensitive(void);
	void				SetFilterCaseSensitive(BOOL bCaseSensitive);
	BOOL				GetFilterUseRegex(void);
	void				SetFilterUseRegex(BOOL bFilterUseRegex);

	void				UpdateFileSelectionInfo(int,BOOL);
	HRESULT			CreateHistoryPopup(IN HWND hParent,OUT LPITEMIDLIST *pidl,IN POINT *pt,IN BOOL bBackOrForward);
	int					SelectFiles(TCHAR *FileNamePattern);
	void				QueryFolderInfo(FolderInfo_t *pFolderInfo);
	int					LocateFileItemIndex(const TCHAR *szFileName);
	BOOL				DeghostItem(int iItem);
	BOOL				GhostItem(int iItem);
	void				OnListViewGetDisplayInfo(LPARAM lParam);
	void				AddToIconFinderQueue(LVITEM *plvItem);
	void				EmptyIconFinderQueue(void);
	void				AddToThumbnailFinderQueue(LPARAM lParam);
	void				EmptyThumbnailsQueue(void);
	BOOL				InVirtualFolder(void);
	BOOL				CanDeleteItem(int iItem);
	BOOL				CanCreate(void);

	/* Column queueing. */
	void				EmptyColumnQueue(void);
	BOOL				RemoveFromColumnQueue(int *iItem);

	/* Folder size queueing. */
	void				EmptyFolderQueue(void);
	BOOL				RemoveFromFolderQueue(int *iItem);

	/* Listview sorting. */
	int					SortItems(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortByName(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortBySize(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortByType(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortByDateModified(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortByTotalSize(LPARAM lParam1,LPARAM lParam2,BOOL bTotalSize);
	int CALLBACK		SortByShortName(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortByOwner(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK		SortByVirtualType(LPARAM lParam1,LPARAM lParam2);

	int CALLBACK		SortTemporary(LPARAM lParam1,LPARAM lParam2);

	BOOL				GetTerminationStatus(void);
	void				SetTerminationStatus(void);
	void				Terminate(void);
	void				SetThumbnailFlag(CItemObject *m_pExtraItemInfo);

	int					GetNumAPCsRun(void);
	int					GetNumAPCsQueued(void);
	void				IncrementNumAPCsRan(void);

	void				ColumnClicked(int iClickedColumn);
	void				QueryCurrentSortModes(std::list<int> *pSortModes);
	void				ToggleGridlines(void);
	BOOL				QueryGridlinesActive(void);
	void				SetResourceModule(HINSTANCE hResourceModule);
	void				ExportAllColumns(ColumnExport_t *pce);
	void				QueueRename(LPITEMIDLIST pidlItem);
	void				SelectItems(const std::list<std::wstring> &PastedFileList);
	void				RefreshAllIcons(void);
	void				OnDeviceChange(WPARAM wParam,LPARAM lParam);

	// Device change support
	void				RemoveDrive(TCHAR *szDrive);
	void				UpdateDriveIcon(TCHAR *szDrive);
	
	// Grouping support
	void				ToggleGrouping(void);
	void				SetGrouping(BOOL bShowInGroups);
	void				SetGroupingFlag(BOOL bShowInGroups);

	// Dragging support
	BOOL				QueryDragging(void);

	// Option support
	void				SetHideRecycleBin(BOOL bHideRecycleBin);
	void				SetHideSysVolInfo(BOOL bHideSysVolInfo);

private:

	/* Internal private functions. */
	void				InitializeItemMap(int iStart,int iEnd);
	int					GenerateUniqueItemId(void);
	BOOL				GhostItemInternal(int iItem,BOOL bGhost);
	void				DetermineFolderVirtual(LPITEMIDLIST pidlDirectory);
	void				VerifySortMode(void);
	void				AllocateInitialItemMemory(void);

	/* Browsing support. */
	int					BrowseVirtualFolder(TCHAR *szParsingName);
	int					BrowseVirtualFolder(LPITEMIDLIST pidlDirectory);
	HRESULT			ParsePath(LPITEMIDLIST *pidlDirectory,UINT uFlags,BOOL *bWriteHistory);
	void inline	InsertAwaitingItems(BOOL bInsertIntoGroup);
	BOOL				IsFileFiltered(int iItemInternal);
	HRESULT inline	AddItemInternal(LPITEMIDLIST pidlDirectory,LPITEMIDLIST pidlRelative,TCHAR *szFileName,int iItemIndex,BOOL bPosition);
	HRESULT inline	AddItemInternal(int iItemIndex,int iItemId,BOOL bPosition);
	int inline	SetItemInformation(LPITEMIDLIST pidlDirectory,LPITEMIDLIST pidlRelative,TCHAR *szFileName);
	void				CheckFolderLockState(TCHAR *szParsingPath);
	void				ResetFolderMemoryAllocations(void);
	void				SetCurrentViewModeInternal(DWORD ViewMode);
	std::list<Column_t>* GetCurrentColumnsList();

	/* Listview column support. */
	void				PlaceColumns(void);
	void				SetColumnData(int ColumnId,int iItem,int iColumnIndex);
	void				InsertColumn(int ColumnId,int iColumndIndex,int iWidth);
	void				SetActiveColumnSet(void);
	void				SaveColumnWidths(void);

	/* Listview columns - set column data. */
	int					SetNameColumnData(HWND hListView,int iItem,int iColumn);
	int					SetSizeColumnData(HWND hListView,int iItem,int iColumn);
	int					SetTypeColumnData(HWND hListView,int iItem,int iColumn);
	void				SetVirtualTypeColumnData(int iItem,int iColumn);
	void				SetTotalSizeColumnData(int iItem,int iColumn,BOOL bTotalSize);
	void				SetFileSystemColumnData(int iItem,int iColumn);
	int					SetDateModifiedColumnData(HWND hListView,int iItem,int iColumn);
	int					SetAttributeColumnData(HWND hListView,int iItem,int iColumn);
	int					SetShortNameColumnData(HWND hListView,int iItem,int iColumn);
	int					SetOwnerColumnData(HWND hListView,int iItem,int iColumn);
	int					SetSummaryColumnData(HWND hListView,int iItem,int iColumn,DWORD dwPropertyType);
	void				SetControlPanelComments(int iItem,int iColumn);
	void				SetNumPrinterDocumentsColumnData(int iItem,int iColumn);
	void				SetPrinterStatusColumnData(int iItem,int iColumn);
	void				SetPrinterCommentsColumnData(int iItem,int iColumn);
	void				SetPrinterLocationColumnData(int iItem,int iColumn);
	void				SetPrinterModelColumnData(int iItem,int iColumn);
	void				SetNetworkAdapterStatusColumnData(int iItem,int iColumn);

	/* Directory altered support. */
	void				OnFileActionAdded(TCHAR *szFileName);
	void				RemoveItem(int iItemInternal);
	void				RemoveItemInternal(TCHAR *szFileName);
	void				ModifyItemInternal(TCHAR *FileName);
	void				OnFileActionRenamedOldName(TCHAR *szFileName);
	void				OnFileActionRenamedNewName(TCHAR *szFileName);
	void				RenameItem(int iItemInternal,TCHAR *szNewFileName);
	int					DetermineItemSortedPosition(LPARAM lParam);
	int					DetermineRelativeItemPositions(LPARAM lParam1,LPARAM lParam2);

	/* Filtering support. */
	BOOL				IsFilenameFiltered(TCHAR *FileName);
	void				RemoveFilteredItems(void);
	void				RemoveFilteredItem(int iItem,int iItemInternal);
	void				UpdateFiltering(void);
	void				UnfilterAllItems(void);

	/* Listview group support (real files). */
	int					DetermineItemGroup(int iItemInternal);
	void				DetermineItemNameGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemSizeGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemDateModifiedGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemAttributeGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemOwnerGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemFileSystemGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemNetworkStatus(int iItemInternal,TCHAR *szGroupHeader,int cchMax);

	/* Listview group support (virtual files). */
	void				DetermineItemTypeGroupVirtual(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemTotalSizeGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);
	void				DetermineItemFreeSpaceGroup(int iItemInternal,TCHAR *szGroupHeader,int cchMax);

	/* Other grouping support. */
	int					CheckGroup(TCHAR *szGroupHeader,PFNLVGROUPCOMPARE pfnGroupCompare);
	void				InsertItemIntoGroup(int iItem,int iGroupId);
	void				MoveItemsIntoGroups(void);
	void				HandleNameGroup(int iGroupId);

	/* Thumbnails view. */
	void				SetupThumbnailsView(void);
	void				RemoveThumbnailsView(void);
	HICON				GetItemIconInternal(int iItemInternal);
	int					GetIconThumbnail(int iInternalIndex);
	int					GetThumbnailInternal(int iType,int iInternalIndex,HBITMAP hThumbnailBitmap);
	void				DrawIconThumbnailInternal(HDC hdcBacking,int iInternalIndex);
	void				DrawThumbnailInternal(HDC hdcBacking,HBITMAP hThumbnailBitmap);

	/* Tiles view. */
	void				InsertTileViewColumns(void);
	void				DeleteTileViewColumns(void);
	void				SetTileViewInfo(void);
	void				SetTileViewItemInfo(int iItem,int iItemInternal);

	/* Drag and Drop support. */
	HRESULT			InitializeDragDropHelpers(void);
	DWORD				CheckItemLocations(IDataObject *pDataObject,int iDroppedItem);
	void				HandleDragSelection(POINT *ppt);
	void				RepositionLocalFiles(POINT *ppt);
	void				ScrollListViewFromCursor(HWND hListView,POINT *CursorPos);
	void				PositionDroppedItems(void);
	void				OnDropFile(const std::list<std::wstring> &PastedFileList,POINT *ppt);

	/* Miscellaneous. */
	int					LocateFileItemInternalIndex(const TCHAR *szFileName);
	HRESULT			RetrieveItemInfoTip(int iItem,TCHAR *szInfoTip,size_t cchMax);
	void				ApplyHeaderSortArrow(void);
	void				QueryFullItemNameInternal(int iItemInternal,TCHAR *szFullFileName);




	/* ------ Internal state. ------ */

	int					m_iRefCount;

	HWND				m_hListView;
	HWND				m_hOwner;

	BOOL				m_bPerformingDrag;
	BOOL				m_bNotifiedOfTermination;
	HIMAGELIST			m_hListViewImageList;

	/* Stores a WIN32_FIND_DATA structure for each file.
	Only valid for 'real' files. */
	WIN32_FIND_DATA *	m_pwfdFiles;

	/* Stores various extra information on files, such
	as display name. */
	CItemObject *		m_pExtraItemInfo;

	/* Manages browsing history. */
	IPathManager *		m_pPathManager;

	HANDLE				m_hThread;
	int					m_nAPCsRan;
	int					m_nAPCsQueued;

	/* Internal state. */
	LPITEMIDLIST		m_pidlDirectory;
	HINSTANCE			m_hResourceModule;
	HANDLE				m_hIconEvent;
	TCHAR				m_CurDir[MAX_PATH];
	ULARGE_INTEGER		m_ulTotalDirSize;
	ULARGE_INTEGER		m_ulFileSelectionSize;
	DWORD				m_dwMajorVersion;
	int					m_SortMode;
	UINT				m_ViewMode;
	BOOL				m_bVirtualFolder;
	BOOL				m_bFolderVisited;
	BOOL				m_bCurrentFolderRenamed;
	BOOL				m_bShowGridlines;
	BOOL				m_bFolderChanging;
	BOOL				m_bViewSet;
	int					m_nTotalItems;
	int					m_PreviousNumSelected;
	int					m_NumFilesSelected;
	int					m_NumFoldersSelected;
	int					m_iCurrentAllocation;
	int					m_iCachedPosition;
	int					m_iDirMonitorId;
	int					m_iParentDirMonitorId;
	int					m_iFolderIcon;
	int					m_iFileIcon;
	int *				m_pItemMap;
	int					m_iDropped;

	/* Stores a unique index for each folder.
	This may be needed so that folders can be
	told apart when adding files from directory
	modification. */
	int					m_iUniqueFolderIndex;

	/* User options variables. */
	BOOL				m_bUnlockFolders;
	BOOL				m_bAutoArrange;
	BOOL				m_bShowInGroups;
	bool				m_bSortAscending;
	BOOL				m_bGridlinesActive;
	BOOL				m_bHideRecycleBin;
	BOOL				m_bHideSysVolInfo;

	/* ID. */
	int					m_ID;

	/* Stores information on files that
	have been modified (i.e. created, deleted,
	renamed, etc). */
	CRITICAL_SECTION	m_csDirectoryAltered;
	std::list<AlteredFile_t>	m_AlteredList;
	std::list<Added_t>	m_FilesAdded;

	/* Stores information on files that have
	been created and are awaiting insertion
	into the listview. */
	std::list<AwaitingAdd_t>	m_AwaitingAddList;
	int					m_nAwaitingAdd;

	/* Shell new. */
	BOOL				m_bNewItemCreated;
	LPITEMIDLIST		m_pidlNewItem;
	int					m_iIndexNewItem;

	/* File selection. */
	std::list<std::wstring>	m_FileSelectionList;

	/* Icon gathering information. */
	int					m_nItemsInInfoList;
	int					m_nInfoListAllocation;
	BOOL				m_bIconThreadSleeping;

	/* Column gathering information. */
	std::list<int>		m_pColumnInfoList;
	CRITICAL_SECTION	m_column_cs;
	HANDLE				m_hColumnQueueEvent;

	/* Folder size information. */
	std::list<int>		m_pFolderInfoList;
	CRITICAL_SECTION	m_folder_cs;
	HANDLE				m_hFolderQueueEvent;

	/* Thumbnails. */
	BOOL				m_bThumbnailsSetup;

	/* Column related data. */
	std::list<Column_t> *m_pActiveColumnList;
	std::list<Column_t>	m_RealFolderColumnList;
	std::list<Column_t>	m_MyComputerColumnList;
	std::list<Column_t>	m_ControlPanelColumnList;
	std::list<Column_t>	m_PrintersColumnList;
	std::list<Column_t>	m_NetworkConnectionsColumnList;
	std::list<Column_t>	m_MyNetworkPlacesColumnList;
	bool				m_bColumnsPlaced;
	int					m_iPreviousSortedColumnId;

	/* Drag and drop related data. */
	IDragSourceHelper *	m_pDragSourceHelper;
	IDropTargetHelper *	m_pDropTargetHelper;
	std::list<DroppedFile_t>	m_DroppedFileNameList;
	std::list<DraggedFile_t>	m_DraggedFilesList;
	DragTypes_t			m_DragType;
	POINT				m_ptDraggedOffset;
	BOOL				m_bDataAccept;
	BOOL				m_bDragging;
	BOOL				m_bDeselectDropFolder;
	BOOL				m_bOnSameDrive;
	int					m_bOverFolder;
	int					m_iDropFolder;

	/* Listview groups. The group id is declared
	explicitly, rather than taken from the size
	of the group list, to avoid warnings concerning
	size_t and int. */
	std::list<TypeGroup_t>	m_GroupList;
	int					m_iGroupId;

	/* Filtering related data. */
	std::list<int>		m_FilteredItemsList;
	TCHAR				m_szFilterPattern[512];
	std::wregex			m_rxFilterPattern;
	BOOL				m_bApplyFilter;
	BOOL				m_bFilterCaseSensitive;
	BOOL				m_bFilterUseRegex;
	BOOL volatile		m_bBrowsing;
};

//------------

void InitializeFolderView(HWND hOwner,HWND hListView, CFolderView **pFolderView,
						  InitialSettings_t *pSettings,HANDLE hIconThread);

#endif