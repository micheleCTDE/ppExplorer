#ifndef SHELLFILEOPERATIONS_INCLUDED
#define SHELLFILEOPERATIONS_INCLUDED

#include <list>
#include <string>

/* Operations on shell items that may have no file system path (for example,
items inside a phone). They use IFileOperation, which works from shell items
rather than from paths. */
namespace NShellFileOperations
{
	/* The items are deleted permanently, since items inside a device have no
	Recycle Bin. The caller is responsible for asking the user first. */
	HRESULT	DeleteItems(HWND hwnd,const std::list<LPITEMIDLIST> &pidlList);
	HRESULT	RenameItem(LPCITEMIDLIST pidlItem,const std::wstring &strNewName);

	/* On success, *ppidlNewFolder is the relative PIDL of the new folder, which the caller frees. */
	HRESULT	NewFolder(LPCITEMIDLIST pidlDirectory,LPITEMIDLIST *ppidlNewFolder);

	/* Copies (or moves, if the data asks for it) the items in pDataObject into the folder.
	The display names of the items are returned in pItemNames, if it is not NULL. */
	HRESULT	TransferDataObject(HWND hwnd,IDataObject *pDataObject,LPCITEMIDLIST pidlDestination,std::list<std::wstring> *pItemNames,DWORD dwDropEffect=DROPEFFECT_NONE);
	/* If dwDropEffect is DROPEFFECT_MOVE or DROPEFFECT_COPY (a drag and drop), it decides, instead of the preferred drop effect of the data. */

	/* Builds a data object for items in a folder, which can be placed on the clipboard or dragged. If bMove is true, the data
	asks for the items to be moved when they are pasted (that is, they are cut). */
	HRESULT	CreateDataObjectForItems(LPCITEMIDLIST pidlDirectory,const std::list<LPITEMIDLIST> &pidlRelativeList,IDataObject **ppDataObject,bool bMove=false);

	BOOL	IsFolderWritable(LPCITEMIDLIST pidlDirectory);

	/* Returns TRUE for an item with no file system path that the shell can delete, which is the case for items inside a device.
	The shell's own delete does not tell this program about the change, since nothing watches a device. */
	BOOL	IsDeletableDeviceItem(LPCITEMIDLIST pidl);

	/* Looks for a child of the folder with the given display name. Returns S_OK and the child's relative PIDL (which the caller
	frees) if it exists, or S_FALSE if not. */
	HRESULT	FindChild(LPCITEMIDLIST pidlDirectory,const std::wstring &strName,LPITEMIDLIST *ppidlChild);
}

#endif