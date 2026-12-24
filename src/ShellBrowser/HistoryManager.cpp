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
	if (m_iCurrent>=static_cast<int>(m_Entries.size()))
		m_Entries.resize(m_iCurrent+1);

	m_Entries[m_iCurrent++]=std::make_shared<HistoryEntry_t>(pidl);

	/* "Erases" entries forward of the current one. */
	m_nTotal=m_iCurrent;
}

void CHistoryManager::RemoveEntry(int iStart)
{
	for (int i=iStart; i<m_nTotal-1; i++)
		m_Entries[i]=m_Entries[i+1];
	m_nTotal--;
}

LPITEMIDLIST CHistoryManager::RetrievePath(int iIndex)
{
	if ((m_iCurrent+iIndex)<0 || (m_iCurrent+iIndex)>m_nTotal)
		return NULL;
	m_iCurrent+=iIndex;
	return m_Entries[m_iCurrent-1]->CloneIdl();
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

void CHistoryManager::GetBackHistory(std::list<LPITEMIDLIST> *lHistory)
{
	int iStartIndex=((m_iCurrent-1)>HISTORY_POPUP_ENTRIES) ? (m_iCurrent-1-HISTORY_POPUP_ENTRIES) : 0;
	for (int i=m_iCurrent-2; i>=iStartIndex; i--)
		lHistory->push_back(m_Entries[i]->CloneIdl());
}

void CHistoryManager::GetForwardHistory(std::list<LPITEMIDLIST> *lHistory)
{
	int iEndIndex=((m_nTotal-m_iCurrent)>HISTORY_POPUP_ENTRIES) ? (m_iCurrent+HISTORY_POPUP_ENTRIES) : m_nTotal;
	for (int i=m_iCurrent; i<iEndIndex;i++)
		lHistory->push_back(m_Entries[i]->CloneIdl());
}

UINT CHistoryManager::CreateHistoryPopupMenu(HWND Parent,POINT *Origin,bool bBack)
{
	TCHAR	szMenuText[MAX_PATH];
	std::list<LPITEMIDLIST> lHistory;
	int i=0;
	HMENU hMenu=CreatePopupMenu();
	if (bBack)
	{
		GetBackHistory(&lHistory);
		for each (auto entry in lHistory)
		{
			GetDisplayName(entry,szMenuText,SHGDN_INFOLDER);
			AppendMenu(hMenu,MF_STRING,++i,szMenuText);
		}
	}
	else
	{
		GetForwardHistory(&lHistory);
		for each (auto entry in lHistory)
		{
			GetDisplayName(entry,szMenuText,SHGDN_INFOLDER);
			AppendMenu(hMenu,MF_STRING,++i,szMenuText);
		}
	}

	return TrackPopupMenu(hMenu,TPM_LEFTALIGN|TPM_RETURNCMD,Origin->x,Origin->y,0,Parent,0);
}