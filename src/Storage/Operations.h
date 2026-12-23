#ifndef STORAGEOPERATIONS_INCLUDED
#define STORAGEOPERATIONS_INCLUDED

#include <string>
#include "Storage.h"

/* The file operations of the application. They work the same way on every provider, and between providers. All of them block,
so the application calls them from a worker thread. */
namespace NStorage
{
	enum ConflictAction_t
	{
		CONFLICT_SKIP,
		CONFLICT_REPLACE,	// Replaces a file, or merges a folder into the existing one
		CONFLICT_KEEP_BOTH,
		CONFLICT_CANCEL
	};

	struct IConflictResolver
	{
		virtual ConflictAction_t Resolve(LPCWSTR pszName,bool bFolder)=0;
	};

	struct TransferOptions_t
	{
		bool				bMove=false;
		IConflictResolver	*pResolver=nullptr;	// Without one, items that already exist are skipped
		IProgress			*pProgress=nullptr;
		ICancel				*pCancel=nullptr;
	};

	/* Copies or moves a file or folder into a folder. Returns S_FALSE if anything was skipped. A move never removes an item
	before its copy is complete. */
	HRESULT	Transfer(IStorageProvider *pSource,const std::wstring &strSource,IStorageProvider *pDestination,
		const std::wstring &strDestinationFolder,const TransferOptions_t &Options);

	HRESULT	DeleteItem(IStorageProvider *pProvider,const std::wstring &strPath,DWORD dwFlags=0,ICancel *pCancel=nullptr);
	HRESULT	RenameItem(IStorageProvider *pProvider,const std::wstring &strPath,const std::wstring &strNewName);

	/* Creates "New Folder", or "New Folder (2)" and so on. */
	HRESULT	NewFolder(IStorageProvider *pProvider,const std::wstring &strParent,std::wstring *pstrNewPath);
}

#endif
