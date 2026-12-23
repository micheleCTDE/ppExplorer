#include "stdafx.h"
#include <memory>
#include <vector>
#include "Operations.h"
#include "Paths.h"

using namespace NStorage;

namespace
{
	const ULONG COPY_BUFFER_SIZE=256*1024;

	/* An ItemInfo_t that owns its name. */
	struct Item_t
	{
		std::wstring	strName;
		ItemInfo_t		Info;
	};

	struct ItemCollector : public IItemSink
	{
		std::vector<Item_t> Items;

		void OnItem(const ItemInfo_t &Info) override
		{
			Item_t Item={Info.pszName,Info};
			Item.Info.pszName=nullptr;
			Item.Info.pFindData=nullptr;
			Items.push_back(Item);
		}
	};

	struct StreamReleaser
	{
		void operator()(IStream *pStream) const
		{
			pStream->Release();
		}
	};

	typedef std::unique_ptr<IStream,StreamReleaser> StreamPtr;

	/* A temporary file that is removed when the object goes out of scope. */
	class CStagingFile
	{
	public:

		~CStagingFile()
		{
			m_pStream.reset();

			if (m_szPath[0]!=L'\0')
				DeleteFileW(m_szPath);
		}

		HRESULT Open()
		{
			WCHAR szFolder[MAX_PATH+1];

			if (!GetTempPathW(ARRAYSIZE(szFolder),szFolder) || !GetTempFileNameW(szFolder,L"ppx",0,m_szPath))
				return HRESULT_FROM_WIN32(GetLastError());

			IStream *pStream=nullptr;
			HRESULT hr=SHCreateStreamOnFileEx(m_szPath,STGM_READWRITE|STGM_SHARE_EXCLUSIVE,FILE_ATTRIBUTE_TEMPORARY,FALSE,nullptr,&pStream);
			m_pStream.reset(pStream);

			return hr;
		}

		IStream *Stream()
		{
			return m_pStream.get();
		}

	private:

		WCHAR		m_szPath[MAX_PATH]={0};
		StreamPtr	m_pStream;
	};

	struct Context_t
	{
		IStorageProvider		*pSource;
		IStorageProvider		*pDestination;
		const TransferOptions_t	*pOptions;

		bool IsCancelled() const
		{
			return pOptions->pCancel && pOptions->pCancel->IsCancelled();
		}
	};

	HRESULT Cancelled()
	{
		return HRESULT_FROM_WIN32(ERROR_CANCELLED);
	}

	/* S_OK with the item, S_FALSE if there is none, or a failure. */
	HRESULT FindItem(IStorageProvider *pProvider,const std::wstring &strPath,Item_t *pItem)
	{
		ItemCollector Collector;
		HRESULT hr=pProvider->GetItemInfo(strPath.c_str(),&Collector);

		if (hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || hr==HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
			return S_FALSE;

		if (FAILED(hr))
			return hr;

		if (Collector.Items.empty())
			return E_UNEXPECTED;

		*pItem=Collector.Items.front();

		return S_OK;
	}

	/* A name that is not yet used in the folder, in the form "name - Copy.ext", "name - Copy (2).ext" and so on. */
	HRESULT BuildFreeName(IStorageProvider *pProvider,const std::wstring &strFolder,const std::wstring &strName,
		bool bFolder,std::wstring *pstrFreeName)
	{
		size_t uDot=bFolder ? std::wstring::npos : strName.find_last_of(L'.');

		if (uDot==0)
			uDot=std::wstring::npos;

		std::wstring strBase=strName.substr(0,uDot);
		std::wstring strExtension=(uDot==std::wstring::npos) ? std::wstring() : strName.substr(uDot);

		for (int i=1; i<1000; i++)
		{
			std::wstring strCandidate=strBase+L" - Copy";

			if (i>1)
				strCandidate+=L" ("+std::to_wstring(i)+L")";

			strCandidate+=strExtension;

			Item_t Existing;
			HRESULT hr=FindItem(pProvider,JoinPath(strFolder,strCandidate),&Existing);

			if (FAILED(hr))
				return hr;

			if (hr==S_FALSE)
			{
				*pstrFreeName=strCandidate;
				return S_OK;
			}
		}

		return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
	}

	/* Copies everything from one stream to the other. pProgress may be null. */
	HRESULT PumpStream(const Context_t &Context,IStream *pFrom,IStream *pTo,IProgress *pProgress,ULONGLONG *pullCopied)
	{
		std::vector<BYTE> Buffer(COPY_BUFFER_SIZE);
		*pullCopied=0;

		for (;;)
		{
			if (Context.IsCancelled())
				return Cancelled();

			ULONG ulRead=0;
			HRESULT hr=pFrom->Read(Buffer.data(),COPY_BUFFER_SIZE,&ulRead);

			if (FAILED(hr))
				return hr;

			if (ulRead==0)
				return S_OK;

			ULONG ulWritten=0;
			hr=pTo->Write(Buffer.data(),ulRead,&ulWritten);

			if (FAILED(hr))
				return hr;

			if (ulWritten!=ulRead)
				return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);

			*pullCopied+=ulRead;

			if (pProgress)
				pProgress->OnBytesCopied(ulRead);
		}
	}

	/* Writes the content of the source file as a new file, which only appears if the whole content arrived. */
	HRESULT CopyFileContent(const Context_t &Context,const std::wstring &strSource,const Item_t &Source,
		const std::wstring &strFolder,const std::wstring &strName)
	{
		IStream *pStream=nullptr;
		HRESULT hr=Context.pSource->OpenRead(strSource.c_str(),&pStream);

		if (FAILED(hr))
			return hr;

		StreamPtr pInput(pStream);
		CStagingFile Staging;
		ULONGLONG ullCopied=0;

		/* A phone cannot read and write together, so a copy inside it goes through a file on disk. */
		bool bStage=Context.pSource==Context.pDestination &&
			(Context.pSource->GetProviderFlags() & PROVIDER_SINGLE_STREAM);

		if (bStage)
		{
			hr=Staging.Open();

			if (SUCCEEDED(hr))
				hr=PumpStream(Context,pInput.get(),Staging.Stream(),nullptr,&ullCopied);

			if (SUCCEEDED(hr))
			{
				LARGE_INTEGER liStart={0};
				hr=Staging.Stream()->Seek(liStart,STREAM_SEEK_SET,nullptr);
			}

			pInput.reset();

			if (FAILED(hr))
				return hr;
		}

		ItemInfo_t NewItem=Source.Info;
		NewItem.pszName=strName.c_str();

		pStream=nullptr;
		hr=Context.pDestination->Create(strFolder.c_str(),NewItem,&pStream);

		if (FAILED(hr))
			return hr;

		StreamPtr pOutput(pStream);
		hr=PumpStream(Context,bStage ? Staging.Stream() : pInput.get(),pOutput.get(),Context.pOptions->pProgress,&ullCopied);

		/* A short read would otherwise pass for a complete copy, and a move would then delete the only full one. */
		if (SUCCEEDED(hr) && Source.Info.bSizeKnown && ullCopied!=Source.Info.ullSize)
			hr=HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);

		pInput.reset();

		if (SUCCEEDED(hr))
			hr=pOutput->Commit(STGC_DEFAULT);

		return hr;
	}

	/* Replaces an existing file. The new content is written under a temporary name first, so the old file is kept if the copy
	fails. */
	HRESULT ReplaceFileContent(const Context_t &Context,const std::wstring &strSource,const Item_t &Source,
		const std::wstring &strFolder,const std::wstring &strName)
	{
		GUID Guid;
		WCHAR szGuid[64];

		if (FAILED(CoCreateGuid(&Guid)) || !StringFromGUID2(Guid,szGuid,ARRAYSIZE(szGuid)))
			return E_FAIL;

		std::wstring strTemporary=std::wstring(L"ppExplorer")+szGuid+L".tmp";
		HRESULT hr=CopyFileContent(Context,strSource,Source,strFolder,strTemporary);

		if (FAILED(hr))
			return hr;

		std::wstring strTemporaryPath=JoinPath(strFolder,strTemporary);
		hr=Context.pDestination->Delete(JoinPath(strFolder,strName).c_str(),DELETE_PERMANENT,nullptr);

		if (FAILED(hr))
		{
			Context.pDestination->Delete(strTemporaryPath.c_str(),DELETE_PERMANENT,nullptr);
			return hr;
		}

		/* If this fails, the new content stays under its temporary name rather than being lost. */
		return Context.pDestination->Rename(strTemporaryPath.c_str(),strName.c_str());
	}

	HRESULT TransferItem(const Context_t &Context,const std::wstring &strSource,const Item_t &Source,const std::wstring &strFolder)
	{
		if (Context.IsCancelled())
			return Cancelled();

		bool bMove=Context.pOptions->bMove;
		bool bFolder=(Source.Info.dwFlags & ITEM_FOLDER)!=0;
		bool bSameProvider=Context.pSource==Context.pDestination;

		if (Context.pOptions->pProgress)
			Context.pOptions->pProgress->OnItemStarted(Source.strName.c_str());

		std::wstring strName=Source.strName;
		bool bSameFolder=bSameProvider && NamesEqual(ParentPath(strSource),strFolder);

		if (bSameFolder && bMove)
			return S_OK;

		Item_t Existing;
		HRESULT hr=FindItem(Context.pDestination,JoinPath(strFolder,strName),&Existing);

		if (FAILED(hr))
			return hr;

		bool bExists=(hr==S_OK);
		bool bReplace=false;
		bool bMerge=false;

		if (bExists)
		{
			ConflictAction_t Action=CONFLICT_KEEP_BOTH;

			/* A copy next to the original always keeps both. */
			if (!bSameFolder)
			{
				Action=Context.pOptions->pResolver ?
					Context.pOptions->pResolver->Resolve(strName.c_str(),bFolder) : CONFLICT_SKIP;
			}

			if (Action==CONFLICT_CANCEL)
				return Cancelled();

			if (Action==CONFLICT_SKIP)
				return S_FALSE;

			if (Action==CONFLICT_REPLACE)
			{
				/* A file never replaces a folder, or the other way round. */
				if (bFolder!=((Existing.Info.dwFlags & ITEM_FOLDER)!=0))
					return S_FALSE;

				/* Nor does anything replace or merge with a folder that it is inside, which would delete items just moved there. */
				if (bSameProvider && IsSameOrInside(strSource,JoinPath(strFolder,strName)))
					return E_INVALIDARG;

				bMerge=bFolder;
				bReplace=!bFolder;
			}
			else
			{
				hr=BuildFreeName(Context.pDestination,strFolder,strName,bFolder,&strName);

				if (FAILED(hr))
					return hr;
			}
		}

		/* The provider does the work itself where it can. It keeps the name, so only when nothing is in the way. */
		if (bSameProvider && !bExists)
		{
			if (bMove && (Source.Info.dwCapabilities & CAP_MOVE))
				hr=Context.pSource->MoveWithin(strSource.c_str(),strFolder.c_str());
			else if (!bMove)
				hr=Context.pSource->CopyWithin(strSource.c_str(),strFolder.c_str());
			else
				hr=E_NOTIMPL;

			if (hr!=E_NOTIMPL)
				return hr;
		}

		if (!(Source.Info.dwCapabilities & CAP_COPY) || (bMove && !(Source.Info.dwCapabilities & CAP_DELETE)))
			return E_ACCESSDENIED;

		if (!bFolder)
		{
			hr=bReplace ? ReplaceFileContent(Context,strSource,Source,strFolder,strName) :
				CopyFileContent(Context,strSource,Source,strFolder,strName);

			if (SUCCEEDED(hr) && bMove)
				hr=Context.pSource->Delete(strSource.c_str(),DELETE_PERMANENT,Context.pOptions->pCancel);

			return hr;
		}

		if (!bMerge)
		{
			hr=Context.pDestination->CreateFolder(strFolder.c_str(),strName.c_str());

			if (FAILED(hr))
				return hr;
		}

		/* The items are listed before any is moved, so that nothing is removed while the folder is being enumerated. */
		ItemCollector Children;
		hr=Context.pSource->Enumerate(strSource.c_str(),&Children,Context.pOptions->pCancel);

		if (FAILED(hr))
			return hr;

		bool bSkipped=false;
		std::wstring strNewFolder=JoinPath(strFolder,strName);

		for (const Item_t &Child : Children.Items)
		{
			hr=TransferItem(Context,JoinPath(strSource,Child.strName),Child,strNewFolder);

			if (FAILED(hr))
				return hr;

			if (hr==S_FALSE)
				bSkipped=true;
		}

		if (bSkipped)
			return S_FALSE;

		/* Everything inside has been moved, so only the empty folder is left. */
		return bMove ? Context.pSource->Delete(strSource.c_str(),DELETE_PERMANENT,Context.pOptions->pCancel) : S_OK;
	}
}

HRESULT NStorage::Transfer(IStorageProvider *pSource,const std::wstring &strSource,IStorageProvider *pDestination,
	const std::wstring &strDestinationFolder,const TransferOptions_t &Options)
{
	if (!pSource || !pDestination || strSource.empty())
		return E_INVALIDARG;

	Item_t Source;
	HRESULT hr=FindItem(pSource,strSource,&Source);

	if (hr!=S_OK)
		return (hr==S_FALSE) ? HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) : hr;

	Item_t Destination;
	hr=FindItem(pDestination,strDestinationFolder,&Destination);

	if (hr!=S_OK)
		return (hr==S_FALSE) ? HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND) : hr;

	if (!(Destination.Info.dwFlags & ITEM_FOLDER) || !(Destination.Info.dwCapabilities & CAP_CREATE))
		return E_ACCESSDENIED;

	/* A folder cannot be put inside itself. */
	if (pSource==pDestination && IsSameOrInside(strDestinationFolder,strSource))
		return E_INVALIDARG;

	Context_t Context={pSource,pDestination,&Options};

	return TransferItem(Context,strSource,Source,strDestinationFolder);
}

HRESULT NStorage::DeleteItem(IStorageProvider *pProvider,const std::wstring &strPath,DWORD dwFlags,ICancel *pCancel)
{
	if (!pProvider || strPath.empty())
		return E_INVALIDARG;

	Item_t Item;
	HRESULT hr=FindItem(pProvider,strPath,&Item);

	if (hr!=S_OK)
		return (hr==S_FALSE) ? HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) : hr;

	if (!(Item.Info.dwCapabilities & CAP_DELETE))
		return E_ACCESSDENIED;

	return pProvider->Delete(strPath.c_str(),dwFlags,pCancel);
}

HRESULT NStorage::RenameItem(IStorageProvider *pProvider,const std::wstring &strPath,const std::wstring &strNewName)
{
	if (!pProvider || strPath.empty() || !IsValidName(strNewName))
		return E_INVALIDARG;

	Item_t Item;
	HRESULT hr=FindItem(pProvider,strPath,&Item);

	if (hr!=S_OK)
		return (hr==S_FALSE) ? HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) : hr;

	if (!(Item.Info.dwCapabilities & CAP_RENAME))
		return E_ACCESSDENIED;

	return pProvider->Rename(strPath.c_str(),strNewName.c_str());
}

HRESULT NStorage::NewFolder(IStorageProvider *pProvider,const std::wstring &strParent,std::wstring *pstrNewPath)
{
	if (!pProvider)
		return E_INVALIDARG;

	std::wstring strName=L"New Folder";

	for (int i=2; i<1000; i++)
	{
		HRESULT hr=pProvider->CreateFolder(strParent.c_str(),strName.c_str());

		if (hr!=HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS))
		{
			if (SUCCEEDED(hr) && pstrNewPath)
				*pstrNewPath=JoinPath(strParent,strName);

			return hr;
		}

		strName=L"New Folder ("+std::to_wstring(i)+L")";
	}

	return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
}
