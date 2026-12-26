#ifndef ANDROIDDEVICE_INCLUDED
#define ANDROIDDEVICE_INCLUDED

#include "Worker.h"
#include "../Storage/Storage.h"

/* Orders names and paths without regard to case. */
struct NameLess_t
{
	bool operator()(const std::wstring &strFirst,const std::wstring &strSecond) const
	{
		return CompareStringOrdinal(strFirst.c_str(),-1,strSecond.c_str(),-1,TRUE)==CSTR_LESS_THAN;
	}
};

typedef std::set<std::wstring,NameLess_t> NameSet_t;

/* A storage, folder or file of a device. */
struct Object_t
{
	std::wstring	strObjectId;
	std::wstring	strParentId;
	std::wstring	strRawName;		// As the device gives it
	std::wstring	strName;		// As used in paths: unique in its folder
	bool			bFolder=false;
	bool			bHidden=false;
	bool			bSystem=false;
	bool			bStorage=false;
	bool			bCanMove=false;	// The phone can move it by itself
	bool			bSizeKnown=false;
	bool			bDateKnown=false;
	ULONGLONG		ullSize=0;
	FILETIME		ftModified={};
};

typedef std::function<void(const Object_t &)> ObjectFn;

/* A phone that is connected through MTP. Paths are relative to the device, so that the first part names a
storage (the internal memory or a card). A locked phone, or one that only charges, has no storages. */
class CDevice : public std::enable_shared_from_this<CDevice>
{
public:

	/* Returns S_FALSE, and no device, if the portable device does not use MTP (a USB drive or a camera, for example). */
	static HRESULT	Open(const std::wstring &strPnpId,std::shared_ptr<CDevice> *ppDevice);

	~CDevice();

	/* The serial number of the device, which stays the same when it is plugged in again. */
	const std::wstring	&GetSerialId() const { return m_strSerialId; }

	/* The name that the user sees. */
	const std::wstring	&GetName() const { return m_strName; }

	/* Looks up the item at a path, which must not be empty. */
	HRESULT	Find(const std::wstring &strPath,Object_t *pObject);

	/* Calls fn, on the calling thread, for each item of a folder. An empty path lists the storages. Items arrive in batches,
	while the rest of a large folder is still being read. */
	HRESULT	List(const std::wstring &strFolder,NStorage::ICancel *pCancel,const ObjectFn &fn);

	/* The space of the storage that holds the path, or of all the storages if the path is empty. */
	HRESULT	GetSpace(const std::wstring &strPath,NStorage::Space_t *pSpace);

	HRESULT	OpenRead(const std::wstring &strPath,IStream **ppStream);

	/* The picture that the phone keeps of a file, as an image file in memory. E_NOTIMPL if it has none. */
	HRESULT	ReadThumbnail(const std::wstring &strPath,std::vector<BYTE> *pData);

	/* Changes to the phone. None of them touches a storage itself. Names that exist already are refused. */
	HRESULT	CreateFolder(const std::wstring &strParent,const std::wstring &strName);
	HRESULT	Rename(const std::wstring &strPath,const std::wstring &strNewName);

	/* Deletes a file, or a folder that has been emptied, for good. */
	HRESULT	DeleteItem(const std::wstring &strPath);

	/* A new file of the size given by Item, written through the stream. It only exists once Commit() succeeds on it, after
	which fnCreated is called. */
	HRESULT	CreateFile(const std::wstring &strFolder,const std::wstring &strName,const NStorage::ItemInfo_t &Item,
		const std::function<void()> &fnCreated,IStream **ppStream);

	/* Copies a file, or moves a file or folder, into a folder of the same storage, on the phone itself. E_NOTIMPL if the
	phone cannot do it. */
	HRESULT	Transfer(const std::wstring &strPath,const std::wstring &strFolder,bool bMove);

	/* Removes what is left of a file that was not written in full. It must not have existed before. */
	void	RemoveAbandoned(const std::wstring &strFolder,const std::wstring &strName);

	/* Runs a task on the thread that talks to the device. */
	HRESULT	Run(const std::function<HRESULT()> &Task) { return m_Worker.Run(Task); }

	/* Called when the phone is pulled out. Cancels what is being done with it, without waiting. */
	void	Disconnect();

	/* Whether the phone still answers. Only to be called on the worker thread. */
	bool	IsConnected();

private:

	/* A folder that is being listed. */
	struct Listing_t
	{
		std::wstring									strFolder;
		Microsoft::WRL::ComPtr<IEnumPortableDeviceObjectIDs>	pEnum;
		NameSet_t										Taken;
		bool											bDone=false;
	};

	CDevice() = default;

	/* All of these are only called on the worker thread. */
	HRESULT	OpenOnWorker();
	HRESULT	ReadObject(const std::wstring &strObjectId,Object_t *pObject,IPortableDeviceValues **ppValues=NULL);
	HRESULT	ReadStorages(std::vector<Object_t> *pStorages);
	HRESULT	FindOnWorker(const std::wstring &strPath,Object_t *pObject);
	HRESULT	BeginListing(const std::wstring &strFolder,const std::wstring &strObjectId,Listing_t *pListing);
	HRESULT	ReadBatch(Listing_t *pListing,NStorage::ICancel *pCancel,std::vector<Object_t> *pObjects);
	void	Forget(const std::wstring &strPath);

	/* Deletes one object. */
	HRESULT	DeleteObjectId(const std::wstring &strObjectId);

	/* As FindOnWorker(), but also makes sure that no part of the path has been moved elsewhere since it was seen. */
	HRESULT	FindForChange(const std::wstring &strPath,Object_t *pObject);

	/* Looks in a folder as it is now. S_FALSE if there is nothing of that name in it. */
	HRESULT	FindChild(const std::wstring &strFolder,const Object_t &Folder,const std::wstring &strName);

	std::wstring							m_strPnpId;
	std::wstring							m_strSerialId;
	std::wstring							m_strName;
	std::atomic<bool>						m_bDisconnected{false};
	bool									m_bCanCopy=false;
	bool									m_bCanMove=false;

	/* Only used on the worker thread, apart from the Cancel() calls in Disconnect(). */
	Microsoft::WRL::ComPtr<IPortableDevice>				m_pDevice;
	Microsoft::WRL::ComPtr<IPortableDeviceContent>		m_pContent;
	Microsoft::WRL::ComPtr<IPortableDeviceProperties>	m_pProperties;
	Microsoft::WRL::ComPtr<IPortableDeviceKeyCollection>	m_pObjectKeys;	// What ReadObject() asks for
	std::map<std::wstring,Object_t,NameLess_t>			m_Cache;	// The items seen so far, by path

	CWorker									m_Worker;
};

/* A name as a part of a path, which cannot hold a '\'. */
std::wstring	ToPathPart(const std::wstring &strName);

/* Returns strName, or "strName (2)" and so on if it is taken already, and marks the result as taken. */
std::wstring	MakeUniqueName(const std::wstring &strName,NameSet_t *pTaken);

#endif
