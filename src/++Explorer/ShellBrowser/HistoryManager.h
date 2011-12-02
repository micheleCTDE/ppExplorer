#ifndef PATHMANAGER_INCLUDED
#define PATHMANAGER_INCLUDED

#include <list>

#define DEFAULT_ALLOCATION	10

class CHistoryManager
{
public:
	CHistoryManager();
	~CHistoryManager();

	int  GetNumBackPathsStored(void);
	int	 GetNumForwardPathsStored(void);
	UINT CreateHistoryPopupMenu(HWND Parent,POINT *Origin,bool bBack);
	void GetBackHistory(std::list<LPITEMIDLIST> *lHistory);
	void GetForwardHistory(std::list<LPITEMIDLIST> *lHistory);
	void StoreIdl(LPITEMIDLIST pidl);
	LPITEMIDLIST RetrievePath(int iIndex);
	LPITEMIDLIST RetrievePathWithoutUpdate(int iIndex);
	LPITEMIDLIST RetrieveAndValidateIdl(int iIndex);

private:
	int m_iRefCount;
	int m_iCurrent;			// Points one past the "current" path
	int m_nTotal;				// Points one past the end of the valid paths
	int m_nAllocated;		// Number of paths allocated

	void ShiftIdlArray(int iStart);

	LPITEMIDLIST *ppidlList;
};

#endif