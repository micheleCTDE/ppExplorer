#ifndef SEARCHDIALOG_INCLUDED
#define SEARCHDIALOG_INCLUDED

#include <list>
#include <vector>
#include <string>
#include <regex>
#include <unordered_map>
#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/ReferenceCount.h"
#include "../Helper/FileContextMenuManager.h"

#import <msxml3.dll> raw_interfaces_only

class CSearchDialog;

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

	CSearchDialogPersistentSettings();

	CSearchDialogPersistentSettings(const CSearchDialogPersistentSettings &);
	CSearchDialogPersistentSettings & operator=(const CSearchDialogPersistentSettings &);

	std::list<std::wstring>	m_SearchDirectories;
	std::list<std::wstring>	m_SearchPatterns;
	BOOL			m_bSearchSubFolders;
	BOOL			m_bUseRegularExpressions;
	BOOL			m_bCaseInsensitive;
	BOOL			m_bUseStarFilenamePattern;
	BOOL			m_bArchive;
	BOOL			m_bDirectory;
	BOOL			m_bHidden;
	BOOL			m_bReadOnly;
	BOOL			m_bSystem;

	/* Control size properties. */
	int				m_iColumnWidth0;
	int				m_iColumnWidth1;
	int				m_iColumnWidth2;
	int				m_iColumnWidth3;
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

	std::wregex			m_rxPattern;

	CRITICAL_SECTION	m_csStop;
	BOOL				m_bStopSearching;

	int					m_iFoldersFound;
	int					m_iFilesFound;
};

class CSearchDialog : public CBaseDialog, public IFileContextMenuExternal
{
public:

	CSearchDialog(HINSTANCE hInstance,int iResource,HWND hParent,TCHAR *szSearchDirectory,IExplorerplusplus *pexpp);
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

	static const int MIN_SHELL_MENU_ID = 1;
	static const int MAX_SHELL_MENU_ID = 1000;

	static const int MENU_ID_OPEN_FILE_LOCATION = (MAX_SHELL_MENU_ID + 1);

	/* Available search modes. */
	enum SortMode_t
	{
		SORT_NAME,
		SORT_TYPE,
		SORT_PATH,
		SORT_DATE_MODIFIED
	};

	struct ColumnInfo_t
	{
		SortMode_t	SearchMode;
	};

	struct SearchedFileInfo_t
	{
		std::wstring FullFilename;  // including extension
		std::wstring Extension;
		WIN32_FILE_ATTRIBUTE_DATA FileAttributeData;
	};

	void	OnSearch();

	TCHAR						m_szSearchDirectory[MAX_PATH];
	HICON						m_hDialogIcon;
	HICON						m_hDirectoryIcon;
	HICON						m_hDelHistoryIcon;
	BOOL						m_bSearching;
	BOOL						m_bStopSearching;
	TCHAR						m_szSearchButton[32];
	BOOL						m_bExit;

	/* Search data. */
	CSearch						*m_pSearch;

	/* Listview item information. */
	/* TODO: These are AWAITING search items. */
	std::list<LPITEMIDLIST>		m_SearchItems;
	std::unordered_map<int,SearchedFileInfo_t> m_SearchFilesMap;
	int							m_iInternalIndex;
	std::vector<ColumnInfo_t>	m_Columns;
	SortMode_t					m_SortMode;
	BOOL						m_bSortAscending;

	BOOL						m_bSetSearchTimer;

	IExplorerplusplus			*m_pexpp;

	CSearchDialogPersistentSettings	*m_sdps;
};

#endif