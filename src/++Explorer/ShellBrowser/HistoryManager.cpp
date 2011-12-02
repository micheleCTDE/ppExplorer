#include "stdafx.h"
#include <list>
#include "HistoryManager.h"
#include "../Helper/Helper.h"
#include "../Helper/ShellHelper.h"

#define HISTORY_POPUP_ENTRIES		20


CHistoryManager::CHistoryManager()
{
	m_iRefCount=1;
	m_iCurrent=0;
	m_nAllocated=DEFAULT_ALLOCATION;
	ppidlList=(LPITEMIDLIST *)malloc(m_nAllocated * sizeof(LPITEMIDLIST));
	m_nTotal=0;
}

CHistoryManager::~CHistoryManager()
{
}

void CHistoryManager::StoreIdl(LPITEMIDLIST pidl)
{
	/* Check if the number of idl's stored has reached the number of
	spaces allocated. If so, allocate a new block. */
	if(m_iCurrent >= (m_nAllocated - 1))
	{
		m_nAllocated += DEFAULT_ALLOCATION;

		ppidlList = (LPITEMIDLIST *)realloc(ppidlList,
		m_nAllocated * sizeof(LPITEMIDLIST));
	}

	ppidlList[m_iCurrent++] = ILClone(pidl);

	/* "Erases" idl's forward of the current one. */
	m_nTotal = m_iCurrent;
}

void CHistoryManager::ShiftIdlArray(int iStart)
{
	for (int i=iStart; i<m_nTotal-1; i++)
		ppidlList[i]=ppidlList[i+1];
	m_nTotal--;
}

LPITEMIDLIST CHistoryManager::RetrievePath(int iIndex)
{
	if ((m_iCurrent+iIndex)<0 || (m_iCurrent+iIndex)>m_nTotal)
		return NULL;
	m_iCurrent+=iIndex;
	return ILClone(ppidlList[m_iCurrent-1]);
}

LPITEMIDLIST CHistoryManager::RetrievePathWithoutUpdate(int iIndex)
{
	if ((m_iCurrent+iIndex)<0 || (m_iCurrent+iIndex)>m_nTotal)
		return NULL;
	return ILClone(ppidlList[m_iCurrent+iIndex-1]);
}

LPITEMIDLIST CHistoryManager::RetrieveAndValidateIdl(int iIndex)
{
	if ((m_iCurrent+iIndex)<0 || (m_iCurrent+iIndex)>m_nTotal)
		return NULL;

	if (!CheckIdl(ppidlList[m_iCurrent+iIndex-1]))
	{
		CoTaskMemFree(ppidlList[m_iCurrent+iIndex-1]);
		ShiftIdlArray(m_iCurrent+iIndex-1);
		return NULL;
	}

	// Update the current folder pointer to point to the folder that was selected
	m_iCurrent+=iIndex;
	return ILClone(ppidlList[m_iCurrent-1]);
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
		lHistory->push_back(ILClone(ppidlList[i]));
}

void CHistoryManager::GetForwardHistory(std::list<LPITEMIDLIST> *lHistory)
{
	int iEndIndex=((m_nTotal-m_iCurrent)>HISTORY_POPUP_ENTRIES) ? (m_iCurrent+HISTORY_POPUP_ENTRIES) : m_nTotal;
	for (int i=m_iCurrent; i<iEndIndex;i++)
		lHistory->push_back(ILClone(ppidlList[i]));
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