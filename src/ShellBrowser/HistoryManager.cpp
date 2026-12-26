#include "stdafx.h"
#include <list>
#include "HistoryManager.h"
#include "../Helper/DiskListing.h"
#include "../Helper/Helper.h"
#include "../Helper/ShellHelper.h"

#define HISTORY_POPUP_ENTRIES		20


HistoryEntry_t::HistoryEntry_t(LPCITEMIDLIST pidlFolder) :
	Location(GetDiskLocation(pidlFolder)),
	pidl(ILClone(pidlFolder))
{
}

HistoryEntry_t::HistoryEntry_t(const NStorage::Location_t &FolderLocation,const std::wstring &strFolderName) :
	Location(FolderLocation),
	pidl(NULL),
	strName(strFolderName)
{
}

std::wstring HistoryEntry_t::GetName() const
{
	if (IsLocationOnly())
		return strName;

	std::wstring strShellName;
	GetDisplayName(pidl,strShellName,SHGDN_INFOLDER);
	return strShellName;
}

HistoryEntry_t::~HistoryEntry_t()
{
	CoTaskMemFree(pidl);
}

LPITEMIDLIST HistoryEntry_t::CloneIdl() const
{
	return pidl ? ILClone(pidl) : GetLocationIdl(Location);
}

CHistoryManager::CHistoryManager()
{
	m_iRefCount=1;
	m_iCurrent=0;
	m_nTotal=0;
}

CHistoryManager::~CHistoryManager()
{
}

void CHistoryManager::StoreIdl(LPITEMIDLIST pidl)
{
	Store(std::make_shared<HistoryEntry_t>(pidl));
}

void CHistoryManager::StoreLocation(const NStorage::Location_t &Location,const std::wstring &strName)
{
	Store(std::make_shared<HistoryEntry_t>(Location,strName));
}

void CHistoryManager::Store(std::shared_ptr<HistoryEntry_t> pEntry)
{
	if (m_iCurrent>=static_cast<int>(m_Entries.size()))
		m_Entries.resize(m_iCurrent+1);

	m_Entries[m_iCurrent++]=pEntry;

	/* "Erases" entries forward of the current one. */
	m_nTotal=m_iCurrent;
}

void CHistoryManager::RemoveEntry(int iStart)
{
	for (int i=iStart; i<m_nTotal-1; i++)
		m_Entries[i]=m_Entries[i+1];
	m_nTotal--;
}

std::shared_ptr<HistoryEntry_t> CHistoryManager::PeekPath(int iIndex) const
{
	if ((m_iCurrent+iIndex)<1 || (m_iCurrent+iIndex)>m_nTotal)
		return nullptr;

	return m_Entries[m_iCurrent+iIndex-1];
}

std::shared_ptr<HistoryEntry_t> CHistoryManager::RetrievePath(int iIndex)
{
	std::shared_ptr<HistoryEntry_t> pEntry=PeekPath(iIndex);

	if (pEntry)
		m_iCurrent+=iIndex;

	return pEntry;
}

LPITEMIDLIST CHistoryManager::RetrieveAndValidateIdl(int iIndex)
{
	if ((m_iCurrent+iIndex)<0 || (m_iCurrent+iIndex)>m_nTotal)
		return NULL;

	LPITEMIDLIST pidl=m_Entries[m_iCurrent+iIndex-1]->CloneIdl();

	if (!pidl || !CheckIdl(pidl))
	{
		CoTaskMemFree(pidl);
		RemoveEntry(m_iCurrent+iIndex-1);

		/* The current folder moves down when an entry before it is removed. */
		if (iIndex<0)
			m_iCurrent--;

		return NULL;
	}

	// Update the current folder pointer to point to the folder that was selected
	m_iCurrent+=iIndex;
	return pidl;
}

int CHistoryManager::GetNumBackPathsStored(void)
{
	return m_iCurrent-1;
}

int CHistoryManager::GetNumForwardPathsStored(void)
{
	return m_nTotal-m_iCurrent;
}

void CHistoryManager::GetBackHistory(std::list<std::shared_ptr<HistoryEntry_t>> *lHistory)
{
	int iStartIndex=((m_iCurrent-1)>HISTORY_POPUP_ENTRIES) ? (m_iCurrent-1-HISTORY_POPUP_ENTRIES) : 0;
	for (int i=m_iCurrent-2; i>=iStartIndex; i--)
		lHistory->push_back(m_Entries[i]);
}

void CHistoryManager::GetForwardHistory(std::list<std::shared_ptr<HistoryEntry_t>> *lHistory)
{
	int iEndIndex=((m_nTotal-m_iCurrent)>HISTORY_POPUP_ENTRIES) ? (m_iCurrent+HISTORY_POPUP_ENTRIES) : m_nTotal;
	for (int i=m_iCurrent; i<iEndIndex;i++)
		lHistory->push_back(m_Entries[i]);
}

UINT CHistoryManager::CreateHistoryPopupMenu(HWND Parent,POINT *Origin,bool bBack)
{
	std::list<std::shared_ptr<HistoryEntry_t>> lHistory;
	int i=0;
	HMENU hMenu=CreatePopupMenu();

	if (bBack)
		GetBackHistory(&lHistory);
	else
		GetForwardHistory(&lHistory);

	for (const auto &pEntry : lHistory)
		AppendMenu(hMenu,MF_STRING,++i,pEntry->GetName().c_str());

	return TrackPopupMenu(hMenu,TPM_LEFTALIGN|TPM_RETURNCMD,Origin->x,Origin->y,0,Parent,0);
}
