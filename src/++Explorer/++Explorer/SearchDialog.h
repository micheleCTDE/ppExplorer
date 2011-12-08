#ifndef SEARCHDIALOG_INCLUDED
#define SEARCHDIALOG_INCLUDED

#include <list>
#include <vector>
#include <string>
#include <regex>
#include <unordered_map>
#include "../Helper/AdvComboBox.h"
#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/FileContextMenuManager.h"
#include "../Helper/ReferenceCount.h"

#import <msxml3.dll> raw_interfaces_only

class Explorerplusplus;  // To access the main application class 
class CSearchDialog;

static enum SortMode_t
{
	SORT_NONE=0,
	SORT_NAME,
	SORT_TYPE,
	SORT_PATH,
	SORT_DATE_MODIFIED
};

/* Manages settings for the search dialog. */
class CSearchDialogPersistentSettings : public CDialogSettings
{
public:

	~CSearchDialogPersistentSettings();

	static CSearchDialogPersistentSettings &GetInstance();

protected:

	void			SaveExtraRegistrySettings(HKEY hKey);
	void			LoadExtraRegistrySettings(HKEY hKey);

	void			SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void			DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);
	void			LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode);

private:

	friend CSearchDialog;

	static const TCHAR SETTINGS_KEY[];

	struct ColumnInfo_t
	{
		SortMode_t SortMode;
		UINT uStringID;
		int iWidth;
	};

	CSearchDialogPersistentSettings();

	CSearchDialogPersistentSettings(const CSearchDialogPersistentSettings &);
	CSearchDialogPersistentSettings & operator=(const CSearchDialogPersistentSettings &);

	std::list<std::wstring>	m_SearchDirectories;
	std::list<std::wstring>	m_SearchPatterns;
	std::vector<ColumnInfo_t> m_Columns;
	BOOL m_bSearchSubFolders;
	BOOL m_bUseRegularExpressions;
	BOOL m_bCaseInsensitive;
	BOOL m_bUseStarFilenamePattern;
	BOOL m_bDirectory;
	BOOL m_bHidden;
	BOOL m_bReadOnly;
	BOOL m_bSystem;
};

class CSearch : public CReferenceCount
{
public:
	
	CSearch(HWND hDlg,TCHAR *szBaseDirectory,TCHAR *szPattern,DWORD dwAttributes,BOOL bUseRegularExpressions,
		    BOOL bCaseInsensitive,BOOL bSearchSubFolders, BOOL bUseStarFilenamePattern);
	~CSearch();

	void				StartSearching();
	void				StopSearching();

private:

	void				SearchDirectory(const TCHAR *szDirectory);
	void				SearchDirectoryInternal(const TCHAR *szSearchDirectory,std::list<std::wstring> *pSubFolderList);

	HWND				m_hDlg;

	TCHAR				m_szBaseDirectory[MAX_PATH*2];
	TCHAR				m_szSearchPattern[MAX_PATH + 2];
	DWORD				m_dwAttributes;
	BOOL				m_bUseRegularExpressions;
	BOOL				m_bCaseInsensitive;
	BOOL				m_bSearchSubFolders;
	BOOL				m_bUseStarFilenamePattern;

	std::wregex	m_rxPattern;

	CRITICAL_SECTION m_csStop;
	BOOL				m_bStopSearching;

	int					m_iFoldersFound;
	int					m_iFilesFound;
};

class CSearchDialog : public CBaseDialog, public IFileContextMenuExternal
{
public:

	static CSearchDialog* GetNewClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,TCHAR *szSearchDirectory,Explorerplusplus *pexpp);
	static CSearchDialog* GetExistingClassInstance();
	~CSearchDialog();

	/* IFileContextMenuExternal methods. */
	void			AddMenuEntries(LPITEMIDLIST pidlParent,const std::list<LPITEMIDLIST> &pidlItemList,DWORD_PTR dwData,HMENU hMenu);
	BOOL			HandleShellMenuItem(LPITEMIDLIST pidlParent,const std::list<LPITEMIDLIST> &pidlItemList,DWORD_PTR dwData,TCHAR *szCmd);
	void			HandleCustomMenuItem(LPITEMIDLIST pidlParent,const std::list<LPITEMIDLIST> &pidlItemList,int iCmd);

	/* Sorting methods. */
	int CALLBACK	SortResults(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK	SortResultsByName(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK	SortResultsByType(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK	SortResultsByPath(LPARAM lParam1,LPARAM lParam2);
	int CALLBACK	SortResultsByDateModified(LPARAM lParam1,LPARAM lParam2);

protected:

	BOOL	OnInitDialog();
	BOOL	OnTimer(int iTimerID);
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnNotify(NMHDR *pnmhdr);
	BOOL	OnClose();
	BOOL	OnNcDestroy();

	void	SaveState();
	void	OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam);
	void	GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);
	void	OnListRClick();

private:

	static const int SEARCH_PROCESSITEMS_TIMER_ID = 0;
	static const int SEARCH_PROCESSITEMS_TIMER_ELAPSED = 50;
	static const int SEARCH_MAX_ITEMS_BATCH_PROCESS = 100;

	static const int MENU_ID_OPEN_FILE_LOCATION = (MAX_SHELL_MENU_ID + 1);

	struct SearchedFileInfo_t
	{
		std::wstring FullFilename;  // including extension
		std::wstring Extension;
		WIN32_FILE_ATTRIBUTE_DATA FileAttributeData;
	};

	CSearchDialog(HINSTANCE hInstance,int iResource,HWND hParent,TCHAR *szSearchDirectory,Explorerplusplus *pexpp);

	void OnSearch();
	void UpdateListViewHeader();

	static CSearchDialog *s_pInstance; 
	TCHAR						m_szSearchDirectory[MAX_PATH];
	HICON						m_hDialogIcon;
	HICON						m_hDirectoryIcon;
	HICON						m_hDelHistoryIcon;
	BOOL						m_bSearching;
	BOOL						m_bStopSearching;
	TCHAR						m_szSearchButton[32];
	AdvComboBox			*m_pACBFilename;
	AdvComboBox			*m_pACBDirectory;

	CSearch				 *m_pSearch;

	/* Listview item information. */
	std::list<LPITEMIDLIST>	m_AwaitingSearchItems;
	std::unordered_map<int,SearchedFileInfo_t> m_SearchFilesMap;
	int	m_iInternalIndex;
	int	m_iPreviousSelectedColumn;
	BOOL m_bSetSearchTimer;
	bool m_bSortAscending;
	SortMode_t m_SortMode;
	HWND m_hListView;

	Explorerplusplus *m_pexpp;
	CSearchDialogPersistentSettings	*m_sdps;
};

#endif