#ifndef STORAGE_INCLUDED
#define STORAGE_INCLUDED

#include <windows.h>
#include <objidl.h>

/* The interface between the application and every kind of storage (disks, phones). A provider may live in a DLL of its own, so
only COM-style interfaces, plain structs and strings owned by the caller cross it. Implementations must not let C++ exceptions
escape.

A path is relative to the root of its provider, with '\' between the parts and none at either end. The empty string is the root,
and the folders in the root are the devices (or drives) of the provider. */
namespace NStorage
{
	/* Changes whenever anything in this header changes in a way that breaks a driver built against an older one. */
	const UINT INTERFACE_VERSION=4;

	enum
	{
		ITEM_FOLDER=0x1,
		ITEM_HIDDEN=0x2,
		ITEM_SYSTEM=0x4,

		CAP_COPY=0x1,		// The content can be read
		CAP_RENAME=0x2,
		CAP_DELETE=0x4,
		CAP_MOVE=0x8,		// The provider can move the item itself
		CAP_CREATE=0x10,	// Folders only: items can be created in it
		CAP_RECYCLE=0x20,	// A delete can be undone

		/* The provider cannot read and write at the same time (a phone). */
		PROVIDER_SINGLE_STREAM=0x1,

		/* Delete for good. Without it, an item with CAP_RECYCLE can be restored afterwards. */
		DELETE_PERMANENT=0x1
	};

	struct ItemInfo_t
	{
		LPCWSTR		pszName;		// Only valid during the call that receives the struct
		DWORD		dwFlags;		// ITEM_*
		DWORD		dwCapabilities;	// CAP_*
		ULONGLONG	ullSize;
		FILETIME	ftModified;
		BOOL		bSizeKnown;
		BOOL		bDateKnown;

		/* Everything a disk knows about the item. Only set when listing a disk folder, and only valid during the call. */
		const WIN32_FIND_DATAW *pFindData;
	};

	struct Space_t
	{
		ULONGLONG	ullTotal;
		ULONGLONG	ullFree;
	};

	enum ChangeType_t
	{
		CHANGE_CREATED,
		CHANGE_DELETED,
		CHANGE_RENAMED,		// Also used when an item is moved
		CHANGE_MODIFIED
	};

	struct IItemSink
	{
		virtual void OnItem(const ItemInfo_t &Item)=0;
	};

	struct IStringSink
	{
		virtual void OnString(LPCWSTR pszString)=0;
	};

	struct ICancel
	{
		virtual bool IsCancelled()=0;
	};

	struct IProgress
	{
		virtual void OnItemStarted(LPCWSTR pszName)=0;
		virtual void OnBytesCopied(ULONGLONG ullBytes)=0;
	};

	/* May be called on any thread. pszNewPath is only set for CHANGE_RENAMED. */
	struct IChangeSink
	{
		virtual void OnChange(LPCWSTR pszProviderId,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath)=0;
	};

	/* Methods that change something fail with HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS) rather than overwrite an item, and
	raise a change event once they succeed. */
	struct IStorageProvider : public IUnknown
	{
		virtual LPCWSTR	GetId()=0;
		virtual DWORD	GetProviderFlags()=0;	// PROVIDER_*

		/* Turns a path as typed by the user into the form that the provider uses. */
		virtual HRESULT	Parse(LPCWSTR pszInput,IStringSink *pSink)=0;

		/* The reverse of Parse(): the path as it is shown to the user. A provider may keep an ID in its paths where the
		user sees a name (a phone). Parse() accepts the result. */
		virtual HRESULT	GetDisplayPath(LPCWSTR pszPath,IStringSink *pSink)=0;

		virtual HRESULT	GetItemInfo(LPCWSTR pszPath,IItemSink *pSink)=0;
		virtual HRESULT	Enumerate(LPCWSTR pszFolder,IItemSink *pSink,ICancel *pCancel)=0;

		virtual HRESULT	CreateFolder(LPCWSTR pszParent,LPCWSTR pszName)=0;
		virtual HRESULT	Rename(LPCWSTR pszPath,LPCWSTR pszNewName)=0;

		/* Deletes a folder together with its contents. */
		virtual HRESULT	Delete(LPCWSTR pszPath,DWORD dwFlags,ICancel *pCancel)=0;	// DELETE_*

		/* Copy or move within the provider, keeping the name. Return E_NOTIMPL if the provider cannot do it itself, and
		the caller then does it through the streams. */
		virtual HRESULT	CopyWithin(LPCWSTR pszPath,LPCWSTR pszFolder)=0;
		virtual HRESULT	MoveWithin(LPCWSTR pszPath,LPCWSTR pszFolder)=0;

		virtual HRESULT	OpenRead(LPCWSTR pszPath,IStream **ppStream)=0;

		/* The new file only exists once Commit() succeeds on the stream. A stream released without it leaves nothing. */
		virtual HRESULT	Create(LPCWSTR pszFolder,const ItemInfo_t &Item,IStream **ppStream)=0;

		virtual HRESULT	GetSpace(LPCWSTR pszPath,Space_t *pSpace)=0;

		/* A picture of a file, no more than uSize pixels wide or high. The caller deletes it with DeleteObject(). Returns
		E_NOTIMPL if the provider has none to give, and *phBitmap is then NULL. */
		virtual HRESULT	GetThumbnail(LPCWSTR pszPath,UINT uSize,HBITMAP *phBitmap)=0;

		virtual HRESULT	Watch(IChangeSink *pSink)=0;
		virtual HRESULT	Unwatch(IChangeSink *pSink)=0;
	};

	/* The function that a driver DLL exports, under the name "CreateStorageProvider". */
	typedef HRESULT (__stdcall *CreateStorageProviderFn)(UINT uInterfaceVersion,IStorageProvider **ppProvider);
}

#endif
