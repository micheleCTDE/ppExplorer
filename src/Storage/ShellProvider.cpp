#include "stdafx.h"
#include <shlobj.h>
#include <shobjidl.h>
#include <algorithm>
#include <cwctype>
#include <mutex>
#include <string>
#include <vector>
#include "Paths.h"
#include "ShellProvider.h"

using namespace NStorage;

namespace
{
	HRESULT LastError()
	{
		return HRESULT_FROM_WIN32(GetLastError());
	}

	HRESULT Cancelled()
	{
		return HRESULT_FROM_WIN32(ERROR_CANCELLED);
	}

	HRESULT AlreadyExists()
	{
		return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
	}

	bool IsUncPath(const std::wstring &strPath)
	{
		return strPath.size()>2 && strPath[0]==L'\\' && strPath[1]==L'\\';
	}

	/* A name that can be given to a new item. Windows drops a trailing dot or space, so such a name would not be the one that
	the item ends up with. */
	bool IsUsableName(const std::wstring &strName)
	{
		return IsValidName(strName) && strName.back()!=L'.' && strName.back()!=L' ';
	}

	/* Only full paths are accepted. A relative one would be taken from the current folder of the process, and an operation
	could then change something other than what was meant. */
	bool IsValidPath(const std::wstring &strPath)
	{
		size_t uStart;

		if (IsUncPath(strPath))
			uStart=2;
		else if (strPath.size()>=2 && iswalpha(strPath[0]) && strPath[1]==L':' && (strPath.size()==2 || strPath[2]==L'\\'))
			uStart=(strPath.size()==2) ? 2 : 3;
		else
			return false;

		if (strPath.back()==L'\\')
			return false;

		int iParts=0;

		while (uStart<strPath.size())
		{
			size_t uEnd=strPath.find(L'\\',uStart);

			if (uEnd==std::wstring::npos)
				uEnd=strPath.size();

			if (!IsValidName(strPath.substr(uStart,uEnd-uStart)))
				return false;

			iParts++;
			uStart=uEnd+1;
		}

		/* A network path needs at least a server and a share. */
		return !IsUncPath(strPath) || iParts>=2;
	}

	/* A drive or a network share. These cannot be renamed, moved or deleted. */
	bool IsVolumeRoot(const std::wstring &strPath)
	{
		if (IsUncPath(strPath))
			return std::count(strPath.begin()+2,strPath.end(),L'\\')==1;

		return strPath.size()==2;
	}

	/* The form given to the shell, which needs the '\' after a drive letter. */
	std::wstring ShellPath(const std::wstring &strPath)
	{
		return (strPath.size()==2) ? strPath+L"\\" : strPath;
	}

	/* The form given to the file functions of Windows, which allows paths longer than MAX_PATH. */
	std::wstring LongPath(const std::wstring &strPath)
	{
		std::wstring strLong=IsUncPath(strPath) ? L"\\\\?\\UNC\\"+strPath.substr(2) : L"\\\\?\\"+strPath;

		if (IsVolumeRoot(strPath))
			strLong+=L"\\";

		return strLong;
	}

	/* The Recycle Bin does not know about subst drives, so a delete through one would be permanent. */
	std::wstring ResolveSubstitutedPath(const std::wstring &strPath)
	{
		if (IsUncPath(strPath))
			return strPath;

		WCHAR szDrive[3]={strPath[0],L':',L'\0'};
		WCHAR szTarget[MAX_PATH*2];

		if (!QueryDosDeviceW(szDrive,szTarget,ARRAYSIZE(szTarget)))
			return strPath;

		/* A subst drive reports its target as \??\<path>, and a real drive reports a device. */
		std::wstring strTarget=szTarget;

		if (strTarget.compare(0,4,L"\\??\\")!=0)
			return strPath;

		return strTarget.substr(4)+strPath.substr(2);
	}

	bool HasRecycleBin(const std::wstring &strPath)
	{
		std::wstring strResolved=ResolveSubstitutedPath(strPath);

		if (IsUncPath(strResolved) || strResolved.size()<2)
			return false;

		return GetDriveTypeW((strResolved.substr(0,2)+L"\\").c_str())==DRIVE_FIXED;
	}

	void SendItem(const std::wstring &strPath,const std::wstring &strName,DWORD dwAttributes,DWORD dwSizeHigh,DWORD dwSizeLow,
		const FILETIME &ftModified,bool bRecycle,const WIN32_FIND_DATAW *pFindData,IItemSink *pSink)
	{
		bool bFolder=(dwAttributes & FILE_ATTRIBUTE_DIRECTORY)!=0;

		ItemInfo_t Info={};
		Info.pszName=strName.c_str();
		Info.pFindData=pFindData;
		Info.dwCapabilities=CAP_COPY;

		if (bFolder)
		{
			Info.dwFlags|=ITEM_FOLDER;
			Info.dwCapabilities|=CAP_CREATE;
		}
		else
		{
			Info.ullSize=(static_cast<ULONGLONG>(dwSizeHigh)<<32) | dwSizeLow;
			Info.bSizeKnown=TRUE;
		}

		if (!IsVolumeRoot(strPath))
		{
			if (dwAttributes & FILE_ATTRIBUTE_HIDDEN)
				Info.dwFlags|=ITEM_HIDDEN;

			if (dwAttributes & FILE_ATTRIBUTE_SYSTEM)
				Info.dwFlags|=ITEM_SYSTEM;

			Info.dwCapabilities|=CAP_RENAME|CAP_DELETE|CAP_MOVE;

			if (bRecycle)
				Info.dwCapabilities|=CAP_RECYCLE;

			Info.ftModified=ftModified;
			Info.bDateKnown=(ftModified.dwLowDateTime || ftModified.dwHighDateTime);
		}

		pSink->OnItem(Info);
	}

	HRESULT GetAttributes(const std::wstring &strPath,WIN32_FILE_ATTRIBUTE_DATA *pData)
	{
		return GetFileAttributesExW(LongPath(strPath).c_str(),GetFileExInfoStandard,pData) ? S_OK : LastError();
	}

	/* S_OK if there is an item at the path, S_FALSE if not, or a failure. */
	HRESULT Exists(const std::wstring &strPath)
	{
		WIN32_FILE_ATTRIBUTE_DATA Data;
		HRESULT hr=GetAttributes(strPath,&Data);

		if (hr==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) || hr==HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
			return S_FALSE;

		return hr;
	}

	/* Checks that the path can be used for a new item. */
	HRESULT CheckFree(const std::wstring &strPath)
	{
		HRESULT hr=Exists(strPath);

		if (hr==S_OK)
			return AlreadyExists();

		return (hr==S_FALSE) ? S_OK : hr;
	}

	HRESULT CheckFolder(const std::wstring &strPath)
	{
		WIN32_FILE_ATTRIBUTE_DATA Data;
		HRESULT hr=GetAttributes(strPath,&Data);

		if (FAILED(hr))
			return hr;

		return (Data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? S_OK : HRESULT_FROM_WIN32(ERROR_DIRECTORY);
	}

	/* Collects the result of a shell file operation, which reports the failure of an item here rather than as the result of
	the operation. It also stops a delete that was cancelled, or that would lose an item meant for the Recycle Bin. */
	class CShellOperationSink : public IFileOperationProgressSink
	{
	public:

		CShellOperationSink(ICancel *pCancel,bool bMustRecycle) :
			m_pCancel(pCancel),m_bMustRecycle(bMustRecycle)
		{
		}

		HRESULT Result() const
		{
			return m_hrResult;
		}

		/* The object lives on the stack of the caller, so it is not counted. */
		HRESULT __stdcall QueryInterface(REFIID riid,void **ppv) override
		{
			if (riid==__uuidof(IUnknown) || riid==__uuidof(IFileOperationProgressSink))
			{
				*ppv=static_cast<IFileOperationProgressSink *>(this);
				return S_OK;
			}

			*ppv=nullptr;
			return E_NOINTERFACE;
		}

		ULONG __stdcall AddRef() override { return 1; }
		ULONG __stdcall Release() override { return 1; }

		HRESULT __stdcall PreDeleteItem(DWORD dwFlags,IShellItem *) override
		{
			if (m_pCancel && m_pCancel->IsCancelled())
				return Record(Cancelled());

			if (m_bMustRecycle && !(dwFlags & TSF_DELETE_RECYCLE_IF_POSSIBLE))
				return Record(HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));

			return S_OK;
		}

		HRESULT __stdcall PostDeleteItem(DWORD,IShellItem *,HRESULT hrDelete,IShellItem *) override { Record(hrDelete); return S_OK; }
		HRESULT __stdcall PostRenameItem(DWORD,IShellItem *,LPCWSTR,HRESULT hrRename,IShellItem *) override { Record(hrRename); return S_OK; }
		HRESULT __stdcall PostMoveItem(DWORD,IShellItem *,IShellItem *,LPCWSTR,HRESULT hrMove,IShellItem *) override { Record(hrMove); return S_OK; }
		HRESULT __stdcall PostCopyItem(DWORD,IShellItem *,IShellItem *,LPCWSTR,HRESULT hrCopy,IShellItem *) override { Record(hrCopy); return S_OK; }

		HRESULT __stdcall StartOperations() override { return S_OK; }
		HRESULT __stdcall FinishOperations(HRESULT) override { return S_OK; }
		HRESULT __stdcall PreRenameItem(DWORD,IShellItem *,LPCWSTR) override { return S_OK; }
		HRESULT __stdcall PreMoveItem(DWORD,IShellItem *,IShellItem *,LPCWSTR) override { return S_OK; }
		HRESULT __stdcall PreCopyItem(DWORD,IShellItem *,IShellItem *,LPCWSTR) override { return S_OK; }
		HRESULT __stdcall PreNewItem(DWORD,IShellItem *,LPCWSTR) override { return S_OK; }
		HRESULT __stdcall PostNewItem(DWORD,IShellItem *,LPCWSTR,LPCWSTR,DWORD,HRESULT,IShellItem *) override { return S_OK; }
		HRESULT __stdcall UpdateProgress(UINT,UINT) override { return S_OK; }
		HRESULT __stdcall ResetTimer() override { return S_OK; }
		HRESULT __stdcall PauseTimer() override { return S_OK; }
		HRESULT __stdcall ResumeTimer() override { return S_OK; }

	private:

		HRESULT Record(HRESULT hr)
		{
			if (FAILED(hr) && SUCCEEDED(m_hrResult))
				m_hrResult=hr;

			return hr;
		}

		ICancel	*m_pCancel;
		bool	m_bMustRecycle;
		HRESULT	m_hrResult=S_OK;
	};

	enum ShellAction_t
	{
		SHELL_DELETE,
		SHELL_RENAME,
		SHELL_COPY,
		SHELL_MOVE
	};

	struct ShellRequest_t
	{
		ShellAction_t	Action;
		std::wstring	strSource;
		std::wstring	strTarget;		// The destination folder, or the new name
		bool			bRecycle=false;
		ICancel			*pCancel=nullptr;
	};

	HRESULT RunShellOperation(HWND hwndOwner,const ShellRequest_t &Request)
	{
		IFileOperation *pfo=nullptr;
		HRESULT hr=CoCreateInstance(__uuidof(FileOperation),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&pfo));

		if (FAILED(hr))
			return hr;

		/* Conflicts are settled before the shell is asked, so it has nothing to confirm. */
		DWORD dwFlags=FOF_NOCONFIRMATION|FOF_NOCONFIRMMKDIR;

		if (hwndOwner)
			hr=pfo->SetOwnerWindow(hwndOwner);
		else
			dwFlags|=FOF_SILENT|FOF_NOERRORUI;

		if (Request.Action!=SHELL_DELETE)
			dwFlags|=FOF_ALLOWUNDO;
		else if (Request.bRecycle)
			dwFlags|=FOF_ALLOWUNDO|FOF_WANTNUKEWARNING|FOFX_RECYCLEONDELETE;

		IShellItem *psiSource=nullptr;
		IShellItem *psiDestination=nullptr;

		if (SUCCEEDED(hr))
			hr=pfo->SetOperationFlags(dwFlags);

		if (SUCCEEDED(hr))
			hr=SHCreateItemFromParsingName(ShellPath(Request.strSource).c_str(),nullptr,IID_PPV_ARGS(&psiSource));

		if (SUCCEEDED(hr) && (Request.Action==SHELL_COPY || Request.Action==SHELL_MOVE))
			hr=SHCreateItemFromParsingName(ShellPath(Request.strTarget).c_str(),nullptr,IID_PPV_ARGS(&psiDestination));

		CShellOperationSink Sink(Request.pCancel,Request.bRecycle && !hwndOwner);

		if (SUCCEEDED(hr))
		{
			switch (Request.Action)
			{
			case SHELL_DELETE:
				hr=pfo->DeleteItem(psiSource,&Sink);
				break;

			case SHELL_RENAME:
				hr=pfo->RenameItem(psiSource,Request.strTarget.c_str(),&Sink);
				break;

			case SHELL_COPY:
				hr=pfo->CopyItem(psiSource,psiDestination,nullptr,&Sink);
				break;

			case SHELL_MOVE:
				hr=pfo->MoveItem(psiSource,psiDestination,nullptr,&Sink);
				break;
			}
		}

		if (SUCCEEDED(hr))
		{
			hr=pfo->PerformOperations();

			BOOL bAborted=FALSE;
			pfo->GetAnyOperationsAborted(&bAborted);

			if (FAILED(Sink.Result()))
				hr=Sink.Result();
			else if (SUCCEEDED(hr) && bAborted)
				hr=Cancelled();
		}

		if (psiDestination)
			psiDestination->Release();

		if (psiSource)
			psiSource->Release();

		pfo->Release();

		return hr;
	}

	/* Writes a new file under a temporary name, which is given its real name by Commit(). */
	class CShellFileStream : public IStream
	{
	public:

		/* Takes a reference to the provider, so that it stays alive while the stream does. */
		CShellFileStream(IStorageProvider *pProvider,const std::wstring &strPath,const ItemInfo_t &Item,
			void (*pfnCreated)(IStorageProvider *,const std::wstring &)) :
			m_pProvider(pProvider),m_strPath(strPath),m_ftModified(Item.ftModified),
			m_bDateKnown(Item.bDateKnown!=FALSE),m_pfnCreated(pfnCreated)
		{
			m_pProvider->AddRef();
		}

		HRESULT Open()
		{
			GUID Guid;
			WCHAR szGuid[64];

			if (FAILED(CoCreateGuid(&Guid)) || !StringFromGUID2(Guid,szGuid,ARRAYSIZE(szGuid)))
				return E_FAIL;

			m_strTemporary=LongPath(JoinPath(ParentPath(m_strPath),std::wstring(L"ppExplorer")+szGuid+L".partial"));
			m_hFile=CreateFileW(m_strTemporary.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);

			return (m_hFile!=INVALID_HANDLE_VALUE) ? S_OK : LastError();
		}

		HRESULT __stdcall QueryInterface(REFIID riid,void **ppv) override
		{
			if (riid==__uuidof(IUnknown) || riid==__uuidof(ISequentialStream) || riid==__uuidof(IStream))
			{
				*ppv=static_cast<IStream *>(this);
				AddRef();
				return S_OK;
			}

			*ppv=nullptr;
			return E_NOINTERFACE;
		}

		ULONG __stdcall AddRef() override
		{
			return InterlockedIncrement(&m_lRefCount);
		}

		ULONG __stdcall Release() override
		{
			LONG lRefCount=InterlockedDecrement(&m_lRefCount);

			if (lRefCount==0)
				delete this;

			return lRefCount;
		}

		HRESULT __stdcall Read(void *pv,ULONG cb,ULONG *pcbRead) override
		{
			DWORD dwRead=0;
			BOOL bRes=ReadFile(m_hFile,pv,cb,&dwRead,nullptr);

			if (pcbRead)
				*pcbRead=dwRead;

			return bRes ? S_OK : LastError();
		}

		HRESULT __stdcall Write(const void *pv,ULONG cb,ULONG *pcbWritten) override
		{
			DWORD dwWritten=0;
			BOOL bRes=WriteFile(m_hFile,pv,cb,&dwWritten,nullptr);

			if (pcbWritten)
				*pcbWritten=dwWritten;

			return bRes ? S_OK : LastError();
		}

		HRESULT __stdcall Seek(LARGE_INTEGER liMove,DWORD dwOrigin,ULARGE_INTEGER *puliPosition) override
		{
			LARGE_INTEGER liPosition;

			/* STREAM_SEEK_* have the same values as FILE_BEGIN and so on. */
			if (!SetFilePointerEx(m_hFile,liMove,&liPosition,dwOrigin))
				return LastError();

			if (puliPosition)
				puliPosition->QuadPart=liPosition.QuadPart;

			return S_OK;
		}

		HRESULT __stdcall Commit(DWORD) override
		{
			if (m_hFile==INVALID_HANDLE_VALUE)
				return E_UNEXPECTED;

			if (m_bDateKnown && !SetFileTime(m_hFile,nullptr,nullptr,&m_ftModified))
				return LastError();

			CloseHandle(m_hFile);
			m_hFile=INVALID_HANDLE_VALUE;

			/* This does not replace an item that appeared while the file was being written. */
			if (!MoveFileExW(m_strTemporary.c_str(),LongPath(m_strPath).c_str(),0))
				return LastError();

			m_strTemporary.clear();
			m_pfnCreated(m_pProvider,m_strPath);

			return S_OK;
		}

		HRESULT __stdcall SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
		HRESULT __stdcall CopyTo(IStream *,ULARGE_INTEGER,ULARGE_INTEGER *,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall Revert() override { return E_NOTIMPL; }
		HRESULT __stdcall LockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall UnlockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Stat(STATSTG *,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Clone(IStream **) override { return E_NOTIMPL; }

	private:

		~CShellFileStream()
		{
			if (m_hFile!=INVALID_HANDLE_VALUE)
				CloseHandle(m_hFile);

			if (!m_strTemporary.empty())
				DeleteFileW(m_strTemporary.c_str());

			m_pProvider->Release();
		}

		IStorageProvider	*m_pProvider;
		std::wstring		m_strPath;
		std::wstring		m_strTemporary;
		FILETIME			m_ftModified;
		bool				m_bDateKnown;
		void				(*m_pfnCreated)(IStorageProvider *,const std::wstring &);
		HANDLE				m_hFile=INVALID_HANDLE_VALUE;
		LONG				m_lRefCount=1;
	};

	class CShellProvider : public IStorageProvider
	{
	public:

		explicit CShellProvider(HWND hwndOwner) :
			m_hwndOwner(hwndOwner)
		{
		}

		HRESULT __stdcall QueryInterface(REFIID riid,void **ppv) override
		{
			if (riid==__uuidof(IUnknown))
			{
				*ppv=static_cast<IUnknown *>(this);
				AddRef();
				return S_OK;
			}

			*ppv=nullptr;
			return E_NOINTERFACE;
		}

		ULONG __stdcall AddRef() override
		{
			return InterlockedIncrement(&m_lRefCount);
		}

		ULONG __stdcall Release() override
		{
			LONG lRefCount=InterlockedDecrement(&m_lRefCount);

			if (lRefCount==0)
				delete this;

			return lRefCount;
		}

		LPCWSTR GetId() override
		{
			return L"shell";
		}

		DWORD GetProviderFlags() override
		{
			return 0;
		}

		/* Takes a full path, which may be quoted, use '/', or contain environment variables. */
		HRESULT Parse(LPCWSTR pszInput,IStringSink *pSink) override
		{
			if (!pszInput || !pSink)
				return E_INVALIDARG;

			std::wstring strInput=pszInput;
			size_t uFirst=strInput.find_first_not_of(L" \t\"");

			if (uFirst==std::wstring::npos)
			{
				pSink->OnString(L"");
				return S_OK;
			}

			strInput=strInput.substr(uFirst,strInput.find_last_not_of(L" \t\"")-uFirst+1);

			std::vector<WCHAR> Expanded(32768);
			DWORD dwLength=ExpandEnvironmentStringsW(strInput.c_str(),Expanded.data(),static_cast<DWORD>(Expanded.size()));

			if (!dwLength || dwLength>Expanded.size())
				return E_INVALIDARG;

			strInput=Expanded.data();
			std::replace(strInput.begin(),strInput.end(),L'/',L'\\');

			while (!strInput.empty() && strInput.back()==L'\\')
				strInput.pop_back();

			if (!IsValidPath(strInput))
				return E_INVALIDARG;

			HRESULT hr=Exists(strInput);

			if (hr!=S_OK)
				return (hr==S_FALSE) ? HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) : hr;

			if (!IsUncPath(strInput))
				strInput[0]=towupper(strInput[0]);

			pSink->OnString(strInput.c_str());

			return S_OK;
		}

		HRESULT GetDisplayPath(LPCWSTR pszPath,IStringSink *pSink) override
		{
			if (!pszPath || !pSink)
				return E_INVALIDARG;

			/* A disk path is shown as it is kept. */
			pSink->OnString(pszPath);

			return S_OK;
		}

		HRESULT GetItemInfo(LPCWSTR pszPath,IItemSink *pSink) override
		{
			if (!pszPath || !pSink)
				return E_INVALIDARG;

			std::wstring strPath=pszPath;

			if (strPath.empty())
			{
				ItemInfo_t Root={};
				Root.pszName=L"";
				Root.dwFlags=ITEM_FOLDER;
				pSink->OnItem(Root);
				return S_OK;
			}

			if (!IsValidPath(strPath))
				return E_INVALIDARG;

			WIN32_FILE_ATTRIBUTE_DATA Data;
			HRESULT hr=GetAttributes(strPath,&Data);

			if (FAILED(hr))
				return hr;

			std::wstring strName=(strPath.size()==2) ? strPath : NameFromPath(strPath);
			SendItem(strPath,strName,Data.dwFileAttributes,Data.nFileSizeHigh,Data.nFileSizeLow,Data.ftLastWriteTime,
				HasRecycleBin(strPath),nullptr,pSink);

			return S_OK;
		}

		HRESULT Enumerate(LPCWSTR pszFolder,IItemSink *pSink,ICancel *pCancel) override
		{
			if (!pszFolder || !pSink)
				return E_INVALIDARG;

			std::wstring strFolder=pszFolder;

			if (strFolder.empty())
				return EnumerateDrives(pSink);

			if (!IsValidPath(strFolder))
				return E_INVALIDARG;

			HRESULT hr=CheckFolder(strFolder);

			if (FAILED(hr))
				return hr;

			std::wstring strSearch=LongPath(strFolder);

			if (strSearch.back()!=L'\\')
				strSearch+=L'\\';

			strSearch+=L'*';

			WIN32_FIND_DATAW wfd;
			HANDLE hFind=FindFirstFileExW(strSearch.c_str(),FindExInfoStandard,&wfd,FindExSearchNameMatch,nullptr,
				FIND_FIRST_EX_LARGE_FETCH);

			/* The root of an empty drive has no "." entry, so nothing at all is found. */
			if (hFind==INVALID_HANDLE_VALUE)
				return (GetLastError()==ERROR_FILE_NOT_FOUND) ? S_OK : LastError();

			bool bRecycle=HasRecycleBin(strFolder);

			do
			{
				if (pCancel && pCancel->IsCancelled())
				{
					hr=Cancelled();
					break;
				}

				if (wcscmp(wfd.cFileName,L".")!=0 && wcscmp(wfd.cFileName,L"..")!=0)
				{
					SendItem(JoinPath(strFolder,wfd.cFileName),wfd.cFileName,wfd.dwFileAttributes,wfd.nFileSizeHigh,
						wfd.nFileSizeLow,wfd.ftLastWriteTime,bRecycle,&wfd,pSink);
				}

				if (!FindNextFileW(hFind,&wfd))
				{
					if (GetLastError()!=ERROR_NO_MORE_FILES)
						hr=LastError();

					break;
				}
			}
			while (true);

			FindClose(hFind);

			return hr;
		}

		HRESULT CreateFolder(LPCWSTR pszParent,LPCWSTR pszName) override
		{
			if (!pszParent || !pszName || !IsValidPath(pszParent) || !IsUsableName(pszName))
				return E_INVALIDARG;

			std::wstring strPath=JoinPath(pszParent,pszName);

			if (!CreateDirectoryW(LongPath(strPath).c_str(),nullptr))
				return LastError();

			Raise(CHANGE_CREATED,strPath);

			return S_OK;
		}

		HRESULT Rename(LPCWSTR pszPath,LPCWSTR pszNewName) override
		{
			if (!pszPath || !pszNewName || !IsValidPath(pszPath) || !IsUsableName(pszNewName))
				return E_INVALIDARG;

			std::wstring strPath=pszPath;

			if (IsVolumeRoot(strPath))
				return E_ACCESSDENIED;

			std::wstring strNewPath=JoinPath(ParentPath(strPath),pszNewName);

			/* A change of case only finds the item itself. */
			if (!NamesEqual(strPath,strNewPath))
			{
				HRESULT hr=CheckFree(strNewPath);

				if (FAILED(hr))
					return hr;
			}

			ShellRequest_t Request={SHELL_RENAME,strPath,pszNewName};
			HRESULT hr=RunShellOperation(m_hwndOwner,Request);

			if (SUCCEEDED(hr))
				Raise(CHANGE_RENAMED,strPath,strNewPath.c_str());

			return hr;
		}

		HRESULT Delete(LPCWSTR pszPath,DWORD dwFlags,ICancel *pCancel) override
		{
			if (!pszPath || !IsValidPath(pszPath))
				return E_INVALIDARG;

			std::wstring strPath=pszPath;

			if (IsVolumeRoot(strPath))
				return E_ACCESSDENIED;

			if (pCancel && pCancel->IsCancelled())
				return Cancelled();

			WIN32_FILE_ATTRIBUTE_DATA Data;
			HRESULT hr=GetAttributes(strPath,&Data);

			if (FAILED(hr))
				return hr;

			bool bRecycle=!(dwFlags & DELETE_PERMANENT);

			/* With a window, the shell asks before it deletes something that it cannot recycle. */
			if (bRecycle && !m_hwndOwner && !HasRecycleBin(strPath))
				return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);

			ShellRequest_t Request={SHELL_DELETE,ResolveSubstitutedPath(strPath),std::wstring()};
			Request.bRecycle=bRecycle;
			Request.pCancel=pCancel;
			hr=RunShellOperation(m_hwndOwner,Request);

			if (SUCCEEDED(hr))
				Raise(CHANGE_DELETED,strPath);

			return hr;
		}

		HRESULT CopyWithin(LPCWSTR pszPath,LPCWSTR pszFolder) override
		{
			return Relocate(SHELL_COPY,pszPath,pszFolder);
		}

		HRESULT MoveWithin(LPCWSTR pszPath,LPCWSTR pszFolder) override
		{
			return Relocate(SHELL_MOVE,pszPath,pszFolder);
		}

		HRESULT OpenRead(LPCWSTR pszPath,IStream **ppStream) override
		{
			if (!ppStream)
				return E_POINTER;

			*ppStream=nullptr;

			if (!pszPath || !IsValidPath(pszPath))
				return E_INVALIDARG;

			return SHCreateStreamOnFileEx(LongPath(pszPath).c_str(),STGM_READ|STGM_SHARE_DENY_WRITE,0,FALSE,nullptr,ppStream);
		}

		HRESULT Create(LPCWSTR pszFolder,const ItemInfo_t &Item,IStream **ppStream) override
		{
			if (!ppStream)
				return E_POINTER;

			*ppStream=nullptr;

			if (!pszFolder || !IsValidPath(pszFolder) || !Item.pszName || !IsUsableName(Item.pszName))
				return E_INVALIDARG;

			std::wstring strPath=JoinPath(pszFolder,Item.pszName);
			HRESULT hr=CheckFree(strPath);

			if (FAILED(hr))
				return hr;

			CShellFileStream *pStream=new CShellFileStream(this,strPath,Item,FileCreated);
			hr=pStream->Open();

			if (FAILED(hr))
			{
				pStream->Release();
				return hr;
			}

			*ppStream=pStream;

			return S_OK;
		}

		HRESULT GetSpace(LPCWSTR pszPath,Space_t *pSpace) override
		{
			if (!pszPath || !pSpace || !IsValidPath(pszPath))
				return E_INVALIDARG;

			std::wstring strPath=LongPath(pszPath);

			if (strPath.back()!=L'\\')
				strPath+=L'\\';

			ULARGE_INTEGER uliTotal;
			ULARGE_INTEGER uliFree;

			if (!GetDiskFreeSpaceExW(strPath.c_str(),&uliFree,&uliTotal,nullptr))
				return LastError();

			pSpace->ullTotal=uliTotal.QuadPart;
			pSpace->ullFree=uliFree.QuadPart;

			return S_OK;
		}

		/* The application takes the thumbnails of files on disk from the shell. */
		HRESULT GetThumbnail(LPCWSTR,UINT,HBITMAP *phBitmap) override
		{
			if (!phBitmap)
				return E_INVALIDARG;

			*phBitmap=NULL;

			return E_NOTIMPL;
		}

		HRESULT Watch(IChangeSink *pSink) override
		{
			if (!pSink)
				return E_INVALIDARG;

			std::lock_guard<std::mutex> Lock(m_Mutex);
			m_Sinks.push_back(pSink);

			return S_OK;
		}

		HRESULT Unwatch(IChangeSink *pSink) override
		{
			std::lock_guard<std::mutex> Lock(m_Mutex);
			m_Sinks.erase(std::remove(m_Sinks.begin(),m_Sinks.end(),pSink),m_Sinks.end());

			return S_OK;
		}

	private:

		~CShellProvider() = default;

		static void FileCreated(IStorageProvider *pProvider,const std::wstring &strPath)
		{
			static_cast<CShellProvider *>(pProvider)->Raise(CHANGE_CREATED,strPath);
		}

		void Raise(ChangeType_t Type,const std::wstring &strPath,LPCWSTR pszNewPath=nullptr)
		{
			std::vector<IChangeSink *> Sinks;

			/* A copy, so that no lock is held while the sinks run. */
			{
				std::lock_guard<std::mutex> Lock(m_Mutex);
				Sinks=m_Sinks;
			}

			for (IChangeSink *pSink : Sinks)
				pSink->OnChange(GetId(),Type,strPath.c_str(),pszNewPath);
		}

		HRESULT EnumerateDrives(IItemSink *pSink)
		{
			DWORD dwDrives=GetLogicalDrives();

			if (!dwDrives)
				return LastError();

			/* The drives are not queried any further, since that can be slow for one that has no media or is on the network. */
			for (int i=0; i<26; i++)
			{
				if (dwDrives & (1<<i))
				{
					WCHAR szDrive[3]={static_cast<WCHAR>(L'A'+i),L':',L'\0'};

					ItemInfo_t Info={};
					Info.pszName=szDrive;
					Info.dwFlags=ITEM_FOLDER;
					Info.dwCapabilities=CAP_COPY|CAP_CREATE;
					pSink->OnItem(Info);
				}
			}

			return S_OK;
		}

		HRESULT Relocate(ShellAction_t Action,LPCWSTR pszPath,LPCWSTR pszFolder)
		{
			if (!pszPath || !pszFolder || !IsValidPath(pszPath) || !IsValidPath(pszFolder))
				return E_INVALIDARG;

			std::wstring strPath=pszPath;

			if (IsVolumeRoot(strPath))
				return E_ACCESSDENIED;

			if (IsSameOrInside(pszFolder,strPath))
				return E_INVALIDARG;

			HRESULT hr=CheckFolder(pszFolder);

			if (FAILED(hr))
				return hr;

			std::wstring strNewPath=JoinPath(pszFolder,NameFromPath(strPath));
			hr=CheckFree(strNewPath);

			if (FAILED(hr))
				return hr;

			ShellRequest_t Request={Action,strPath,pszFolder};
			hr=RunShellOperation(m_hwndOwner,Request);

			if (SUCCEEDED(hr))
			{
				if (Action==SHELL_MOVE)
					Raise(CHANGE_RENAMED,strPath,strNewPath.c_str());
				else
					Raise(CHANGE_CREATED,strNewPath);
			}

			return hr;
		}

		HWND						m_hwndOwner;
		LONG						m_lRefCount=1;
		std::mutex					m_Mutex;
		std::vector<IChangeSink *>	m_Sinks;
	};
}

HRESULT NStorage::CreateShellProvider(HWND hwndOwner,IStorageProvider **ppProvider)
{
	if (!ppProvider)
		return E_POINTER;

	*ppProvider=new CShellProvider(hwndOwner);

	return S_OK;
}
