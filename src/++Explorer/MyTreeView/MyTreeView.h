#ifndef TREEVIEW_INCLUDED
#define TREEVIEW_INCLUDED

#include <commctrl.h>
#include <shlwapi.h>
#include <list>
#include <vector>
#include <unordered_map>
#include "../Helper/DirectoryMonitor.h"
#include "../Helper/DropHandler.h"

#define WM_USER_TREEVIEW_GAINEDFOCUS	WM_APP + 72


class CMyTreeView : public IDropTarget, public IDropSource
{
public:

	/* IUnknown methods. */
	HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
	ULONG __stdcall		AddRef(void);
	ULONG __stdcall		Release(void);

	CMyTreeView(HWND hTreeView,HWND hParent,CDirectoryMonitor *pDirMon,HANDLE hIconsThread);
	~CMyTreeView();
	static void	 DirectoryAlteredCallback(TCHAR *szFileName,DWORD dwAction,void *pData);

	// User functions
	LRESULT CALLBACK	TreeViewProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam);
	DWORD WINAPI	Thread_AddDirectoryInternal(IShellFolder *pShellFolder,LPITEMIDLIST pidlDirectory,HTREEITEM hParent);
	DWORD WINAPI	Thread_SubFolders(LPVOID pParam);
	int						SortRootChildren(LPARAM lParam1,LPARAM lParam2);
	HRESULT				AddDirectory(HTREEITEM hParent,TCHAR *szParsingPath);
	HRESULT				AddDirectory(HTREEITEM hParent,LPITEMIDLIST pidlDirectory);
	void					AddDirectoryInternal(IShellFolder *pShellFolder,LPITEMIDLIST pidlDirectory,HTREEITEM hParent);
	LPITEMIDLIST	BuildPath(HTREEITEM hTreeItem);
	int CALLBACK	CompareItems(LPARAM lParam1,LPARAM lParam2);
	void					EraseItems(HTREEITEM hParent);
	TVHITTESTINFO	GetHitItem();
	HTREEITEM			LocateOldItem(IN TCHAR *szFullFileName);
	HTREEITEM			LocateItem(const TCHAR *szParsingPath);
	HTREEITEM			LocateItem(LPITEMIDLIST pidlDirectory,BOOL bOnlyLocateVisibleItem);
	HTREEITEM			LocateItemByPath(TCHAR *szItemPath);
	HTREEITEM			LocateTVRootSubchild(TCHAR *szFullFileName);
	void					MonitorDrive(TCHAR *szDrive);
	void					RefreshAllIcons(void);
	void					RefreshNode(HTREEITEM hItem);
	void					RefreshTree(void);
	void					SelectItemRelativePos(const int iPosition);
	void					ToggleNode(HTREEITEM hItem);

	// Drag and Drop
	HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragLeave(void);
	HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	GiveFeedback(DWORD dwEffect);
	HRESULT _stdcall	QueryContinueDrag(BOOL fEscapePressed,DWORD gfrKeyState);

	// Inline public functions
	inline HTREEITEM GetRoot() const;
	inline void	RefreshSelectedNode(void);
	inline void	ToggleSelectedNode(void);


	// --- Public members ---
	int					m_iProcessing;
	HTREEITEM		m_hDragOverItem;
	BOOL				m_bDragging;


private:

	/* Message handlers. */
	LRESULT CALLBACK	OnNotify(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	LRESULT						OnSetCursor(void);

	void							AddDrive(TCHAR *szDrive);
	void							AddRoot(void);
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
	void			DirectoryAltered(void);
	void			DirectoryAlteredAddFile(TCHAR *szFullFileName);
	void			DirectoryAlteredRemoveFile(TCHAR *szFullFileName);
	void			DirectoryAlteredRenameFile(TCHAR *szFullFileName);
	void			DirectoryModified(DWORD dwAction,TCHAR *szFullFileName);

	/* Icons. */
	void			AddToIconFinderQueue(TVITEM *plvItem);
	void			EmptyIconFinderQueue(void);

	/* Item id's. */
	int				GenerateUniqueItemId(void);

	/* Drag and drop. */
	HRESULT		InitializeDragDropHelpers(void);
	void			RestoreState(void);
	DWORD			GetCurrentDragEffect(DWORD grfKeyState,DWORD dwCurrentEffect,POINTL *ptl);
	BOOL			CheckItemLocations(IDataObject *pDataObject,HTREEITEM hItem,int iDroppedItem);
	HRESULT		OnBeginDrag(int iItemId,DragTypes_t DragType);

	/* Icon refresh. */
	void			RefreshAllIconsInternal(HTREEITEM hFirstSibling);

	HTREEITEM	LocateExistingItem(TCHAR *szParsingPath);
	HTREEITEM	LocateExistingItem(LPITEMIDLIST pidlDirectory);
	void			MonitorAllDrives(void);
	HTREEITEM	DetermineItemSortedPosition(HTREEITEM hParent,TCHAR *szItem);

	// Inline private functions
	inline void RemoveItem(HTREEITEM hItem);


	/* ------ Internal state. ------ */

	/* Used to store the tree items as you enumerate them ready for sorting. */
	typedef struct
	{
		TCHAR		ItemName[MAX_PATH];
		int			iItemId;
	} ItemStore_t;

	typedef struct
	{
		TCHAR szFileName[MAX_PATH];
		DWORD dwAction;
	} AlteredFile_t;

	typedef struct
	{
		LPITEMIDLIST	pidl;
		LPITEMIDLIST	pridl;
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
	DragTypes_t			m_DragType;
	POINT				m_DragStartPos;

	/* Directory modification. */
	std::list<AlteredFile_t>	m_AlteredList;
	std::list<AlteredFile_t>	m_AlteredTrackingList;
	CRITICAL_SECTION	m_cs;
	TCHAR				m_szAlteredOldFileName[MAX_PATH];
	LPITEMIDLIST m_oldPidl;

	/* Hardware events. */
	std::list<DriveEvent_t>	m_pDriveList;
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