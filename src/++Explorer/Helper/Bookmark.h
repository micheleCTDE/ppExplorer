#ifndef BOOKMARK_INCLUDED
#define BOOKMARK_INCLUDED

#include <list>
#include <memory>

#define BOOKMARK_TYPE_FOLDER	0
#define BOOKMARK_TYPE_BOOKMARK	1

#define GROUP_NAME_MAX_CHARS	256

typedef struct
{
	TCHAR	szItemName[GROUP_NAME_MAX_CHARS];
	bool bShowOnToolbar;
	int	Type;
	TCHAR	szLocation[MAX_PATH];
	void *pHandle;
} Bookmark_t;

class CBookmark
{
public:

	CBookmark();
	~CBookmark();

	void	GetRoot(Bookmark_t *pRoot);
	bool 	GetChild(Bookmark_t *pParent,Bookmark_t *pChild);
	bool	GetChildFolder(Bookmark_t *pParent,Bookmark_t *pChildFolder);
	bool	GetNextBookmarkSibling(Bookmark_t *pParent,Bookmark_t *pSibling);
	bool	GetNextFolderSibling(Bookmark_t *pParent,Bookmark_t *pFolderSibling);
	void	CreateNewBookmark(void *pParentHandle,Bookmark_t *pFolder);
	void	DeleteBookmark(void *pBookmarkHandle);
	void	UpdateBookmark(void *pBookmarkHandle,Bookmark_t *pUpdatedBookmark);
	void	RetrieveBookmark(void *pBookmarkHandle,Bookmark_t *pBookmark);
	void	SwapBookmarks(Bookmark_t *pBookmark1,Bookmark_t *pBookmark2);

private:

	typedef struct
	{
		TCHAR	szItemName[GROUP_NAME_MAX_CHARS];
		bool bShowOnToolbar;
		int Type;
		TCHAR	szLocation[MAX_PATH];

		void *Parent;
		void *PreviousSibling;
		void *NextSibling;
		void *FirstChild;
	} BookmarkInternal_t;

	/* The root of the bookmark heirarchy. */
	BookmarkInternal_t m_Root;

	void	ImportBookmarkInternal(BookmarkInternal_t *pbi,Bookmark_t *pBookmark);
	void	ExportBookmarkInternal(BookmarkInternal_t *pbi,Bookmark_t *pBookmark);
};

/* Common base for the items stored in a bookmark folder. */
class BookmarkItem
{
public:
	virtual ~BookmarkItem() {}
};

class Bookmark;
class BookmarkFolder;

typedef std::list<std::shared_ptr<BookmarkItem>> BookmarkItemList;

class BookmarkFolder : public BookmarkItem
{
public:

	BookmarkFolder(const std::wstring &strName,const std::wstring &strDescription);
	~BookmarkFolder();

	UINT			GetID();

	std::wstring	GetName();
	std::wstring	GetDescription();

	void			SetName(const std::wstring &strName);
	void			SetDescription(const std::wstring &strDescription);

	BookmarkItemList::iterator	begin();
	BookmarkItemList::iterator	end();

	void			InsertBookmark(std::shared_ptr<BookmarkItem> pItem,UINT uPosition);
	void			InsertBookmarkFolder();

	void			RemoveBookmark();
	void			RemoveBookmarkFolder();

	void			GetBookmark(UINT uID);
	void			GetBookmarkFolder(UINT uID);

	void			GetIterator();

private:

	static UINT		m_IDCounter;
	UINT			m_ID;

	std::wstring	m_strName;
	std::wstring	m_strDescription;

	/* List of child folders and bookmarks. Note that
	the ordering within this list defines the ordering
	between child items (i.e. there is no explicit
	ordering). */
	BookmarkItemList	m_ChildList;
};

class Bookmark : public BookmarkItem
{
public:

	Bookmark(const std::wstring &strName,LPITEMIDLIST pidlLocation,const std::wstring &strDescription);
	~Bookmark();

	UINT			GetID();

	std::wstring	GetName();
	void			GetLocation();
	std::wstring	GetDescription();

	void			SetName(const std::wstring &strName);
	void			SetLocation();
	void			SetDescription(const std::wstring &strDescription);

private:

	static UINT		m_IDCounter;
	UINT			m_ID;

	std::wstring	m_strName;
	LPITEMIDLIST	m_pidlLocation;
	std::wstring	m_strDescription;
};

#endif