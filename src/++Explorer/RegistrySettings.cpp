#include "stdafx.h"
#include "../Helper/DiskListing.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "++Explorer.h"
#include "ColorRuleDialog.h"
#include "CustomizeColorsDialog.h"
#include "FilterDialog.h"
#include "SplitFileDialog.h"
#include "DestroyFilesDialog.h"
#include "MassRenameDialog.h"
#include "MergeFilesDialog.h"
#include "SearchDialog.h"
#include "SetFileAttributesDialog.h"

// Registry keys used to store program settings
#define REG_MAIN_KEY					_T("Software\\++Explorer")
#define REG_SETTINGS_KEY			_T("Software\\++Explorer\\Settings")
#define REG_BOOKMARKS_KEY			_T("Software\\++Explorer\\Bookmarks")
#define REG_TABS_KEY					_T("Software\\++Explorer\\Tabs")
#define REG_TOOLBARS_KEY			_T("Software\\++Explorer\\Toolbars")
#define REG_COLUMNS_KEY				_T("Software\\++Explorer\\DefaultColumns")
#define REG_APPLICATIONS_KEY	_T("Software\\++Explorer\\ApplicationToolbar")
#define REG_DIALOGS_KEY				_T("Software\\++Explorer\\Dialogs")
#define REG_COLORS_KEY				_T("Software\\++Explorer\\ColorRules")

extern DWORD g_Language;

bool IsListedInThisPC(LPCITEMIDLIST pidlDrives,LPCITEMIDLIST pidlFolder);

/* Returns true if the folder is inside a device (a phone) shown below This PC. Such folders have no file system path. */
static bool IsInsideDevice(LPCITEMIDLIST pidlDrives,LPCITEMIDLIST pidlFolder)
{
	TCHAR szPath[MAX_PATH];
	return (ILIsParent(pidlDrives,pidlFolder,FALSE) && !SHGetPathFromIDList(pidlFolder,szPath));
}

bool Explorerplusplus::LoadWindowPosition(WINDOWPLACEMENT *pwndpl)
{
	HKEY hSettingsKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_SETTINGS_KEY,0,KEY_READ,&hSettingsKey)==ERROR_SUCCESS)
	{
		DWORD dwSize=sizeof(WINDOWPLACEMENT);
		RegQueryValueEx(hSettingsKey,_T("Position"),NULL,NULL,(LPBYTE)pwndpl,&dwSize);
		if (dwSize==sizeof(WINDOWPLACEMENT) &&	pwndpl->length==sizeof(WINDOWPLACEMENT))
			return true;
	}
	return false;
}

void Explorerplusplus::SaveGenericSettings()
{
	HKEY hSettingsKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_SETTINGS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hSettingsKey,&Disposition)==ERROR_SUCCESS)
	{
		// Window position
		WINDOWPLACEMENT wndpl;
		wndpl.length=sizeof(WINDOWPLACEMENT);
		GetWindowPlacement(m_hContainer,&wndpl);
		RegSetValueEx(hSettingsKey,_T("Position"),0,REG_BINARY,(LPBYTE)&wndpl,sizeof(wndpl));

		/* User settings. */
		NRegistrySettings::SaveBool(hSettingsKey,_T("LockToolbars"),m_bLockToolbars);
		NRegistrySettings::SaveBool(hSettingsKey,_T("ShowAddressBar"),m_bShowAddressBar);
		NRegistrySettings::SaveBool(hSettingsKey,_T("ShowApplicationToolbar"),m_bShowApplicationToolbar);
		NRegistrySettings::SaveBool(hSettingsKey,_T("ShowBookmarksToolbar"),m_bShowBookmarksToolbar);
		NRegistrySettings::SaveBool(hSettingsKey,_T("ShowDrivesToolbar"),m_bShowDrivesToolbar);
		NRegistrySettings::SaveBool(hSettingsKey,_T("ShowMainToolbar"),m_bShowMainToolbar);
		NRegistrySettings::SaveBool(hSettingsKey,_T("ShowFolders"),m_bShowFolders);
		NRegistrySettings::SaveBool(hSettingsKey,_T("SynchronizeTreeviewUNCPath"),m_bSynchronizeTreeviewUNCPath);
		NRegistrySettings::SaveDword(hSettingsKey,_T("LastSelectedTab"),m_iLastSelectedTab);
		NRegistrySettings::SaveDword(hSettingsKey,_T("TreeViewWidth"),m_TreeViewWidth);
		NRegistrySettings::SaveDword(hSettingsKey,_T("ReplaceExplorerMode"),m_ReplaceExplorerMode);
		RegCloseKey(hSettingsKey);
	}
}

void Explorerplusplus::LoadGenericSettings()
{
	HKEY hSettingsKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_SETTINGS_KEY,0,KEY_READ,&hSettingsKey)==ERROR_SUCCESS)
	{
		m_bLockToolbars=NRegistrySettings::ReadBool(hSettingsKey,_T("LockToolbars"));
		m_bShowAddressBar=NRegistrySettings::ReadBool(hSettingsKey,_T("ShowAddressBar"));
		m_bShowApplicationToolbar=NRegistrySettings::ReadBool(hSettingsKey,_T("ShowApplicationToolbar"));
		m_bShowBookmarksToolbar=NRegistrySettings::ReadBool(hSettingsKey,_T("ShowBookmarksToolbar"));
		m_bShowDrivesToolbar=NRegistrySettings::ReadBool(hSettingsKey,_T("ShowDrivesToolbar"));
		m_bShowMainToolbar=NRegistrySettings::ReadBool(hSettingsKey,_T("ShowMainToolbar"));
		m_bShowFolders=NRegistrySettings::ReadBool(hSettingsKey,_T("ShowFolders"));
		m_bSynchronizeTreeviewUNCPath=NRegistrySettings::ReadBool(hSettingsKey,_T("SynchronizeTreeviewUNCPath"));
		NRegistrySettings::ReadDword(hSettingsKey,_T("LastSelectedTab"),(LPDWORD)&m_iLastSelectedTab);
		NRegistrySettings::ReadDword(hSettingsKey,_T("TreeViewWidth"),(LPDWORD)&m_TreeViewWidth);
		NRegistrySettings::ReadDword(hSettingsKey,_T("ReplaceExplorerMode"),(LPDWORD)&m_ReplaceExplorerMode);
		m_bUseAndroidDriver=NRegistrySettings::ReadBool(hSettingsKey,_T("UseAndroidDriver"));
		RegCloseKey(hSettingsKey);
	}
}

void DeleteKey(HKEY hKey)
{
	DWORD	nSubKeys;
	if (RegQueryInfoKey(hKey,NULL,NULL,NULL,&nSubKeys,NULL,NULL,NULL,NULL,NULL,NULL,NULL)==ERROR_SUCCESS)
	{
		for (int i=nSubKeys-1; i>=0; i--)
		{
			TCHAR	lpName[512];
			DWORD dwName=SIZEOF_ARRAY(lpName);
			if (RegEnumKeyEx(hKey,i,lpName,&dwName,0,NULL,NULL,NULL)==ERROR_SUCCESS)
			{
				HKEY	hChildKey;
				DWORD	nChildSubKeys;
				DWORD	Disposition;
				if (RegCreateKeyEx(hKey,lpName,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE|KEY_ENUMERATE_SUB_KEYS|KEY_QUERY_VALUE|DELETE,NULL,
					  &hChildKey,&Disposition)==ERROR_SUCCESS)
				{
					RegQueryInfoKey(hChildKey,NULL,NULL,NULL,&nChildSubKeys,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
					if (nChildSubKeys)
						DeleteKey(hChildKey);
					RegCloseKey(hChildKey);
					RegDeleteKey(hKey,lpName);
				}
			}
		}
	}
}

void Explorerplusplus::SaveBookmarks()
{
	SHDeleteKey(HKEY_CURRENT_USER,REG_BOOKMARKS_KEY);
	HKEY hBookmarksKey;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_BOOKMARKS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hBookmarksKey,NULL)==ERROR_SUCCESS)
	{
		Bookmark_t RootBookmark,FirstChild;
		m_Bookmark.GetRoot(&RootBookmark);
		if (m_Bookmark.GetChild(&RootBookmark,&FirstChild))
			SaveBookmarksInternal(hBookmarksKey,&FirstChild,0);
		RegCloseKey(hBookmarksKey);
	}
}

void Explorerplusplus::SaveBookmarksInternal(HKEY hKey,Bookmark_t *pBookmark,int count)
{
	HKEY		hKeyChild;
	Bookmark_t	FirstChild;
	Bookmark_t	SiblingBookmark;
	TCHAR		szKeyName[32];
	LONG		ReturnValue;

	StringCchPrintf(szKeyName,SIZEOF_ARRAY(szKeyName),_T("%03d"),count);
	ReturnValue=RegCreateKeyEx(hKey,szKeyName,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKeyChild,NULL);

	NRegistrySettings::SaveString(hKeyChild,_T("Name"),pBookmark->szItemName);
	NRegistrySettings::SaveDword(hKeyChild,_T("Type"),pBookmark->Type);
	NRegistrySettings::SaveBool(hKeyChild,_T("ShowOnBookmarksToolbar"),pBookmark->bShowOnToolbar);

	count++;

	if (pBookmark->Type==BOOKMARK_TYPE_BOOKMARK)
		NRegistrySettings::SaveString(hKeyChild,_T("Location"),pBookmark->szLocation);
	
	if (pBookmark->Type==BOOKMARK_TYPE_FOLDER)
	{
		if (m_Bookmark.GetChild(pBookmark,&FirstChild))
			SaveBookmarksInternal(hKeyChild,&FirstChild,0);
	}
	RegCloseKey(hKeyChild);

	if (m_Bookmark.GetNextBookmarkSibling(pBookmark,&SiblingBookmark))
		SaveBookmarksInternal(hKey,&SiblingBookmark,count);

	return;
}

void Explorerplusplus::LoadBookmarks()
{
	HKEY hBookmarksKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_BOOKMARKS_KEY,0,KEY_READ,&hBookmarksKey)==ERROR_SUCCESS)
	{
		Bookmark_t RootBookmark;
		m_Bookmark.GetRoot(&RootBookmark);
		LoadBookmarksInternal(hBookmarksKey,RootBookmark.pHandle);
		RegCloseKey(hBookmarksKey);
	}
}

void Explorerplusplus::LoadBookmarksInternal(HKEY hBookmarks,void *ParentFolder)
{
	int i=0;
	LONG res;
	do
	{
		TCHAR	szKeyName[256];
		StringCchPrintf(szKeyName,SIZEOF_ARRAY(szKeyName),_T("%03d"),i);
		HKEY hKeyChild;
		res=RegOpenKeyEx(hBookmarks,szKeyName,0,KEY_READ,&hKeyChild);
		if (res==ERROR_SUCCESS)
		{
			Bookmark_t NewBookmark;
			LONG lType=NRegistrySettings::ReadDword(hKeyChild,_T("Type"),(LPDWORD)&NewBookmark.Type);
			LONG lName=NRegistrySettings::ReadString(hKeyChild,_T("Name"),NewBookmark.szItemName,SIZEOF_ARRAY(NewBookmark.szItemName));
			NewBookmark.bShowOnToolbar=NRegistrySettings::ReadBool(hKeyChild,_T("ShowOnBookmarksToolbar"));
			if (lType==ERROR_SUCCESS && lName==ERROR_SUCCESS)
			{
				if (NewBookmark.Type==BOOKMARK_TYPE_FOLDER)
				{
					m_Bookmark.CreateNewBookmark(ParentFolder,&NewBookmark);
					LoadBookmarksInternal(hKeyChild,NewBookmark.pHandle);
				}
				else
				{
					NRegistrySettings::ReadString(hKeyChild,_T("Location"),NewBookmark.szLocation,SIZEOF_ARRAY(NewBookmark.szLocation));
					m_Bookmark.CreateNewBookmark(ParentFolder,&NewBookmark);
				}
			}
			RegCloseKey(hKeyChild);
			i++;
		}
	} while (res==ERROR_SUCCESS);
}

/* A saved tab holds the PIDL of its folder, and also its location if it has one. The PIDL is used when there is one, since it
keeps the way the folder was reached (through a library or the Desktop, for example). */
static void SaveTabLocation(HKEY hTabKey,const NStorage::Location_t &Location)
{
	if (Location.IsEmpty())
		return;

	NRegistrySettings::SaveString(hTabKey,_T("LocationProvider"),Location.strProvider.c_str());
	NRegistrySettings::SaveString(hTabKey,_T("LocationPath"),Location.strPath.c_str());
}

static NStorage::Location_t LoadTabLocation(HKEY hTabKey)
{
	NStorage::Location_t Location;
	NRegistrySettings::ReadString(hTabKey,_T("LocationProvider"),Location.strProvider);
	NRegistrySettings::ReadString(hTabKey,_T("LocationPath"),Location.strPath);
	return Location;
}

void Explorerplusplus::SaveTabSettings()
{
	// First, delete all current tab keys
	SHDeleteKey(HKEY_CURRENT_USER,REG_TABS_KEY);

	HKEY hKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_TABS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&Disposition)==ERROR_SUCCESS)
	{
		int iNumTabs=TabCtrl_GetItemCount(m_hTabCtrl);
		int iSelectedTab=TabCtrl_GetCurSel(m_hTabCtrl);
		bool bSelectionInDeviceAlias=(m_pMyTreeView!=NULL && m_pMyTreeView->IsSelectionInDeviceAlias());
		TCITEM tcItem;
		tcItem.mask=TCIF_PARAM;
		for (int i=0; i<iNumTabs; i++)
		{
			TabCtrl_GetItem(m_hTabCtrl,i,&tcItem);
			TCHAR	szItemKey[128];
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%d"),i);
			HKEY hTabKey;
			if (RegCreateKeyEx(hKey,szItemKey,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hTabKey,&Disposition)==ERROR_SUCCESS)
			{
				LPITEMIDLIST pidlDirectory=m_pShellBrowser[(int)tcItem.lParam]->QueryCurrentDirectoryIdl();
				/* A folder of a device driver has no PIDL, and only its location is saved. */
				if (pidlDirectory)
					RegSetValueEx(hTabKey,_T("Directory"),0,REG_BINARY,(LPBYTE)pidlDirectory,ILGetSize(pidlDirectory));
				CoTaskMemFree((LPVOID)pidlDirectory);
				SaveTabLocation(hTabKey,m_pShellBrowser[(int)tcItem.lParam]->QueryCurrentLocation());

				// Only the selected tab is known to be shown through the Desktop; the others are reopened under This PC
				NRegistrySettings::SaveBool(hTabKey,_T("ViaDesktopDevice"),(i==iSelectedTab && bSelectionInDeviceAlias));

				NRegistrySettings::SaveDword(hTabKey,_T("ThumbnailSize"),m_pShellBrowser[(int)tcItem.lParam]->m_ThumbnailSize);
				NRegistrySettings::SaveDword(hTabKey,_T("ViewMode"),m_pShellBrowser[(int)tcItem.lParam]->m_ViewMode);
				NRegistrySettings::SaveDword(hTabKey,_T("SortMode"),m_pShellBrowser[(int)tcItem.lParam]->m_SortMode);
				NRegistrySettings::SaveDword(hTabKey,_T("SortAscending"),m_pShellBrowser[(int)tcItem.lParam]->m_bSortAscending);
				NRegistrySettings::SaveBool(hTabKey,_T("ApplyFilter"),m_pShellBrowser[(int)tcItem.lParam]->m_bApplyFilter);
				NRegistrySettings::SaveDword(hTabKey,_T("FilterCaseSensitive"),m_pShellBrowser[(int)tcItem.lParam]->m_bFilterCaseSensitive);
				NRegistrySettings::SaveDword(hTabKey,_T("FilterUseRegex"),m_pShellBrowser[(int)tcItem.lParam]->m_bFilterUseRegex);
				NRegistrySettings::SaveDword(hTabKey,_T("FilterUseStarPattern"),m_pShellBrowser[(int)tcItem.lParam]->m_bFilterUseStarPattern);
				NRegistrySettings::SaveString(hTabKey,_T("FilterPattern"),m_pShellBrowser[(int)tcItem.lParam]->m_szFilterPattern);
			}
		}
		RegCloseKey(hKey);
	}
}

int Explorerplusplus::LoadTabSettings()
{
	int	nTabsCreated=0;
	HKEY hKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_TABS_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		HKEY hTabKey;
		int i=0;
		TCHAR szItemKey[128];
		StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%d"),i);
		while (RegOpenKeyEx(hKey,szItemKey,0,KEY_READ,&hTabKey)==ERROR_SUCCESS)
		{
			LPITEMIDLIST pidlDirectory=NULL;
			NStorage::Location_t Location=LoadTabLocation(hTabKey);
			DWORD cbData;
			bool bSavedIdl=(RegQueryValueEx(hTabKey,_T("Directory"),0,NULL,NULL,&cbData)==ERROR_SUCCESS);

			if (bSavedIdl)
			{
				pidlDirectory=(LPITEMIDLIST)CoTaskMemAlloc(cbData);
				DWORD Type;
				RegQueryValueEx(hTabKey,_T("Directory"),0,&Type,(LPBYTE)pidlDirectory,&cbData);
			}
			else
				pidlDirectory=GetLocationIdl(Location);

			if (bSavedIdl || !Location.IsEmpty())
			{
				InitialSettings_t	Settings;
				// Defaults for values that may be missing from the registry (match CreateNewTab)
				Settings.ThumbnailSize=128;
				Settings.ViewMode=VM_DETAILS;
				Settings.SortMode=CM_NAME;
				Settings.bSortAscending=true;
				Settings.bApplyFilter=false;
				Settings.bFilterCaseSensitive=false;
				Settings.bFilterUseRegex=false;
				Settings.bFilterUseStarPattern=true;
				StringCchCopy(Settings.szFilterPattern,SIZEOF_ARRAY(Settings.szFilterPattern),EMPTY_STRING);

				NRegistrySettings::ReadDword(hTabKey,_T("ThumbnailSize"),(LPDWORD)&Settings.ThumbnailSize);
				NRegistrySettings::ReadDword(hTabKey,_T("ViewMode"),(LPDWORD)&Settings.ViewMode);
				NRegistrySettings::ReadDword(hTabKey,_T("SortMode"),(LPDWORD)&Settings.SortMode);
				Settings.bSortAscending=NRegistrySettings::ReadBool(hTabKey,_T("SortAscending"));
				Settings.bApplyFilter=NRegistrySettings::ReadBool(hTabKey,_T("ApplyFilter"));
				Settings.bFilterCaseSensitive=NRegistrySettings::ReadBool(hTabKey,_T("FilterCaseSensitive"));
				Settings.bFilterUseRegex=NRegistrySettings::ReadBool(hTabKey,_T("FilterUseRegex"));
				Settings.bFilterUseStarPattern=NRegistrySettings::ReadBool(hTabKey,_T("FilterUseStarPattern"));
				NRegistrySettings::ReadString(hTabKey,_T("FilterPattern"),Settings.szFilterPattern,SIZEOF_ARRAY(Settings.szFilterPattern));

				Settings.RealFolderColumnList=m_RealFolderColumnList;
				Settings.MyComputerColumnList=m_MyComputerColumnList;
				Settings.PrintersColumnList=m_PrintersColumnList;
				Settings.OthersColumnList=m_OthersColumnList;
				bool bViaDesktopDevice=NRegistrySettings::ReadBool(hTabKey,_T("ViaDesktopDevice"));

				/* A folder inside a phone that is no longer connected is not touched at all (the shell would show a warning).
				The tab opens at Desktop if the folder was reached through the Desktop, otherwise at This PC. */
				LPITEMIDLIST pidlDrives=NULL;
				SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives);
				bool bDeviceMissing=false;
				if (pidlDrives && pidlDirectory && IsInsideDevice(pidlDrives,pidlDirectory))
				{
					LPITEMIDLIST pidlDevice=ILClone(pidlDirectory);
					while (!ILIsParent(pidlDrives,pidlDevice,TRUE))
					{
						if (!ILRemoveLastID(pidlDevice))
							break;
					}
					bDeviceMissing=!IsListedInThisPC(pidlDrives,pidlDevice);
					CoTaskMemFree(pidlDevice);
				}

				bool bCreated=false;
				if (!bDeviceMissing && pidlDirectory)
					bCreated=(CreateNewTab(pidlDirectory,&Settings,TRUE,NULL)==S_OK);
				else if (!pidlDirectory && !Location.IsEmpty())
				{
					HistoryEntry_t Place(Location,std::wstring());
					bCreated=(CreateLocationTab(Place,&Settings,TRUE,NULL)==S_OK);
				}

				if (bCreated)
					nTabsCreated++;
				else
				{
					LPITEMIDLIST pidlFallback=NULL;
					if (SUCCEEDED(SHGetFolderLocation(NULL,(bDeviceMissing && bViaDesktopDevice)?CSIDL_DESKTOP:CSIDL_DRIVES,NULL,0,&pidlFallback)))
					{
						if (CreateNewTab(pidlFallback,&Settings,TRUE,NULL)==S_OK)
							nTabsCreated++;
						CoTaskMemFree(pidlFallback);
					}
				}
				if (pidlDrives)
					CoTaskMemFree(pidlDrives);
				CoTaskMemFree((LPVOID)pidlDirectory);
			}
			RegCloseKey(hTabKey);

			i++;
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%d"),i);
		}
		RegCloseKey(hKey);
	}
	return nTabsCreated;
}

void Explorerplusplus::SaveColumn(HKEY hColumnsKey,TCHAR *szKeyName,std::list<Column_t> *pColumns)
{
	Column_t *pColumnList=(Column_t*)malloc(pColumns->size()*sizeof(Column_t));
	int	iColumn=0;
	for each (auto itr in *pColumns)
		pColumnList[iColumn++]=itr;
	RegSetValueEx(hColumnsKey,szKeyName,0,REG_BINARY,(LPBYTE)pColumnList,(DWORD)(pColumns->size()*sizeof(Column_t)));
	free(pColumnList);
}

void Explorerplusplus::LoadColumn(HKEY hColumnsKey,TCHAR *szKeyName,std::list<Column_t> &Columns)
{
	DWORD dwSize=16*sizeof(Column_t);
	Column_t *pColumnList=(Column_t*)malloc(dwSize);
	DWORD dwType=REG_BINARY;
	RegQueryValueEx(hColumnsKey,szKeyName,0,&dwType,(LPBYTE)pColumnList,&dwSize);
	for (int i=0; i<(int)(dwSize/sizeof(Column_t)); i++)
	{
		if (pColumnList[i].iWidth<=0)
			pColumnList[i].iWidth=DEFAULT_COLUMN_WIDTH;
		Columns.push_back(pColumnList[i]);
	}
	free(pColumnList);
}

void Explorerplusplus::SaveDefaultColumns()
{
	HKEY hColumnsKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_COLUMNS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hColumnsKey,&Disposition)==ERROR_SUCCESS)
	{
		SaveColumn(hColumnsKey,_T("MyComputerColumns"),&m_MyComputerColumnList);
		SaveColumn(hColumnsKey,_T("RealFolderColumns"),&m_RealFolderColumnList);
		SaveColumn(hColumnsKey,_T("PrinterColumns"),&m_PrintersColumnList);
		SaveColumn(hColumnsKey,_T("OthersColumns"),&m_OthersColumnList);
		RegCloseKey(hColumnsKey);
	}
}

void Explorerplusplus::LoadDefaultColumns()
{
	HKEY hColumnsKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_COLUMNS_KEY,0,KEY_READ,&hColumnsKey)==ERROR_SUCCESS)
	{
		m_MyComputerColumnList.clear();
		m_RealFolderColumnList.clear();
		m_PrintersColumnList.clear();
		m_OthersColumnList.clear();
		LoadColumn(hColumnsKey,_T("RealFolderColumns"),m_RealFolderColumnList);
		LoadColumn(hColumnsKey,_T("MyComputerColumns"),m_MyComputerColumnList);
		LoadColumn(hColumnsKey,_T("PrinterColumns"),m_PrintersColumnList);
		LoadColumn(hColumnsKey,_T("OthersColumns"),m_OthersColumnList);
		RegCloseKey(hColumnsKey);
	}
}

void Explorerplusplus::SaveApplicationToolbar()
{
	SHDeleteKey(HKEY_CURRENT_USER,REG_APPLICATIONS_KEY);
	HKEY hKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_APPLICATIONS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&Disposition)==ERROR_SUCCESS)
	{
		ApplicationButton_t *pab=m_pAppButtons;
		int i=0;
		while (pab)
		{
			TCHAR szKeyName[32];
			HKEY hKeyChild;
			StringCchPrintf(szKeyName,SIZEOF_ARRAY(szKeyName),_T("%03d"),i);
			if (RegCreateKeyEx(hKey,szKeyName,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKeyChild,NULL)==ERROR_SUCCESS)
			{
				NRegistrySettings::SaveString(hKeyChild,_T("Name"),pab->szName);
				NRegistrySettings::SaveString(hKeyChild,_T("Command"),pab->szCommand);
				NRegistrySettings::SaveString(hKeyChild,_T("Parameters"),pab->szParameters);
				NRegistrySettings::SaveBool(hKeyChild,_T("ShowNameOnToolbar"),pab->bShowNameOnToolbar);
				RegCloseKey(hKeyChild);
			}
			pab=pab->pNext;
			i++;
		}
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::LoadApplicationToolbar()
{
	HKEY hKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_APPLICATIONS_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		int i=0;
		LONG res;
		do
		{
			HKEY hKeyChild;
			TCHAR	szKeyName[256];
			StringCchPrintf(szKeyName,SIZEOF_ARRAY(szKeyName),_T("%03d"),i);
			res=RegOpenKeyEx(hKey,szKeyName,0,KEY_READ,&hKeyChild);
			if (res==ERROR_SUCCESS)
			{
				TCHAR	szName[512],szCommand[512],szParameters[512];
				LONG lName=NRegistrySettings::ReadString(hKeyChild,_T("Name"),szName,SIZEOF_ARRAY(szName));
				LONG lCommand=NRegistrySettings::ReadString(hKeyChild,_T("Command"),szCommand,SIZEOF_ARRAY(szCommand));
				LONG lParameters=NRegistrySettings::ReadString(hKeyChild,_T("Parameters"),szParameters,SIZEOF_ARRAY(szParameters));
				bool bShowNameOnToolbar=NRegistrySettings::ReadBool(hKeyChild,_T("ShowNameOnToolbar"));
				if (lName==ERROR_SUCCESS && lCommand==ERROR_SUCCESS && lParameters==ERROR_SUCCESS)
					ApplicationToolbarAddItem(szName,szCommand,szParameters,bShowNameOnToolbar);
				RegCloseKey(hKeyChild);
				i++;
			}
		} while (res==ERROR_SUCCESS);
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::SaveColorRules()
{
	// First, delete the 'ColorRules' key, along with all of its subkeys
	SHDeleteKey(HKEY_CURRENT_USER,REG_COLORS_KEY);

	int iCount=0;
	HKEY hKey;
	LONG lRes=RegCreateKeyEx(HKEY_CURRENT_USER,REG_COLORS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,NULL);
	if (lRes==ERROR_SUCCESS)
	{
		for each (auto ColorRule in m_ColorRuleList)
		{
			HKEY hKeyChild;
			TCHAR szKeyName[8];
			StringCchPrintf(szKeyName,SIZEOF_ARRAY(szKeyName),_T("%03d"),iCount);
			RegCreateKeyEx(hKey,szKeyName,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKeyChild,NULL);
			NRegistrySettings::SaveString(hKeyChild,_T("Description"),ColorRule.strDescription.c_str());
			NRegistrySettings::SaveString(hKeyChild,_T("Pattern"),ColorRule.strFilterPattern.c_str());
			NRegistrySettings::SaveDword(hKeyChild,_T("Attributes"),ColorRule.dwFilterAttributes);
			RegSetValueEx(hKeyChild,_T("FgColor"),0,REG_BINARY,(LPBYTE)(&ColorRule.fgColor),sizeof(ColorRule.fgColor));
			RegSetValueEx(hKeyChild,_T("BgColor"),0,REG_BINARY,(LPBYTE)(&ColorRule.bgColor),sizeof(ColorRule.bgColor));
			RegCloseKey(hKeyChild);
			iCount++;
		}
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::LoadColorRules()
{
	m_ColorRuleList.clear();
	HKEY hKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_COLORS_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		int i=0;
		LONG res;
		do
		{
			HKEY hKeyChild;
			TCHAR	szKeyName[256];
			StringCchPrintf(szKeyName,SIZEOF_ARRAY(szKeyName),_T("%03d"),i);
			res=RegOpenKeyEx(hKey,szKeyName,0,KEY_READ,&hKeyChild);
			if (res==ERROR_SUCCESS)
			{
				ColorRule_t ColorRule;
				NRegistrySettings::ReadString(hKeyChild,_T("Description"),ColorRule.strDescription);
				NRegistrySettings::ReadString(hKeyChild,_T("Pattern"),ColorRule.strFilterPattern);
				NRegistrySettings::ReadDword(hKeyChild,_T("Attributes"),&ColorRule.dwFilterAttributes);
				DWORD dwType=REG_BINARY;
				DWORD dwSize=sizeof(ColorRule.fgColor);
				RegQueryValueEx(hKeyChild,_T("FgColor"),0,&dwType,(LPBYTE)(&ColorRule.fgColor),&dwSize);
				RegQueryValueEx(hKeyChild,_T("BgColor"),0,&dwType,(LPBYTE)(&ColorRule.bgColor),&dwSize);
				m_ColorRuleList.push_back(ColorRule);
				RegCloseKey(hKeyChild);
				i++;
			}
		} while (res==ERROR_SUCCESS);
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::SaveToolbarInformation()
{
	SHDeleteKey(HKEY_CURRENT_USER,REG_TOOLBARS_KEY);
	HKEY	hKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_TOOLBARS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&Disposition)==ERROR_SUCCESS)
	{
		int nBands=(int)SendMessage(m_hMainRebar,RB_GETBANDCOUNT,0,0);
		for (int i=0; i<nBands; i++)
		{
			TCHAR	szItemKey[128];
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%d"),i);
			HKEY hToolbarKey;
			if (RegCreateKeyEx(hKey,szItemKey,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hToolbarKey,&Disposition)==ERROR_SUCCESS)
			{
				REBARBANDINFO rbi;
				rbi.cbSize=sizeof(rbi);
				rbi.fMask=RBBIM_ID|RBBIM_CHILD|RBBIM_SIZE|RBBIM_STYLE;
				SendMessage(m_hMainRebar,RB_GETBANDINFO,i,(LPARAM)&rbi);
				NRegistrySettings::SaveDword(hToolbarKey,_T("id"),rbi.wID);
				NRegistrySettings::SaveDword(hToolbarKey,_T("Style"),rbi.fStyle);
				NRegistrySettings::SaveDword(hToolbarKey,_T("Length"),rbi.cx);
				RegCloseKey(hToolbarKey);
			}
		}
	}
}

void Explorerplusplus::LoadToolbarInformation()
{
	HKEY hKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_TOOLBARS_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		TCHAR szItemKey[128];
		int i=0;
		StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%d"),i);
		HKEY hToolbarKey;
		while (RegOpenKeyEx(hKey,szItemKey,0,KEY_READ,&hToolbarKey)==ERROR_SUCCESS)
		{
			NRegistrySettings::ReadDword(hToolbarKey,_T("id"),(LPDWORD)&m_ToolbarInformation[i].wID);
			NRegistrySettings::ReadDword(hToolbarKey,_T("Style"),(LPDWORD)&m_ToolbarInformation[i].fStyle);
			NRegistrySettings::ReadDword(hToolbarKey,_T("Length"),(LPDWORD)&m_ToolbarInformation[i].cx);
			RegCloseKey(hToolbarKey);
			i++;
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%d"),i);
		}
	}
}

void Explorerplusplus::SaveState()
{
	HKEY hKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(HKEY_CURRENT_USER,REG_DIALOGS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&Disposition)==ERROR_SUCCESS)
	{
		SaveAddBookmarkState(hKey);
		SaveOrganizeBookmarksState(hKey);
		CSearchDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CFilterDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CSplitFileDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CMergeFilesDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CMassRenameDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CColorRuleDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CCustomizeColorsDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CDestroyFilesDialog::GetClassInstance().SaveRegistrySettings(hKey);
		CSetFileAttributesDialog::GetClassInstance().SaveRegistrySettings(hKey);
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::SaveAddBookmarkState(HKEY hParentKey)
{
	HKEY hKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(hParentKey,REG_ADDBOOKMARK_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&Disposition)==ERROR_SUCCESS)
	{
		if (m_bAddBookmarkDlgStateSaved)
			RegSetValueEx(hKey,_T("Position"),0,REG_BINARY,(LPBYTE)&m_ptAddBookmark,sizeof(m_ptAddBookmark));
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::SaveOrganizeBookmarksState(HKEY hParentKey)
{
	HKEY hKey;
	DWORD	Disposition;
	if (RegCreateKeyEx(hParentKey,REG_ORGANIZEBOOKMARKS_KEY,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hKey,&Disposition)==ERROR_SUCCESS)
	{
		if (m_bOrganizeBookmarksDlgStateSaved)
			RegSetValueEx(hKey,_T("Position"),0,REG_BINARY,(LPBYTE)&m_ptOrganizeBookmarks,sizeof(m_ptOrganizeBookmarks));
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::LoadState()
{
	HKEY hKey;
	if (RegOpenKeyEx(HKEY_CURRENT_USER,REG_DIALOGS_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		LoadAddBookmarkState(hKey);
		LoadOrganizeBookmarksState(hKey);
		CSearchDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CFilterDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CSplitFileDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CMergeFilesDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CMassRenameDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CColorRuleDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CCustomizeColorsDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CDestroyFilesDialog::GetClassInstance().LoadRegistrySettings(hKey);
		CSetFileAttributesDialog::GetClassInstance().LoadRegistrySettings(hKey);
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::LoadAddBookmarkState(HKEY hParentKey)
{
	HKEY hKey;
	if (RegOpenKeyEx(hParentKey,REG_ADDBOOKMARK_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		DWORD dwSize=sizeof(POINT);
		if (RegQueryValueEx(hKey,_T("Position"),NULL,NULL,(LPBYTE)&m_ptAddBookmark,&dwSize)==ERROR_SUCCESS)
			m_bAddBookmarkDlgStateSaved=TRUE;
		RegCloseKey(hKey);
	}
}

void Explorerplusplus::LoadOrganizeBookmarksState(HKEY hParentKey)
{
	HKEY hKey;
	if (RegOpenKeyEx(hParentKey,REG_ORGANIZEBOOKMARKS_KEY,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		DWORD dwSize=sizeof(POINT);
		if (RegQueryValueEx(hKey,_T("Position"),NULL,NULL,(LPBYTE)&m_ptOrganizeBookmarks,&dwSize)==ERROR_SUCCESS)
			m_bOrganizeBookmarksDlgStateSaved=TRUE;
		RegCloseKey(hKey);
	}
}
