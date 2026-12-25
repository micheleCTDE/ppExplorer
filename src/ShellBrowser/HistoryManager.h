#ifndef PATHMANAGER_INCLUDED
#define PATHMANAGER_INCLUDED

#include <list>
#include <memory>
#include <string>
#include <vector>
#include "../Storage/Location.h"

/* A folder that has been visited. The PIDL is used when there is one, since it keeps the way the folder was reached (through a
library or the Desktop, for example). The location is for a folder without one. */
struct HistoryEntry_t
{
	HistoryEntry_t(LPCITEMIDLIST pidlFolder);
	HistoryEntry_t(const NStorage::Location_t &FolderLocation,const std::wstring &strFolderName);
	~HistoryEntry_t();

	HistoryEntry_t(const HistoryEntry_t &)=delete;
	HistoryEntry_t &operator=(const HistoryEntry_t &)=delete;

	/* Returns a new PIDL of the folder, or NULL. It is freed with CoTaskMemFree(). */
	LPITEMIDLIST CloneIdl() const;

	/* A folder of a device driver, which has no PIDL. */
	bool IsLocationOnly() const { return !pidl && !Location.IsEmpty(); }

	/* The name of the folder, as shown in menus and tabs. */
	std::wstring GetName() const;

	NStorage::Location_t Location;
	LPITEMIDLIST   pidl;
	std::wstring   strName; // Only for a folder with no PIDL
};

class CHistoryManager
{
public:
	CHistoryManager();
	~CHistoryManager();

	int  GetNumBackPathsStored();
	int	 GetNumForwardPathsStored();
	UINT CreateHistoryPopupMenu(HWND Parent,POINT *Origin,bool bBack);
	void GetBackHistory(std::list<std::shared_ptr<HistoryEntry_t>> *lHistory);
	void GetForwardHistory(std::list<std::shared_ptr<HistoryEntry_t>> *lHistory);
	void StoreIdl(LPITEMIDLIST pidl);
	void StoreLocation(const NStorage::Location_t &Location,const std::wstring &strName);

	/* The entry that many steps away. RetrievePath() also moves to it. */
	std::shared_ptr<HistoryEntry_t> PeekPath(int iIndex) const;
	std::shared_ptr<HistoryEntry_t> RetrievePath(int iIndex);
	LPITEMIDLIST RetrieveAndValidateIdl(int iIndex);

private:
	int m_iRefCount;
	int m_iCurrent;			// Points one past the "current" path
	int m_nTotal;				// Points one past the end of the valid paths

	void Store(std::shared_ptr<HistoryEntry_t> pEntry);
	void RemoveEntry(int iStart);

	/* Has a slot for every position that has been used, which can be more than m_nTotal. */
	std::vector<std::shared_ptr<HistoryEntry_t>>	m_Entries;
};

#endif