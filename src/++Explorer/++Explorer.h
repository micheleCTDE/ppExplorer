#ifndef EXPLORER_INCLUDED
#define EXPLORER_INCLUDED

#include <stack>
#include "../ShellBrowser/ShellBrowser.h"
#include "../Helper/Bookmark.h"
#include "../Helper/CustomMenu.h"
#include "../Helper/FileActionHandler.h"
#include "../Helper/FileContextMenuManager.h"
#include "../MyTreeView/MyTreeView.h"
#include "++Explorer_internal.h"
#include "PhoneDriver.h"


#define MAX_TABS									100
#define MENU_BOOKMARK_STARTPOS			3
#define MENU_BOOKMARK_STARTID		10000
#define MENU_BOOKMARK_ENDID			11000

/* Posted by the thread that asks a device for its free space. lParam is owned by the receiver. */
#define WM_USER_DEVICESPACE			(WM_APP+211)

/* Posted when a storage driver reports a change. lParam is a StorageChange_t, owned by the receiver. */
#define WM_USER_STORAGECHANGE		(WM_APP+212)

#define CBN_KEYDOWN					WM_APP+2

/* Private definitions. */
#define FROM_LISTVIEW				0
#define FROM_TREEVIEW				1
#define FROM_DRIVEBAR				2

#define MAX_BOOKMARKTOOLBAR_ITEMS	100

/* Dialog keys (relative to REG_DIALOGS_KEY). */
#define REG_ADDBOOKMARK_KEY				_T("AddBookmark")
#define REG_ORGANIZEBOOKMARKS_KEY	_T("OrganizeBookmarks")

#define TAB_WINDOW_HEIGHT				 24
#define DEFAULT_TREEVIEW_WIDTH	208

#define APP_TB_SEPARATOR_NAME		_T("Separator")


struct ClosedTabInfo_t
{
	std::shared_ptr<HistoryEntry_t> pPlace; // The folder the tab showed
};

struct DirectoryAltered_t
{
	int		iIndex;
	int		iFolderIndex;
	void	*pData;
};

struct ToolbarStatus_t // MICHELE : da inserire ToolbarInofrmation e flags
{
};


class Explorerplusplus : public IDropTarget, public IDropFilesCallback,public IFileContextMenuExternal
{
public:

	 Explorerplusplus(HWND);
	~Explorerplusplus();

	static bool LoadWindowPosition(WINDOWPLACEMENT *pwndpl);

	// Window/dialog procedures.
	LRESULT CALLBACK	WindowProcedure(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	ListViewSubclassProc(HWND ListView,UINT msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	ListViewEditProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	EditSubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	RebarSubclass(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	BookmarksToolbarSubclass(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	TabBackingProc(HWND hTabCtrl,UINT msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	TreeViewHolderProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	TabSubclassProc(HWND hTab,UINT msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	TreeViewSubclass(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	TreeViewEditProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	GeneralSettingsProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	BookmarkTabDlgProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	NewBookmarkFolderProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	OrganizeBookmarks(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	BookmarkPropertiesProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	BookmarkFolderPropertiesProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);
	INT_PTR CALLBACK	ApplicationButtonPropertiesProc(HWND hDlg,UINT Msg,WPARAM wParam,LPARAM lParam);

	/* Directory modification. */
	static void				DirectoryAlteredCallback(TCHAR *szFileName,DWORD dwAction,void *pData);
	static void				NewMenuInvokedCallback(void *pData);

	/* IUnknown methods. */
	HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
	ULONG __stdcall		AddRef();
	ULONG __stdcall		Release();

	/* Drop target handler. */
	HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
	HRESULT _stdcall	DragLeave();
	HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);

private:

	static const COLORREF	CF_COMPRESSED=RGB(0,0,255);
	static const COLORREF	CF_ENCRYPTED=RGB(0,128,0);

	enum MousewheelSource_t
	{
		MOUSEWHEEL_SOURCE_LISTVIEW,
		MOUSEWHEEL_SOURCE_TREEVIEW,
		MOUSEWHEEL_SOURCE_OTHER
	};

	class CBookmarkToolbarDrop : public IDropTarget
	{
	public:
		CBookmarkToolbarDrop(Explorerplusplus *pContainer);
		~CBookmarkToolbarDrop();

		/* IUnknown methods. */
		HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
		ULONG __stdcall		AddRef();
		ULONG __stdcall		Release();

		/* Drag and drop. */
		HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyStat,POINTL pt,DWORD *pdwEffect);
		HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
		HRESULT _stdcall	DragLeave();
		HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);

	private:
		int m_iRefCount;

		Explorerplusplus *m_pContainer;

		IDragSourceHelper *m_pDragSourceHelper;
		IDropTargetHelper *m_pDropTargetHelper;
		BOOL m_bAcceptData;

		HRESULT	InitializeDragDropHelpers();
	};

	class CApplicationToolbarDrop : public IDropTarget
	{
	public:
		CApplicationToolbarDrop(Explorerplusplus *pContainer);
		~CApplicationToolbarDrop();

		/* IUnknown methods. */
		HRESULT __stdcall	QueryInterface(REFIID iid,void **ppvObject);
		ULONG __stdcall		AddRef();
		ULONG __stdcall		Release();

		/* Drag and drop. */
		HRESULT _stdcall	DragEnter(IDataObject *pDataObject,DWORD grfKeyStat,POINTL pt,DWORD *pdwEffect);
		HRESULT _stdcall	DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect);
		HRESULT _stdcall	DragLeave();
		HRESULT _stdcall	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect);

	private:
		int m_iRefCount;
		Explorerplusplus *m_pContainer;

		/* Drag and drop. */
		IDragSourceHelper *	m_pDragSourceHelper;
		IDropTargetHelper *	m_pDropTargetHelper;
		BOOL m_bAcceptData;

		HRESULT	InitializeDragDropHelpers();
	};

	// Friend classes
	friend class CBookmarkToolbarDrop;
	friend class CApplicationToolbarDrop;
	friend class CDrivesToolbar;
	friend class CFilterDialog;
	friend class CSearchDialog;

	// Loading settings
	void LoadAllSettings();
	void LoadApplicationToolbar();
	void LoadBookmarks();
	void LoadBookmarksInternal(HKEY hBookmarks,void *ParentFolder);
	void LoadColorRules();
	void LoadColumn(HKEY hColumnsKey,TCHAR *szKeyName,std::list<Column_t> &Columns);
	void LoadDefaultColumns();
	void LoadGenericSettings();
	void LoadState();
	int	 LoadTabSettings();
	void LoadToolbarInformation();
	// Saving settings
	void SaveAllSettings();
	void SaveApplicationToolbar();
	void SaveBookmarks();
	void SaveBookmarksInternal(HKEY hKey,Bookmark_t *pBookmark,int count);
	void SaveColorRules();
	void SaveColumn(HKEY hColumnsKey,TCHAR *szKeyName,std::list<Column_t> *pColumns);
	void SaveDefaultColumns();
	void SaveGenericSettings();
	void SaveState();
	void SaveTabSettings();
	void SaveToolbarInformation();
	// Apppy settings
	void ApplyToolbarSettings();
	void SetDefaultValues();
	void LoadAddBookmarkState(HKEY hParentKey);
	void SaveAddBookmarkState(HKEY hParentKey);
	void LoadOrganizeBookmarksState(HKEY hParentKey);
	void SaveOrganizeBookmarksState(HKEY hParentKey);

	// Main window private message handlers
	LRESULT CALLBACK	CommandHandler(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	LRESULT CALLBACK	NotifyHandler(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);
	void					OnMenuCommand(WPARAM wParam,LPARAM lParam);
	BOOL					OnSize(int MainWindowWidth,int MainWindowHeight);
	int						OnClose();
	int						OnDestroy();
	void					OnCopyItemPath();
	void					OnCopyUniversalPaths();
	void					OnCopy(bool bCopy);
	void					OnRightClick(NMHDR *nmhdr);
	void					OnSetFileAttributes();
	void					OnShowFileProperties();
	void					OnWindowCreate();
	void					OnFileRename(WPARAM wParam);
	void					OnFileDelete();
	void					OnDirChanged(int iTabId);
	void					OnTabCtrlGetDispInfo(LPARAM lParam);
	void					OnDrawClipboard();
	void					OnChangeCBChain(WPARAM wParam,LPARAM lParam);
	void					OnSetFocus();
	HRESULT				OnDeviceChange(WPARAM wParam,LPARAM lParam);
	void					OnPortableDeviceChanged();
	void					OnStorageChange(LPARAM lParam);
	void					HandleDirectoryMonitoring(int iTabId);
	void					OnTbnDropDown(LPARAM lParam);
	void					OnTabMClick(WPARAM wParam,LPARAM lParam);
	void					OnDuplicateTab(const int iTab);
	BOOL					OnDrawItem(WPARAM wParam,LPARAM lParam);
	void					OnMainToolbarRClick();
	void					OnApplicationToolbarCommand(WPARAM wParam,LPARAM lParam);
	void					OnApplicationToolbarRClick();
	void					OnBookmarksToolbarCommand(WPARAM wParam,LPARAM lParam);
	void					OnBookmarksToolbarRClick(int iItem);
	void					OnPreviousWindow();
	void					OnNextWindow();
	HRESULT				BrowseFolder(const TCHAR *szPath,UINT wFlags,bool bOpenInNewTab =false,bool bSwitchToNewTab =false);
	HRESULT    BrowseFolder(LPITEMIDLIST pidlDirectory,UINT wFlags,bool bOpenInNewTab =false,bool bSwitchToNewTab =false);

	/* Like BrowseFolder(), for a folder that may have no PIDL (a folder of a device driver). */
	HRESULT    BrowsePlace(const HistoryEntry_t &Place,UINT wFlags,bool bOpenInNewTab =false,bool bSwitchToNewTab =false);

	/* True for the commands that cannot work in such a folder. */
	static bool    NeedsShellFolder(UINT uCommand);
	bool     IsCommandTargetInDevice() const;
	void					OnLockToolbars();
	void					OnCreateNewFolder();
	void					OnPaste();
	void					OnAppCommand(WPARAM wParam,LPARAM lParam);
	void					OnRefresh();
	void					OnIdaRClick();
	LRESULT				OnCustomDraw(LPARAM lParam);
	void					NavigateUp();
	void					NavigateToTreeRoot();

	/* ListView private message handlers. */
	void					OnListViewMButtonDown(WPARAM wParam,LPARAM lParam);
	void					OnListViewMButtonUp(WPARAM wParam,LPARAM lParam);
	LRESULT				OnListViewLButtonDown(WPARAM wParam,LPARAM lParam);
	void					OnListViewDoubleClick(NMHDR *nmhdr);
	void					OnListViewFileRename();
	void					OnListViewColumnClick(LPARAM lParam);
	LRESULT				OnListViewKeyDown(LPARAM lParam);
	void					OnListViewItemChanged(LPARAM lParam);
	HRESULT				OnListViewBeginDrag(LPARAM lParam,DragTypes_t DragType);
	BOOL					OnListViewBeginLabelEdit(LPARAM lParam);
	bool					OnListViewEndLabelEdit(LPARAM lParam);
	void					OnListViewGetDisplayInfo(LPARAM lParam);
	void					OnListViewFileDelete();
	void					DeleteDeviceItems(const std::list<LPITEMIDLIST> &pidlList);
	void					OnListViewRClick(HWND hParent,POINT *pCursorPos);
	void					OnListViewBackgroundRClick(POINT *pCursorPos);
	void					OnNewMenuInvoked();
	void					OnListViewItemRClick(POINT *pCursorPos);
	void					OnListViewShowFileProperties();
	void					OnListViewCopyItemPath();
	void					OnListViewCopyUniversalPaths();
	void					OnListViewSetFileAttributes();
	void					OnListViewPaste();
	void					ClearCutDeviceState();
	bool					IsPasteIntoCutSource(LPCITEMIDLIST pidlDestination);
	void					OnDeviceCutPasted();
	bool					PasteFromContextMenu(LPITEMIDLIST pidlDestination);

	/* TreeView private message handlers. */
	void					OnTreeViewFileRename();
	void					OnTreeViewFileDelete();
	void					OnTreeViewClick();
	void					OnTreeViewRightClick(WPARAM wParam,LPARAM lParam);
	void					OnTreeViewShowFileProperties();
	BOOL					OnTreeViewItemExpanding(LPARAM lParam);
	void					OnTreeViewSelChanged(LPARAM lParam);
	int						OnTreeViewBeginLabelEdit(LPARAM lParam);
	int						OnTreeViewEndLabelEdit(LPARAM lParam);
	LRESULT				OnTreeViewKeyDown(LPARAM lParam);
	void					OnTreeViewCopyItemPath();
	void					OnTreeViewCopy(bool bCopy);
	void					OnTreeViewSetFileAttributes();
	void					OnTreeViewCopyUniversalPaths();
	void					OnTreeViewPaste();

	// Toolbar private message handlers
	void					OnTBGetInfoTip(LPARAM lParam);

	// Tab control private message handlers
	void					OnTabCtrlLButtonDown(WPARAM wParam,LPARAM lParam);
	void					OnTabCtrlLButtonUp();
	void					OnTabCtrlMouseMove(WPARAM wParam,LPARAM lParam);
	void					OnTabCtrlRButtonUp(WPARAM wParam,LPARAM lParam);
	void					ProcessTabCommand(UINT uMenuID,int iTabHit);
	void					SetTabIcon(int iIndex,int iTabId,LPITEMIDLIST pidlDirectory);

	/* Holder window private message handlers. */
	LRESULT CALLBACK	TreeViewHolderWindowNotifyHandler(LPARAM lParam);
	void					OnTreeViewHolderWindowTimer();
	std::shared_ptr<HistoryEntry_t>	GetTreeDevicePlace(HTREEITEM hItem) const;

	/* Tabs. */
	void					SelectTab(const int iTabNum, const bool bUpdateState);
	void					SelectAdjacentTab(const bool bNextTab);
	HRESULT				CreateNewTab(TCHAR *TabDirectory,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex);
	HRESULT    CreateNewTab(LPITEMIDLIST pidlDirectory,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex);
	HRESULT    CreateLocationTab(const HistoryEntry_t &Place,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex);
	HRESULT    CreateTab(LPITEMIDLIST pidlDirectory,const HistoryEntry_t *pPlace,InitialSettings_t *pSettings,BOOL bSwitchToNewTab,int *pTabObjectIndex);
	void					InsertNewTab(LPITEMIDLIST pidlDirectory,int iNewTabIndex,int iTabId);
	void					CloseTab(const int TabNum);
	void					RestoreTabs();
	void					RefreshTab(int iTabId);
	void					RefreshAllTabs();
	void					OpenParentInNewTab(const int iTab);
	void					ReopenClosedTab();
	void					CreateNewDefaultTab();
	void					DuplicateTab(int iTabInternal);

	/* Drag and drop. */
	void					OnDropFile(const std::list<std::wstring> &PastedFileList,POINT *ppt);

	/* Menus. */
	void					SetProgramMenuItemStates(HMENU hProgramMenu);

	/* Columns. */
	void SetDefaultColumns();

	/* Application toolbar. */
	void					InitializeApplicationToolbar();
	void					ApplicationToolbarNewButton();
	ApplicationButton_t		*ApplicationToolbarAddItem(TCHAR *szName,TCHAR *szCommand,TCHAR *szParameters,bool bShowNameOnToolbar);
	void					ApplicationToolbarAddButtonToToolbar(ApplicationButton_t *pab);
	void					ApplicationToolbarRefreshButton(int iItem);
	void					ApplicationToolbarOpenItem(int iItem,TCHAR *szDroppedParameters);
	void					ApplicationToolbarDeleteItem(int iItem);
	void					ApplicationToolbarShowItemProperties(int iItem);
	void					ApplicationToolbarDecodeParameters(TCHAR *&szDestBuf,int &iDestBufLgh,const TCHAR *szParameters,const TCHAR *szDroppedParameters);

	// Customize colors
	std::vector<ColorRule_t> m_ColorRuleList;

	/* Application button properties dialog. */
	void					OnApplicationButtonPropertiesInit(HWND hDlg);
	void					OnApplicationButtonPropertiesOk(HWND hDlg);
	void					OnApplicationToolbarCommandButton(HWND hDlg);

	/* Control creation. */
	HWND					CreateListView(HWND hParent,DWORD Style);
	void					CreateMainControls();
	void					CreateFolderControls();
	void					CreateMainToolbar();
	void					CreateAddressBar();
	void					CreateBookmarksToolbar();
	void					CreateApplicationToolbar();
	void					CreateTabBacking();

	/* Main toolbars. */
	void					InitializeMainToolbars();

	/* Window state update. */
	void					UpdateWindowStates();
	void					HandleMainWindowText();
	void					HandleAddressBarTitle();
	void					HandleTabCtrlRange();
	void					HandleTabText(int iTab,int iTabId);
	void					HandleTreeViewSelection();
	void					SetStatusBarParts(int width);
	void					ResizeWindows();
	void					SetListViewInitialPosition(HWND hListView);
	void					AdjustFolderPanePosition();
	void					UpdateMainTBButtonStates();
	HRESULT				HandleStatusText();
	void				UpdateLoadingIndicator();

	/* Tab ID's. */
	void					InitializeTabMap();
	void					ReleaseTabId(const int iTabId);
	int						GenerateUniqueTabId();

	/* File operations. */
	void GotoFolder(int FolderCSIDL);
	void OpenAllSelectedItems();
	void OpenListViewItem(int iItem,bool bOpenInNewTab);
	void OpenItem(TCHAR *szItem,bool bOpenInNewTab);
	void OpenItem(LPITEMIDLIST pidlItem,bool bOpenInNewTab);
	void OpenFileItem(LPITEMIDLIST pidlItem,TCHAR *szParameters);
	void OnListViewCopy(bool bCopy);
	HRESULT				ShowMultipleFileProperties(LPITEMIDLIST pidlDirectory,LPCITEMIDLIST *ppidl,int nFiles);
	HRESULT				ExecuteActionFromContextMenu(LPITEMIDLIST pidlDirectory,LPCITEMIDLIST *ppidl,int nFiles,TCHAR *szAction,DWORD fMask);

	/* File context menu. */
	void					AddMenuEntries(CFCMIdlList& idlList,DWORD_PTR dwData,HMENU hMenu);
	BOOL					HandleShellMenuItem(CFCMIdlList& idlList,DWORD_PTR dwData,TCHAR *szCmd);
	void					HandleCustomMenuItem(CFCMIdlList& idlList,int iCmd);

	/* Listview selection file tests. */
	void					BuildListViewFileSelectionList(HWND hListView,std::list<std::wstring> *pFileSelectionList);
	int						HighlightSimilarFiles(HWND ListView);
	HRESULT				TestListViewSelectionAttributes(SFGAOF *pItemAttributes);
	HRESULT				TestTreeViewSelectionAttributes(SFGAOF *pItemAttributes);	
	HRESULT				GetSelectionAttributes(SFGAOF *pItemAttributes);
	bool					IsRenamePossible();
	bool					IsDeletionPossible();
	bool					CanShowFileProperties();
	bool					CanCutOrCopySelection();
	bool					AreAllSelectedFilesReal();
	bool					CanPaste();

	/* Tab drag and drop. */
	void					GetSourceFileName(IDataObject *pDataObject);
	BOOL					CheckItemLocations(int iTabId);

	/* Add bookmark dialog. */
	void					OnAddBookmarkInit(HWND hDlg,LPARAM lParam);
	void					OnAddBookmarkOk(HWND hDlg);
	void					OnAddBookmarkNewFolder(HWND hDlg);
	int						LocateBookmarkInComboBox(HWND hComboBox,void *pBookmarkHandle);
	void					InsertFolderItemsIntoComboBox(HWND hCreateIn,Bookmark_t *pBookmark);
	void					InsertFolderItemsIntoComboBoxInternal(HWND hCreateIn,Bookmark_t *pBookmark,int iIndent,int iBookmarkFolderItem);
	void					AddBookmarkSaveState(HWND hDlg);

	/* New bookmark folder dialog. */
	void					OnNewBookmarkFolderInit(HWND hDlg);
	void					OnNewBookmarkFolderOk(HWND hDlg);

	/* Bookmarks organization dialog. */
	void					OnOrganizeBookmarksInit(HWND hDlg);
	void					OrganizeBookmarksMove(HWND hDlg,BOOL bUp);
	void					OnOrganizeBookmarksDelete(HWND hDlg);
	void					OnOrganizeBookmarksOk(HWND hDlg);
	void					OnOrganizeBookmarksProperties(HWND hDlg);
	void					OnOrganizeBookmarksDoubleClick(HWND hDlg,LPARAM lParam);
	void					OnOrganizeBookmarksRightClick(HWND hDlg,LPARAM lParam);
	void					OrganizeBookmarksRefreshItem(HWND hDlg,int iItem);
	void					OnOrganizeBookmarksTvnSelChanged(HWND hDlg,LPARAM lParam);
	void					OnOrganizeBookmarksInitMenu(HWND hDlg,WPARAM wParam);
	void					OnOrganizeBookmarksShowOnToolbar(HWND hDlg);
	void					OnOrganizeBookmarksOpen(HWND hDlg,bool bOpenInNewTab);
	void					ShowBookmarkProperties(HWND hDlg,HWND hListView,int iItem);
	void					InsertBookmarksIntoTreeView(HWND hTreeView,HTREEITEM hParent,Bookmark_t *pBookmark);
	void					InsertBookmarksIntoTreeViewInternal(HWND hTreeView,HTREEITEM hParent,Bookmark_t *pBookmark);
	void					InsertBookmarkFolderItemsIntoTreeView(HWND hFolders,HTREEITEM hParent,Bookmark_t *pBookmark);
	void					InsertBookmarksIntoListView(HWND hBookmarks,Bookmark_t *pBookmark);
	void					InitializeBookmarkToolbarMap();
	int						GenerateUniqueBookmarkToolbarId();
	void					GetBookmarkMenuItemDirectory(HMENU hMenu,int iBookmarkId,TCHAR *szDirectory,UINT uBufSize);
	void					OrganizeBookmarksTrackInTreeView(HWND hDlg,void *pBookmarkHandle);
	void					OrganizeBookmarksSaveState(HWND hDlg);

	/* Bookmark properties dialog. */
	void					OnBookmarkPropertiesInit(HWND hDlg,LPARAM lParam);
	void					OnBookmarkPropertiesOk(HWND hDlg);

	/* Bookmark folder properties dialog. */
	void					OnBookmarkFolderPropertiesInit(HWND hDlg,LPARAM lParam);
	void					OnBookmarkFolderPropertiesOk(HWND hDlg);

	// Helper functions for the bookmark toolbar
	void BookmarkToolbarOpenItem(int iItem,bool bOpenInNewTab);
	void BookmarkToolbarDeleteItem(int iItem);
	void BookmarkToolbarShowItemProperties(int iItem);
	void BookmarkToolbarNewBookmark(int iItem);
	void BookmarkToolbarNewFolder(int iItem);
	void RemoveItemFromBookmarksToolbar(void *pBookmarkHandle);
	void RemoveAllItemFromBookmarksToolbar();

	/* Columns. */
	int						LookupColumnNameStringIndex(int iColumnId);

	// Bookmarks
	void InsertBookmarkToolbarButtons();
	void InsertToolbarButtonsInternal(Bookmark_t *pBookmark);
	void InsertBookmarkIntoToolbar(Bookmark_t *pBookmark,int id);
	void UpdateToolbarButton(Bookmark_t *pBookmark);

	/* Bookmark handling. */
	HRESULT	ExpandAndBrowsePath(TCHAR *szPath,bool bOpenInNewTab,bool bSwitchToNewTab);
	void					InsertBookmarksIntoMenu();
	void					InsertBookmarksIntoMenuInternal(HMENU hMenu,Bookmark_t *pBookmark,int iStartPos,int iStartId);
	void					InsertBookmarksIntoMenuInternal(HMENU hMenu,Bookmark_t *pBookmark,int iStartPos);
	void					RemoveAllBookmarksFromMenu();
	BOOL					DeleteBookmarkSafe(HWND hwnd,void *pBookmarkHandle);

	/* Filtering. */
	void					ToggleFilterStatus();
	void					ApplyFilterToActiveTab(bool bFilterStatus);

	/* Miscellaneous. */
	void					OnShowOptions();
	void					SetMenuItemBitmap(HMENU hMenu,UINT ItemID,int iBitmap);
	void					SetMenuOwnerDraw(HMENU hMenu);
	void					SetMenuOwnerDrawInternal(HMENU hMenu,int nMenus);
	void					SetMenuItemOwnerDrawn(HMENU hMenu,int iItem);
	void					CreateStatusBar();
	void					InitializeTabs();
	void					AddDefaultTabIcons(HIMAGELIST himlTab);
	void					InitializeMenus();
	void					SetGoMenuName(HMENU hMenu,UINT uMenuID,UINT csidl);
	bool					CreateDriveFreeSpaceString(TCHAR *szPath,TCHAR *szBuffer,int nBuffer);
	bool					CreateDeviceFreeSpaceString(TCHAR *szBuffer,int nBuffer);
	static void		FormatFreeSpaceString(ULONGLONG ullTotal,ULONGLONG ullFree,TCHAR *szBuffer,int nBuffer);
	void					OnDeviceSpace(LPARAM lParam);
	bool					CheckItemSelection();
	void					ShowMainRebarBand(HWND hwnd,BOOL bShow);
	BOOL					OnMouseWheel(MousewheelSource_t MousewheelSource,WPARAM wParam,LPARAM lParam);
	HMENU					CreateRebarHistoryMenu(BOOL bBack);

	// Private Inline functions
	inline void	RefreshCurrentTab();


	//       Internal state
	int m_iRefCount;
	HWND m_hContainer;
	HDEVNOTIFY m_hPortableDevNotify;		// Notifications for portable devices (phones)
	HWND m_hStatusBar;
	HWND m_hLoadingProgress;

	/* Free space of the device folder shown in the status bar, as last read, and the folder being asked about. */
	LPITEMIDLIST	m_pidlDeviceSpace;
	LPITEMIDLIST	m_pidlDeviceSpacePending;
	std::wstring	m_strDeviceSpace;			// The same two for a storage of a device driver, which has no PIDL
	std::wstring	m_strDeviceSpacePending;
	bool					m_bDeviceSpaceKnown;
	ULONGLONG			m_ullDeviceTotal;
	ULONGLONG			m_ullDeviceFree;
	DWORD					m_dwDeviceSpaceTick;
	HWND m_hMainRebar;
	HWND m_hTabCtrl;
	HWND m_hTreeView;
	HWND m_hHolder;
	HWND m_hAddressBar;
	std::wstring m_strAddressBarTitle;
	HWND m_hMainToolbar;
	HWND m_hListView[MAX_TABS];
	HWND m_hTabBacking;
	HWND m_hBookmarksToolbar;
	HWND m_hApplicationToolbar;

	CShellBrowser				*m_pShellBrowser[MAX_TABS];
	CShellBrowser				*m_pActiveShellBrowser;
	CDirectoryMonitor *m_pDirMon;
	CMyTreeView				*m_pMyTreeView;
	CBookmark					 m_Bookmark;
	CCustomMenu				*m_pCustomMenu;
	HANDLE						 m_hIconThread;
	HANDLE						 m_hTreeViewIconThread;

	HWND					m_hActiveListView;
	HWND					m_hLastActiveWindow;
	HWND					m_hNextClipboardViewer;
	LPITEMIDLIST	m_pidlDirectory;
	HMENU					m_hBookmarksMenu;
	HMENU					m_hTabRightClickMenu;
	HMENU					m_hToolbarRightClickMenu;
	HMENU					m_hBookmarksRightClickMenu;
	HMENU					m_hApplicationRightClickMenu;
	TCHAR					m_CurrentDirectory[MAX_PATH];
	BOOL					m_bTreeViewRightClick;
	bool					m_bSelectingTreeViewDirectory;
	BOOL					m_bTreeViewOpenInNewTab;
	unsigned int	m_TreeViewWidth;
	bool					m_bTabsMap[MAX_TABS];
	int						m_iCurrTabNum;								// Tab number within backing control
	int						m_iCurrTabId;									// Internal tab id (for memory structures)
	std::stack<ClosedTabInfo_t>	m_ClosedTabs; 
	int						m_iLastSelectedTab;
	std::list<int> m_TabIdHistory;							// Use tab id

	/* User options variables. */
	bool m_bLockToolbars;
	bool m_bShowAddressBar;
	bool m_bShowApplicationToolbar;
	bool m_bShowBookmarksToolbar;
	bool m_bShowDrivesToolbar;
	bool m_bShowMainToolbar;
	bool m_bShowFolders;
	bool m_bSynchronizeTreeviewUNCPath;
	ReplaceExplorerModes_t	m_ReplaceExplorerMode;

	/* Temporary, while the new phone code is being written: read at startup from the registry, and never saved. */
	bool m_bUseAndroidDriver;

	/* Only started if m_bUseAndroidDriver is set. */
	CPhoneDriver			m_PhoneDriver;

	/* A folder of a phone typed into the location bar. NULL if the text does not name one. */
	std::shared_ptr<HistoryEntry_t>	QueryTypedDeviceFolder(const std::wstring &strInput) const;

	/* Undo support. */
	CFileActionHandler		m_FileActionHandler;

	/* Main toolbars. */
	REBARBANDINFO			m_ToolbarInformation[NUM_MAIN_TOOLBARS];
	HIMAGELIST				m_himlToolbarSmall;

	/* Bookmark toolbar. */
	UINT					m_uBookmarkToolbarMap[MAX_BOOKMARKTOOLBAR_ITEMS];
	int						m_iSelectedRClick;

	CDrivesToolbar *m_pDrivesToolbar;			// Drives toolbar

	/* Application toolbar. */
	ApplicationButton_t	*m_pAppButtons;
	ApplicationButton_t	*m_pAppButtonSelected;
	int	m_nAppButtons;
	int	m_iAppIdOffset;
	HICON	m_hAppPropMoreIcon;
	BOOL m_bAppTBNewButton;

	/* Default columns. */
	std::list<Column_t> m_RealFolderColumnList;
	std::list<Column_t>	m_MyComputerColumnList;
	std::list<Column_t>	m_PrintersColumnList;
	std::list<Column_t>	m_OthersColumnList;

	/* ListView selection. */
	bool m_bSelectingItems;
	BOOL m_bSelectionFromNowhere;
	int	m_nSelected;
	int	m_ListViewMButtonItem;

	/* Copy/cut. */
	IDataObject	*m_pClipboardDataObject;
	HTREEITEM	m_hCutTreeViewItem;

	/* Drag and drop. */
	BOOL m_bDragging;
	BOOL m_bDragAllowed;

	/* Rename support. */
	/* -- Listview  -- */
	BOOL					m_bListViewRenaming;
	int						m_iItemEditing;

	/* -- Treeview  -- */
	BOOL					m_bTreeViewRenaming;
	TCHAR					m_OldTreeViewFileName[MAX_PATH];

	/* -- ListView/Treeview shared variables -- */
	BOOL					m_bRenamingBeginRename;
	int						m_RenamingEditingStage;

	// Tab drag support
	BOOL					m_bTabBeenDragged;
	RECT					m_rcDraggedTab;
	int						m_iTabMenuItem;

	/* Tab drop target. */
	IDragSourceHelper *m_pDragSourceHelper;
	IDropTargetHelper *m_pDropTargetHelper;
	TCHAR					m_pszSource[MAX_PATH];
	DragTypes_t		m_DragType;
	BOOL					m_bDataAccept;
	int						m_iTabDragTab;

	/* Add bookmark dialog. */
	BOOL					m_bAddBookmarkDlgStateSaved;
	POINT					m_ptAddBookmark;

	/* Organize bookmarks dialog. */
	BOOL					m_bOrganizeBookmarksDlgStateSaved;
	POINT					m_ptOrganizeBookmarks;

	/* Cut items data. */
	std::list<std::wstring>	m_CutFileNameList;
	int						m_iCutTabInternal;
	bool					m_bCutFromDevice;			// The cut items are inside a device (for example, a phone)
	LPITEMIDLIST			m_pidlCutDeviceDirectory;	// The folder those items were cut from
	std::list<LPITEMIDLIST>	m_CutDeviceFolderList;		// The cut items that are folders, which are taken out of the tree after a paste

	/* Mousewheel. */
	int						m_zDeltaTotal;
};

// Inline functions
inline void Explorerplusplus::RefreshCurrentTab()
{
	RefreshTab(m_iCurrTabId);
}


#endif