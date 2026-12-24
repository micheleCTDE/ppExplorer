#ifndef FAKEPROVIDER_INCLUDED
#define FAKEPROVIDER_INCLUDED

#include <memory>
#include <string>
#include <vector>
#include "../Storage/Storage.h"

/* A provider held in memory, for the tests. It can be made to behave like a phone, and to fail in the ways a device can. */
class CFakeProvider : public NStorage::IStorageProvider
{
public:

	struct Node_t
	{
		std::wstring	strName;
		bool			bFolder;
		DWORD			dwCapabilities;
		std::string		Data;
		std::vector<std::shared_ptr<Node_t>> Children;
	};

	explicit CFakeProvider(const std::wstring &strId);

	/* Set by the tests. */
	DWORD	m_dwProviderFlags=0;
	bool	m_bNativeCopyMove=true;		// CopyWithin() and MoveWithin() are supported
	bool	m_bFailWrites=false;
	bool	m_bTruncateReads=false;

	int		m_iOpenStreams=0;
	int		m_iNativeCalls=0;

	/* Set up and inspection, which raise no events. */
	void	AddFolder(const std::wstring &strPath);
	void	AddFile(const std::wstring &strPath,const std::string &Data);
	bool	Exists(const std::wstring &strPath);
	std::string	Read(const std::wstring &strPath);
	size_t	CountChildren(const std::wstring &strPath);
	void	SetCapabilities(const std::wstring &strPath,DWORD dwCapabilities);

	/* Used by the write stream. */
	HRESULT	CommitFile(const std::wstring &strFolder,const std::wstring &strName,const std::string &Data);

	/* IUnknown. The tests own the object, so it is not counted. */
	HRESULT	__stdcall QueryInterface(REFIID riid,void **ppv) override;
	ULONG	__stdcall AddRef() override;
	ULONG	__stdcall Release() override;

	/* IStorageProvider. */
	LPCWSTR	GetId() override;
	DWORD	GetProviderFlags() override;
	HRESULT	Parse(LPCWSTR pszInput,NStorage::IStringSink *pSink) override;
	HRESULT	GetDisplayPath(LPCWSTR pszPath,NStorage::IStringSink *pSink) override;
	HRESULT	GetItemInfo(LPCWSTR pszPath,NStorage::IItemSink *pSink) override;
	HRESULT	Enumerate(LPCWSTR pszFolder,NStorage::IItemSink *pSink,NStorage::ICancel *pCancel) override;
	HRESULT	CreateFolder(LPCWSTR pszParent,LPCWSTR pszName) override;
	HRESULT	Rename(LPCWSTR pszPath,LPCWSTR pszNewName) override;
	HRESULT	Delete(LPCWSTR pszPath,DWORD dwFlags,NStorage::ICancel *pCancel) override;
	HRESULT	CopyWithin(LPCWSTR pszPath,LPCWSTR pszFolder) override;
	HRESULT	MoveWithin(LPCWSTR pszPath,LPCWSTR pszFolder) override;
	HRESULT	OpenRead(LPCWSTR pszPath,IStream **ppStream) override;
	HRESULT	Create(LPCWSTR pszFolder,const NStorage::ItemInfo_t &Item,IStream **ppStream) override;
	HRESULT	GetSpace(LPCWSTR pszPath,NStorage::Space_t *pSpace) override;
	HRESULT	GetThumbnail(LPCWSTR pszPath,UINT uSize,HBITMAP *phBitmap) override;
	HRESULT	Watch(NStorage::IChangeSink *pSink) override;
	HRESULT	Unwatch(NStorage::IChangeSink *pSink) override;

private:

	std::shared_ptr<Node_t>	Find(const std::wstring &strPath);
	std::shared_ptr<Node_t>	Insert(const std::wstring &strPath,bool bFolder);
	void	Raise(NStorage::ChangeType_t Type,const std::wstring &strPath,const wchar_t *pszNewPath=nullptr);

	std::wstring				m_strId;
	std::shared_ptr<Node_t>		m_pRoot;
	std::vector<NStorage::IChangeSink *> m_Sinks;
};

#endif
