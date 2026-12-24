#include "stdafx.h"
#include <algorithm>
#include "FakeProvider.h"
#include "../Storage/Paths.h"

using namespace NStorage;

namespace
{
	const DWORD ALL_CAPABILITIES=CAP_COPY|CAP_RENAME|CAP_DELETE|CAP_MOVE|CAP_CREATE;

	/* A stream that either reads a copy of a file, or collects a new file until it is committed. */
	class CFakeStream : public IStream
	{
	public:

		CFakeStream(CFakeProvider *pProvider,const std::string &Data) :
			m_pProvider(pProvider),m_Data(Data),m_bWrite(false)
		{
			m_pProvider->m_iOpenStreams++;
		}

		CFakeStream(CFakeProvider *pProvider,const std::wstring &strFolder,const std::wstring &strName) :
			m_pProvider(pProvider),m_bWrite(true),m_strFolder(strFolder),m_strName(strName)
		{
			m_pProvider->m_iOpenStreams++;
		}

		HRESULT __stdcall QueryInterface(REFIID,void **ppv) override
		{
			*ppv=nullptr;
			return E_NOINTERFACE;
		}

		ULONG __stdcall AddRef() override
		{
			return ++m_ulRefCount;
		}

		ULONG __stdcall Release() override
		{
			ULONG ulRefCount=--m_ulRefCount;

			if (ulRefCount==0)
			{
				m_pProvider->m_iOpenStreams--;
				delete this;
			}

			return ulRefCount;
		}

		HRESULT __stdcall Read(void *pv,ULONG cb,ULONG *pcbRead) override
		{
			size_t uCount=(std::min)((size_t)cb,m_Data.size()-m_uPosition);
			memcpy(pv,m_Data.data()+m_uPosition,uCount);
			m_uPosition+=uCount;
			*pcbRead=(ULONG)uCount;

			return S_OK;
		}

		HRESULT __stdcall Write(const void *pv,ULONG cb,ULONG *pcbWritten) override
		{
			if (!m_bWrite || m_pProvider->m_bFailWrites)
				return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);

			m_Data.append(static_cast<const char *>(pv),cb);
			*pcbWritten=cb;

			return S_OK;
		}

		HRESULT __stdcall Commit(DWORD) override
		{
			return m_pProvider->CommitFile(m_strFolder,m_strName,m_Data);
		}

		HRESULT __stdcall Seek(LARGE_INTEGER,DWORD,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
		HRESULT __stdcall CopyTo(IStream *,ULARGE_INTEGER,ULARGE_INTEGER *,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall Revert() override { return E_NOTIMPL; }
		HRESULT __stdcall LockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall UnlockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Stat(STATSTG *,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Clone(IStream **) override { return E_NOTIMPL; }

	private:

		CFakeProvider	*m_pProvider;
		std::string		m_Data;
		bool			m_bWrite;
		std::wstring	m_strFolder;
		std::wstring	m_strName;
		size_t			m_uPosition=0;
		ULONG			m_ulRefCount=1;
	};

	std::shared_ptr<CFakeProvider::Node_t> Clone(const CFakeProvider::Node_t &Node)
	{
		auto pCopy=std::make_shared<CFakeProvider::Node_t>(Node);

		for (auto &pChild : pCopy->Children)
			pChild=Clone(*pChild);

		return pCopy;
	}

	void SendItem(const CFakeProvider::Node_t &Node,IItemSink *pSink)
	{
		ItemInfo_t Info={};
		Info.pszName=Node.strName.c_str();
		Info.dwFlags=Node.bFolder ? ITEM_FOLDER : 0;
		Info.dwCapabilities=Node.dwCapabilities;
		Info.ullSize=Node.Data.size();
		Info.bSizeKnown=!Node.bFolder;
		pSink->OnItem(Info);
	}

	HRESULT NotFound()
	{
		return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
	}

	HRESULT AlreadyExists()
	{
		return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
	}
}

CFakeProvider::CFakeProvider(const std::wstring &strId) :
	m_strId(strId),
	m_pRoot(std::make_shared<Node_t>())
{
	m_pRoot->bFolder=true;
	m_pRoot->dwCapabilities=CAP_CREATE;
}

std::shared_ptr<CFakeProvider::Node_t> CFakeProvider::Find(const std::wstring &strPath)
{
	if (strPath.empty())
		return m_pRoot;

	auto pParent=Find(ParentPath(strPath));

	if (pParent)
	{
		for (auto &pChild : pParent->Children)
		{
			if (NamesEqual(pChild->strName,NameFromPath(strPath)))
				return pChild;
		}
	}

	return nullptr;
}

std::shared_ptr<CFakeProvider::Node_t> CFakeProvider::Insert(const std::wstring &strPath,bool bFolder)
{
	auto pNode=std::make_shared<Node_t>();
	pNode->strName=NameFromPath(strPath);
	pNode->bFolder=bFolder;
	pNode->dwCapabilities=bFolder ? ALL_CAPABILITIES : (ALL_CAPABILITIES & ~CAP_CREATE);
	Find(ParentPath(strPath))->Children.push_back(pNode);

	return pNode;
}

void CFakeProvider::AddFolder(const std::wstring &strPath)
{
	Insert(strPath,true);
}

void CFakeProvider::AddFile(const std::wstring &strPath,const std::string &Data)
{
	Insert(strPath,false)->Data=Data;
}

bool CFakeProvider::Exists(const std::wstring &strPath)
{
	return Find(strPath)!=nullptr;
}

std::string CFakeProvider::Read(const std::wstring &strPath)
{
	auto pNode=Find(strPath);
	return pNode ? pNode->Data : std::string("<missing>");
}

size_t CFakeProvider::CountChildren(const std::wstring &strPath)
{
	auto pNode=Find(strPath);
	return pNode ? pNode->Children.size() : 0;
}

void CFakeProvider::SetCapabilities(const std::wstring &strPath,DWORD dwCapabilities)
{
	Find(strPath)->dwCapabilities=dwCapabilities;
}

void CFakeProvider::Raise(ChangeType_t Type,const std::wstring &strPath,const wchar_t *pszNewPath)
{
	for (IChangeSink *pSink : m_Sinks)
		pSink->OnChange(m_strId.c_str(),Type,strPath.c_str(),pszNewPath);
}

HRESULT CFakeProvider::CommitFile(const std::wstring &strFolder,const std::wstring &strName,const std::string &Data)
{
	std::wstring strPath=JoinPath(strFolder,strName);

	if (Find(strPath))
		return AlreadyExists();

	AddFile(strPath,Data);
	Raise(CHANGE_CREATED,strPath);

	return S_OK;
}

HRESULT CFakeProvider::QueryInterface(REFIID,void **ppv)
{
	*ppv=nullptr;
	return E_NOINTERFACE;
}

ULONG CFakeProvider::AddRef()
{
	return 1;
}

ULONG CFakeProvider::Release()
{
	return 1;
}

LPCWSTR CFakeProvider::GetId()
{
	return m_strId.c_str();
}

DWORD CFakeProvider::GetProviderFlags()
{
	return m_dwProviderFlags;
}

HRESULT CFakeProvider::Parse(LPCWSTR pszInput,IStringSink *pSink)
{
	if (!Find(pszInput))
		return NotFound();

	pSink->OnString(pszInput);

	return S_OK;
}

HRESULT CFakeProvider::GetDisplayPath(LPCWSTR pszPath,IStringSink *pSink)
{
	pSink->OnString(pszPath);

	return S_OK;
}

HRESULT CFakeProvider::GetItemInfo(LPCWSTR pszPath,IItemSink *pSink)
{
	auto pNode=Find(pszPath);

	if (!pNode)
		return NotFound();

	SendItem(*pNode,pSink);

	return S_OK;
}

HRESULT CFakeProvider::Enumerate(LPCWSTR pszFolder,IItemSink *pSink,ICancel *)
{
	auto pNode=Find(pszFolder);

	if (!pNode)
		return NotFound();

	for (auto &pChild : pNode->Children)
		SendItem(*pChild,pSink);

	return S_OK;
}

HRESULT CFakeProvider::CreateFolder(LPCWSTR pszParent,LPCWSTR pszName)
{
	std::wstring strPath=JoinPath(pszParent,pszName);

	if (!Find(pszParent))
		return NotFound();

	if (Find(strPath))
		return AlreadyExists();

	AddFolder(strPath);
	Raise(CHANGE_CREATED,strPath);

	return S_OK;
}

HRESULT CFakeProvider::Rename(LPCWSTR pszPath,LPCWSTR pszNewName)
{
	auto pNode=Find(pszPath);

	if (!pNode)
		return NotFound();

	std::wstring strNewPath=JoinPath(ParentPath(pszPath),pszNewName);
	auto pExisting=Find(strNewPath);

	/* A change of case only finds the item itself. */
	if (pExisting && pExisting!=pNode)
		return AlreadyExists();

	pNode->strName=pszNewName;
	Raise(CHANGE_RENAMED,pszPath,strNewPath.c_str());

	return S_OK;
}

HRESULT CFakeProvider::Delete(LPCWSTR pszPath,DWORD,ICancel *)
{
	auto pNode=Find(pszPath);

	if (!pNode)
		return NotFound();

	auto &Siblings=Find(ParentPath(pszPath))->Children;
	Siblings.erase(std::remove(Siblings.begin(),Siblings.end(),pNode),Siblings.end());
	Raise(CHANGE_DELETED,pszPath);

	return S_OK;
}

HRESULT CFakeProvider::CopyWithin(LPCWSTR pszPath,LPCWSTR pszFolder)
{
	if (!m_bNativeCopyMove)
		return E_NOTIMPL;

	m_iNativeCalls++;
	auto pNode=Find(pszPath);
	std::wstring strNewPath=JoinPath(pszFolder,NameFromPath(pszPath));

	if (!pNode || !Find(pszFolder))
		return NotFound();

	if (Find(strNewPath))
		return AlreadyExists();

	Find(pszFolder)->Children.push_back(Clone(*pNode));
	Raise(CHANGE_CREATED,strNewPath);

	return S_OK;
}

HRESULT CFakeProvider::MoveWithin(LPCWSTR pszPath,LPCWSTR pszFolder)
{
	if (!m_bNativeCopyMove)
		return E_NOTIMPL;

	m_iNativeCalls++;
	auto pNode=Find(pszPath);
	std::wstring strNewPath=JoinPath(pszFolder,NameFromPath(pszPath));

	if (!pNode || !Find(pszFolder))
		return NotFound();

	if (Find(strNewPath))
		return AlreadyExists();

	Find(pszFolder)->Children.push_back(pNode);
	auto &Siblings=Find(ParentPath(pszPath))->Children;
	Siblings.erase(std::remove(Siblings.begin(),Siblings.end(),pNode),Siblings.end());
	Raise(CHANGE_RENAMED,pszPath,strNewPath.c_str());

	return S_OK;
}

HRESULT CFakeProvider::OpenRead(LPCWSTR pszPath,IStream **ppStream)
{
	*ppStream=nullptr;
	auto pNode=Find(pszPath);

	if (!pNode)
		return NotFound();

	if ((m_dwProviderFlags & PROVIDER_SINGLE_STREAM) && m_iOpenStreams>0)
		return HRESULT_FROM_WIN32(ERROR_BUSY);

	std::string Data=m_bTruncateReads ? pNode->Data.substr(0,pNode->Data.size()/2) : pNode->Data;
	*ppStream=new CFakeStream(this,Data);

	return S_OK;
}

HRESULT CFakeProvider::Create(LPCWSTR pszFolder,const ItemInfo_t &Item,IStream **ppStream)
{
	*ppStream=nullptr;

	if (!Find(pszFolder))
		return NotFound();

	if (Find(JoinPath(pszFolder,Item.pszName)))
		return AlreadyExists();

	if ((m_dwProviderFlags & PROVIDER_SINGLE_STREAM) && m_iOpenStreams>0)
		return HRESULT_FROM_WIN32(ERROR_BUSY);

	*ppStream=new CFakeStream(this,pszFolder,Item.pszName);

	return S_OK;
}

HRESULT CFakeProvider::GetSpace(LPCWSTR,Space_t *)
{
	return E_NOTIMPL;
}

HRESULT CFakeProvider::GetThumbnail(LPCWSTR,UINT,HBITMAP *phBitmap)
{
	*phBitmap=nullptr;
	return E_NOTIMPL;
}

HRESULT CFakeProvider::Watch(IChangeSink *pSink)
{
	m_Sinks.push_back(pSink);
	return S_OK;
}

HRESULT CFakeProvider::Unwatch(IChangeSink *pSink)
{
	m_Sinks.erase(std::remove(m_Sinks.begin(),m_Sinks.end(),pSink),m_Sinks.end());
	return S_OK;
}
