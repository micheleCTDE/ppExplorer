#ifndef DISKLISTING_INCLUDED
#define DISKLISTING_INCLUDED

#include <functional>
#include "../Storage/Location.h"

/* Lists a folder of a disk or network share through its storage provider, and gets each item the shell PIDL that the list view
needs for icons, context menus and drag and drop. The list view and the tree both use this. */

/* Returns the location of a folder, or an empty one if it has no path. The disk is not read, so this can be called on the
main thread. */
NStorage::Location_t GetDiskLocation(LPCITEMIDLIST pidlFolder);

/* The reverse of GetDiskLocation(): returns the PIDL of a location, or NULL if there is none. The disk is read. The PIDL is
freed with CoTaskMemFree(). */
LPITEMIDLIST GetLocationIdl(const NStorage::Location_t &Location);

/* Called for each item. The PIDL is relative to the folder, and only valid during the call. */
typedef std::function<void(LPCITEMIDLIST pidlRelative,const WIN32_FIND_DATAW &wfd)> DiskItemFn;

/* Calls fn for the items that the shell would show in the folder. Returns false if the folder was not listed, because it is not
a plain folder on disk (a zip file, or one with a view of its own) or could not be read. The shell then has to be asked,
which also lets it prompt for what it needs (a password or a disk). The calling thread must have initialised COM, in a single
threaded apartment. With bFoldersOnly, fn is only called for directories. */
bool ListDiskFolder(const NStorage::Location_t &Location,IShellFolder *pShellFolder,const volatile LONG *plCancelled,
	const DiskItemFn &fn,bool bFoldersOnly=false);

#endif
