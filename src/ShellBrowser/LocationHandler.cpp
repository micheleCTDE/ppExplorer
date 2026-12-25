#include "stdafx.h"
#include <shellapi.h>
#include "ShellBrowser.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"

using namespace NStorage;

/* A folder of a device driver (such as a phone) is opened from its location alone. It has no PIDL, and so neither have its
items: the list is filled from what the driver reports, and the icons and type names come from the file type. */

namespace
{
	class CStringSink : public IStringSink
	{
	public:

		std::wstring m_strValue;

		void OnString(LPCWSTR pszString) override
		{
			m_strValue=pszString;
		}
	};

	class CFolderSink : public IItemSink
	{
	public:

		bool m_bFolder=false;

		void OnItem(const ItemInfo_t &Item) override
		{
			m_bFolder=(Item.dwFlags & ITEM_FOLDER)!=0;
		}
	};

	class CCancel : public ICancel
	{
	public:

		explicit CCancel(const volatile LONG *plCancelled) :
			m_plCancelled(plCancelled)
		{
		}

		bool IsCancelled() override
		{
			return *m_plCancelled!=0;
		}

	private:

		const volatile LONG *m_plCancelled;
	};

	class CListSink : public IItemSink
	{
	public:

		explicit CListSink(EnumState_t &State) :
			m_State(State)
		{
		}

		void OnItem(const ItemInfo_t &Info) override
		{
			EnumItem_t Item;
			ZeroMemory(&Item,sizeof(Item));

			bool bFolder=(Info.dwFlags & ITEM_FOLDER)!=0;

			StringCchCopy(Item.szDisplayName,SIZEOF_ARRAY(Item.szDisplayName),Info.pszName);
			StringCchCopy(Item.wfd.cFileName,SIZEOF_ARRAY(Item.wfd.cFileName),Info.pszName);
			Item.wfd.dwFileAttributes=(bFolder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL) |
				((Info.dwFlags & ITEM_HIDDEN) ? FILE_ATTRIBUTE_HIDDEN : 0) |
				((Info.dwFlags & ITEM_SYSTEM) ? FILE_ATTRIBUTE_SYSTEM : 0);

			if (!bFolder && Info.bSizeKnown)
			{
				Item.wfd.nFileSizeLow=(DWORD)(Info.ullSize & 0xFFFFFFFF);
				Item.wfd.nFileSizeHigh=(DWORD)(Info.ullSize >> 32);
				Item.bSizeKnown=true;
			}

			if (Info.bDateKnown)
			{
				Item.wfd.ftLastWriteTime=Info.ftModified;
				Item.bDateKnown=true;
			}

			SHFILEINFO shfi;

			if (SHGetFileInfo(Item.wfd.cFileName,Item.wfd.dwFileAttributes,&shfi,sizeof(shfi),SHGFI_TYPENAME|SHGFI_USEFILEATTRIBUTES))
				StringCchCopy(Item.szTypeName,SIZEOF_ARRAY(Item.szTypeName),shfi.szTypeName);

			Item.bTypeKnown=true;
			Item.bFound=true;

			EnterCriticalSection(&m_State.cs);
			m_State.items.push_back(Item);
			LeaveCriticalSection(&m_State.cs);
		}

	private:

		EnumState_t &m_State;
	};

	std::wstring GetLastPart(const std::wstring &strPath)
	{
		size_t uSeparator=strPath.find_last_of(L'\\');
		return (uSeparator==std::wstring::npos) ? strPath : strPath.substr(uSeparator+1);
	}
}

void EnumerateLocation(EnumState_t &State)
{
	CListSink Sink(State);
	CCancel Cancel(&State.lCancelled);

	/* If the device is pulled out part way, the items read up to then are shown. */
	State.pProvider->Enumerate(State.Location.strPath.c_str(),&Sink,&Cancel);
}

bool QueryDeviceFolder(IStorageProvider *pProvider,const Location_t &Location,std::wstring *pstrName,std::wstring *pstrDisplayPath)
{
	if (!pProvider || Location.strProvider!=pProvider->GetId() || Location.strPath.empty())
		return false;

	CFolderSink Info;

	if (FAILED(pProvider->GetItemInfo(Location.strPath.c_str(),&Info)) || !Info.m_bFolder)
		return false;

	CStringSink DisplayPath;

	if (FAILED(pProvider->GetDisplayPath(Location.strPath.c_str(),&DisplayPath)))
		return false;

	if (pstrName)
		*pstrName=GetLastPart(DisplayPath.m_strValue);

	if (pstrDisplayPath)
		*pstrDisplayPath=DisplayPath.m_strValue;

	return true;
}

/* A folder that the shell reaches inside a device (by way of This PC) is opened through the driver, if the driver knows it. */
bool CShellBrowser::FindDeviceLocation(LPCITEMIDLIST pidlDirectory,Location_t *pLocation) const
{
	if (!m_pDeviceProvider || !pidlDirectory)
		return false;

	std::wstring strFileSystemPath;

	if (GetFileSystemPath(pidlDirectory,strFileSystemPath))
		return false;

	LPITEMIDLIST pidlDrives=NULL;

	if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		return false;

	std::wstring strPath;

	if (ILIsParent(pidlDrives,pidlDirectory,FALSE))
	{
		LPITEMIDLIST pidl=ILClone(pidlDirectory);

		while (pidl && !ILIsEqual(pidl,pidlDrives))
		{
			std::wstring strName;

			if (!GetDisplayName(pidl,strName,SHGDN_INFOLDER) || !ILRemoveLastID(pidl))
			{
				strPath.clear();
				break;
			}

			strPath=strPath.empty() ? strName : strName+L"\\"+strPath;
		}

		CoTaskMemFree(pidl);
	}

	CoTaskMemFree(pidlDrives);

	if (strPath.empty())
		return false;

	CStringSink Parsed;

	if (FAILED(m_pDeviceProvider->Parse(strPath.c_str(),&Parsed)) || Parsed.m_strValue.empty())
		return false;

	pLocation->strProvider=m_pDeviceProvider->GetId();
	pLocation->strPath=Parsed.m_strValue;

	return true;
}

HRESULT CShellBrowser::NavigateLocation(const Location_t &Location,bool bStoreHistory)
{
	std::wstring strName;
	std::wstring strDisplayPath;

	/* Copied first, since it may be the current location, which is replaced below. */
	Location_t Target=Location;

	if (!QueryDeviceFolder(m_pDeviceProvider,Target,&strName,&strDisplayPath))
		return E_FAIL;

	SetCursor(LoadCursor(NULL,IDC_WAIT));

	PrepareNavigation();

	/* A name that starts like this is never taken for a file system path. */
	m_CurDir=L"::"+Target.strProvider+L"\\"+Target.strPath;

	if (bStoreHistory)
		m_pHistoryManager->StoreLocation(Target,strName);

	if (m_bFolderVisited)
		ResetFolderMemoryAllocations();

	m_nTotalItems=0;

	m_bVirtualFolder=true;
	m_pidlDirectory=NULL;
	m_Location=Target;
	m_strLocationName=strName;
	m_strLocationDisplayPath=strDisplayPath;

	std::shared_ptr<EnumState_t> pState=std::make_shared<EnumState_t>();
	pState->bVirtualFolder=true;
	pState->Location=Target;
	pState->pProvider=m_pDeviceProvider;

	/* The listing thread may outlive the driver being unloaded (when the program is closed), so it holds on to both the
	provider and the DLL. */
	pState->pProvider->AddRef();
	GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,*reinterpret_cast<LPCTSTR *>(m_pDeviceProvider),&pState->hModule);

	StartEnumeration(pState);

	ShowFolder();

	return S_OK;
}

/* The folder above the current one. Above the device itself is This PC. */
HRESULT CShellBrowser::NavigateLocationParent(UINT wFlags)
{
	size_t uSeparator=m_Location.strPath.find_last_of(L'\\');

	if (uSeparator!=std::wstring::npos)
	{
		Location_t Parent={m_Location.strProvider,m_Location.strPath.substr(0,uSeparator)};

		if (SUCCEEDED(NavigateLocation(Parent,!(wFlags & SBSP_WRITENOHISTORY))))
			return S_OK;
	}

	LPITEMIDLIST pidlDrives=NULL;

	if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		return E_FAIL;

	HRESULT hr=BrowseFolder(pidlDrives,(wFlags & SBSP_WRITENOHISTORY)|SBSP_ABSOLUTE);
	CoTaskMemFree(pidlDrives);

	return hr;
}

std::shared_ptr<HistoryEntry_t> CShellBrowser::QueryCurrentPlace() const
{
	if (IsLocationFolder())
		return std::make_shared<HistoryEntry_t>(m_Location,m_strLocationName);

	return std::make_shared<HistoryEntry_t>(m_pidlDirectory);
}

std::shared_ptr<HistoryEntry_t> CShellBrowser::QueryParentPlace() const
{
	if (IsLocationFolder())
	{
		size_t uSeparator=m_Location.strPath.find_last_of(L'\\');
		std::wstring strName;

		if (uSeparator!=std::wstring::npos)
		{
			Location_t Parent={m_Location.strProvider,m_Location.strPath.substr(0,uSeparator)};

			if (QueryDeviceFolder(m_pDeviceProvider,Parent,&strName,NULL))
				return std::make_shared<HistoryEntry_t>(Parent,strName);
		}

		LPITEMIDLIST pidlDrives=NULL;

		if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
			return nullptr;

		auto pPlace=std::make_shared<HistoryEntry_t>(pidlDrives);
		CoTaskMemFree(pidlDrives);

		return pPlace;
	}

	LPITEMIDLIST pidlCurrent=ILClone(m_pidlDirectory);
	LPITEMIDLIST pidlParent=NULL;
	std::shared_ptr<HistoryEntry_t> pPlace;

	if (SUCCEEDED(GetVirtualParentPath(pidlCurrent,&pidlParent)) && pidlParent)
		pPlace=std::make_shared<HistoryEntry_t>(pidlParent);

	CoTaskMemFree(pidlParent);
	CoTaskMemFree(pidlCurrent);

	return pPlace;
}

/* The folder held by a row of a device folder. NULL if the row is not a folder. */
std::shared_ptr<HistoryEntry_t> CShellBrowser::QueryChildPlace(int iItem)
{
	if (!IsLocationFolder() || !(QueryFileAttributes(iItem) & FILE_ATTRIBUTE_DIRECTORY))
		return nullptr;

	std::wstring strName=QueryFileFindData(iItem)->cFileName;
	Location_t Child={m_Location.strProvider,m_Location.strPath+L"\\"+strName};

	return std::make_shared<HistoryEntry_t>(Child,strName);
}

HRESULT CShellBrowser::BrowsePlace(const HistoryEntry_t &Place,UINT wFlags)
{
	if (Place.IsLocationOnly())
		return NavigateLocation(Place.Location,!(wFlags & SBSP_WRITENOHISTORY));

	return BrowseFolder(Place.pidl,wFlags);
}

HRESULT CShellBrowser::Refresh()
{
	return BrowsePlace(*QueryCurrentPlace(),SBSP_SAMEBROWSER|SBSP_ABSOLUTE|SBSP_WRITENOHISTORY);
}

/* The icon of the type of a file or folder in a device, as an index in the system image list. */
int CShellBrowser::GetFileTypeIcon(int iItemInternal) const
{
	SHFILEINFO shfi;

	if (SHGetFileInfo(m_pwfdFiles[iItemInternal].cFileName,m_pwfdFiles[iItemInternal].dwFileAttributes,&shfi,sizeof(shfi),
		SHGFI_SYSICONINDEX|SHGFI_USEFILEATTRIBUTES))
		return shfi.iIcon;

	return (m_pwfdFiles[iItemInternal].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? m_iFolderIcon : m_iFileIcon;
}
