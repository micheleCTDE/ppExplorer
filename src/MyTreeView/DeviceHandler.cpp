#include "stdafx.h"
#include <vector>
#include "MyTreeView.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellHelper.h"

/* The phones of a device driver are shown under This PC and directly under the Desktop node, in place of the shell's entries for
them. Their folders are listed by the driver. A node of the driver has no pidl: its path is kept in m_DevicePaths. */

namespace
{
	/* Collects the devices of a driver. */
	class CDeviceSink : public NStorage::IItemSink
	{
	public:

		std::vector<std::wstring> m_Paths;

		void OnItem(const NStorage::ItemInfo_t &Item) override
		{
			m_Paths.push_back(Item.pszName);
		}
	};

	class CNameSink : public NStorage::IStringSink
	{
	public:

		std::wstring m_strValue;

		void OnString(LPCWSTR pszString) override
		{
			m_strValue=pszString;
		}
	};

	std::wstring GetLastPart(const std::wstring &strPath)
	{
		size_t uSeparator=strPath.find_last_of(L'\\');
		return (uSeparator==std::wstring::npos) ? strPath : strPath.substr(uSeparator+1);
	}

	int GetPhoneIcon(int iFallback)
	{
		SHSTOCKICONINFO sii;
		sii.cbSize=sizeof(sii);

		if (SUCCEEDED(SHGetStockIconInfo(SIID_DEVICECELLPHONE,SHGSI_SYSICONINDEX,&sii)))
			return sii.iSysImageIndex;

		return iFallback;
	}
}

void CMyTreeView::SetDeviceProvider(NStorage::IStorageProvider *pProvider)
{
	m_pDeviceProvider=pProvider;
	RefreshDevices();
}

/* Returns true if the node is a phone, or a folder in one, that is listed by the driver. */
bool CMyTreeView::GetDevicePath(HTREEITEM hItem,std::wstring &strPath) const
{
	if (!hItem || m_DevicePaths.empty())
		return false;

	TVITEMEX tvItem;
	tvItem.mask=TVIF_PARAM|TVIF_HANDLE;
	tvItem.hItem=hItem;

	if (!TreeView_GetItem(m_hTreeView,&tvItem))
		return false;

	auto itr=m_DevicePaths.find((int)tvItem.lParam);

	if (itr==m_DevicePaths.end())
		return false;

	strPath=itr->second;

	return true;
}

HTREEITEM CMyTreeView::FindDeviceChild(HTREEITEM hParent,const std::wstring &strPath) const
{
	for (HTREEITEM hChild=TreeView_GetChild(m_hTreeView,hParent); hChild; hChild=TreeView_GetNextSibling(m_hTreeView,hChild))
	{
		std::wstring strChild;

		if (GetDevicePath(hChild,strChild) && lstrcmpi(strChild.c_str(),strPath.c_str())==0)
			return hChild;
	}

	return NULL;
}

HTREEITEM CMyTreeView::InsertDeviceNode(HTREEITEM hParent,const std::wstring &strPath,const std::wstring &strName,int iIcon)
{
	int iItemId=GenerateUniqueItemId();

	if (iItemId==-1)
		return NULL;

	m_pItemInfo[iItemId].pidl=NULL;
	m_pItemInfo[iItemId].pridl=NULL;
	m_DevicePaths[iItemId]=strPath;

	TVINSERTSTRUCT tvis;
	tvis.hParent=hParent;
	tvis.hInsertAfter=TVI_LAST;
	tvis.itemex.mask=TVIF_TEXT|TVIF_IMAGE|TVIF_SELECTEDIMAGE|TVIF_PARAM|TVIF_CHILDREN;
	tvis.itemex.pszText=const_cast<TCHAR *>(strName.c_str());
	tvis.itemex.iImage=iIcon;
	tvis.itemex.iSelectedImage=iIcon;
	tvis.itemex.cChildren=1;
	tvis.itemex.lParam=(LPARAM)iItemId;

	return TreeView_InsertItem(m_hTreeView,&tvis);
}

/* This PC, if it is on the tree. */
HTREEITEM CMyTreeView::LocateDrivesItem()
{
	LPITEMIDLIST pidlDrives=NULL;

	if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		return NULL;

	HTREEITEM hDrives=LocateItem(pidlDrives,TRUE);
	CoTaskMemFree(pidlDrives);

	return hDrives;
}

/* Makes the phones shown under This PC and the Desktop node match those that the driver has now. */
void CMyTreeView::RefreshDevices()
{
	if (!m_pDeviceProvider)
		return;

	CDeviceSink Devices;

	if (FAILED(m_pDeviceProvider->Enumerate(L"",&Devices,NULL)))
		return;

	HTREEITEM Parents[]={LocateDrivesItem(),TreeView_GetRoot(m_hTreeView)};

	for (HTREEITEM hParent : Parents)
	{
		/* A node that has not been listed gets its phones when it is. */
		if (hParent && TreeView_GetChild(m_hTreeView,hParent))
			SynchronizeDeviceNodes(hParent,Devices.m_Paths);
	}
}

void CMyTreeView::SynchronizeDeviceNodes(HTREEITEM hParent,const std::vector<std::wstring> &Devices)
{
	std::vector<std::wstring> Names;

	for (const auto &strDevice : Devices)
	{
		CNameSink Name;

		if (FAILED(m_pDeviceProvider->GetDisplayPath(strDevice.c_str(),&Name)))
			Name.m_strValue=strDevice;

		Names.push_back(Name.m_strValue);
	}

	bool bDesktop=(hParent==TreeView_GetRoot(m_hTreeView));
	bool bChanged=false;
	HTREEITEM hNext;

	for (HTREEITEM hChild=TreeView_GetChild(m_hTreeView,hParent); hChild; hChild=hNext)
	{
		hNext=TreeView_GetNextSibling(m_hTreeView,hChild);	// The item may be removed below

		std::wstring strPath;
		bool bRemove=false;

		if (GetDevicePath(hChild,strPath))
		{
			bRemove=true;

			for (const auto &strDevice : Devices)
			{
				if (strDevice==strPath)
					bRemove=false;
			}
		}
		else if (!bDesktop || IsDeviceAliasItem(hChild))
		{
			/* The shell's entry for a phone that the driver has: the same name, and no file system path. */
			TCHAR szText[MAX_PATH];
			TVITEMEX tvItem;
			tvItem.mask=TVIF_TEXT|TVIF_PARAM|TVIF_HANDLE;
			tvItem.hItem=hChild;
			tvItem.pszText=szText;
			tvItem.cchTextMax=SIZEOF_ARRAY(szText);

			if (!TreeView_GetItem(m_hTreeView,&tvItem))
				continue;

			LPCITEMIDLIST pidl=m_pItemInfo[(int)tvItem.lParam].pidl;
			TCHAR szFileSystemPath[MAX_PATH];

			if (!pidl || SHGetPathFromIDList(pidl,szFileSystemPath))
				continue;

			for (const auto &strName : Names)
			{
				if (lstrcmpi(strName.c_str(),tvItem.pszText)==0)
					bRemove=true;
			}
		}

		if (bRemove)
		{
			/* The selection is not left to move to a neighbouring node on its own. */
			for (HTREEITEM hItem=TreeView_GetSelection(m_hTreeView); hItem; hItem=TreeView_GetParent(m_hTreeView,hItem))
			{
				if (hItem==hChild)
				{
					TreeView_SelectItem(m_hTreeView,hParent);
					break;
				}
			}

			RemoveItem(hChild);
			bChanged=true;
		}
	}

	for (size_t i=0; i<Devices.size(); i++)
	{
		if (!FindDeviceChild(hParent,Devices[i]) &&
			InsertDeviceNode(hParent,Devices[i],Names[i],GetPhoneIcon(m_iFolderIcon)))
			bChanged=true;
	}

	if (bChanged)
		SortChildren(hParent);
}

/* Returns the node of a folder in a phone, expanding the nodes on the way to it. A phone that the user is working in under the
Desktop node is followed there, and otherwise under This PC. */
HTREEITEM CMyTreeView::LocateDeviceFolder(const std::wstring &strPath)
{
	if (!m_pDeviceProvider || strPath.empty())
		return NULL;

	size_t uSeparator=strPath.find(L'\\');
	std::wstring strDevice=strPath.substr(0,uSeparator);
	HTREEITEM hRoot=TreeView_GetRoot(m_hTreeView);
	HTREEITEM hItem=NULL;

	for (HTREEITEM hSelection=TreeView_GetSelection(m_hTreeView); hSelection; hSelection=TreeView_GetParent(m_hTreeView,hSelection))
	{
		std::wstring strSelected;

		if (TreeView_GetParent(m_hTreeView,hSelection)==hRoot)
		{
			if (GetDevicePath(hSelection,strSelected) && strSelected==strDevice)
				hItem=hSelection;

			break;
		}
	}

	if (!hItem)
	{
		HTREEITEM hDrives=LocateDrivesItem();

		if (!hDrives)
			return NULL;

		if (!TreeView_GetChild(m_hTreeView,hDrives))
			SendMessage(m_hTreeView,TVM_EXPAND,(WPARAM)TVE_EXPAND,(LPARAM)hDrives);

		hItem=FindDeviceChild(hDrives,strDevice);

		if (!hItem)
		{
			RefreshDevices();
			hItem=FindDeviceChild(hDrives,strDevice);
		}
	}

	while (hItem && uSeparator!=std::wstring::npos)
	{
		uSeparator=strPath.find(L'\\',uSeparator+1);
		std::wstring strFolder=strPath.substr(0,uSeparator);

		if (!TreeView_GetChild(m_hTreeView,hItem))
			SendMessage(m_hTreeView,TVM_EXPAND,(WPARAM)TVE_EXPAND,(LPARAM)hItem);

		HTREEITEM hChild=FindDeviceChild(hItem,strFolder);

		/* A large folder is still being listed, so the one folder that is needed is inserted straight away. */
		if (!hChild && IsListingPending(hItem))
		{
			hChild=InsertDeviceNode(hItem,strFolder,GetLastPart(strFolder),m_iFolderIcon);

			if (hChild)
				TreeView_Expand(m_hTreeView,hItem,TVE_EXPAND);
		}

		hItem=hChild;
	}

	return hItem;
}
