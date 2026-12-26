#include "stdafx.h"
#include "Device.h"
#include "../Storage/Paths.h"

using namespace NStorage;
using Microsoft::WRL::ComPtr;

namespace
{
	/* How many items are read before they are passed on. */
	const ULONG BATCH_SIZE=64;

	/* Far more than a thumbnail should ever take. */
	const size_t MAX_THUMBNAIL_BYTES=8*1024*1024;

	HRESULT NotFound()
	{
		return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
	}

	HRESULT Cancelled()
	{
		return HRESULT_FROM_WIN32(ERROR_CANCELLED);
	}

	HRESULT Disconnected()
	{
		return HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED);
	}

	std::wstring GetString(IPortableDeviceValues *pValues,REFPROPERTYKEY Key)
	{
		LPWSTR pszValue=NULL;

		if (FAILED(pValues->GetStringValue(Key,&pszValue)) || !pszValue)
			return std::wstring();

		std::wstring strValue=pszValue;
		CoTaskMemFree(pszValue);

		return strValue;
	}

	bool GetBool(IPortableDeviceValues *pValues,REFPROPERTYKEY Key)
	{
		BOOL bValue=FALSE;

		return SUCCEEDED(pValues->GetBoolValue(Key,&bValue)) && bValue;
	}

	/* A phone gives its dates in its own local time, without a time zone. It is taken to be that of this computer. */
	bool GetDate(IPortableDeviceValues *pValues,REFPROPERTYKEY Key,FILETIME *pftDate)
	{
		PROPVARIANT Value;
		PropVariantInit(&Value);
		bool bFound=false;

		if (SUCCEEDED(pValues->GetValue(Key,&Value)) && Value.vt==VT_DATE)
		{
			SYSTEMTIME stLocal;
			SYSTEMTIME stUtc;
			bFound=VariantTimeToSystemTime(Value.date,&stLocal) &&
				TzSpecificLocalTimeToSystemTime(NULL,&stLocal,&stUtc) && SystemTimeToFileTime(&stUtc,pftDate);
		}

		PropVariantClear(&Value);

		return bFound;
	}

	/* Who is asking, and for what access. */
	HRESULT CreateClientInfo(DWORD dwAccess,IPortableDeviceValues **ppClientInfo)
	{
		ComPtr<IPortableDeviceValues> pClientInfo;
		HRESULT hr=CoCreateInstance(CLSID_PortableDeviceValues,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pClientInfo));

		if (FAILED(hr))
			return hr;

		pClientInfo->SetStringValue(WPD_CLIENT_NAME,L"ppExplorer");
		pClientInfo->SetUnsignedIntegerValue(WPD_CLIENT_MAJOR_VERSION,1);
		pClientInfo->SetUnsignedIntegerValue(WPD_CLIENT_MINOR_VERSION,0);
		pClientInfo->SetUnsignedIntegerValue(WPD_CLIENT_REVISION,0);
		pClientInfo->SetUnsignedIntegerValue(WPD_CLIENT_SECURITY_QUALITY_OF_SERVICE,SECURITY_IMPERSONATION);
		pClientInfo->SetUnsignedIntegerValue(WPD_CLIENT_DESIRED_ACCESS,dwAccess);

		*ppClientInfo=pClientInfo.Detach();

		return S_OK;
	}

	/* A collection that holds the one ID. */
	HRESULT CreateIdList(const std::wstring &strObjectId,IPortableDevicePropVariantCollection **ppIds)
	{
		ComPtr<IPortableDevicePropVariantCollection> pIds;
		HRESULT hr=CoCreateInstance(CLSID_PortableDevicePropVariantCollection,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pIds));

		if (FAILED(hr))
			return hr;

		PROPVARIANT Id;
		hr=InitPropVariantFromString(strObjectId.c_str(),&Id);

		if (FAILED(hr))
			return hr;

		hr=pIds->Add(&Id);
		PropVariantClear(&Id);

		if (SUCCEEDED(hr))
			*ppIds=pIds.Detach();

		return hr;
	}

	/* An operation on a list of objects returns S_FALSE if it failed for one, and the results say why. */
	HRESULT CheckResults(HRESULT hr,IPortableDevicePropVariantCollection *pResults)
	{
		if (hr!=S_FALSE)
			return hr;

		PROPVARIANT Result;
		PropVariantInit(&Result);
		hr=E_FAIL;

		if (pResults && SUCCEEDED(pResults->GetAt(0,&Result)) && Result.vt==VT_ERROR && FAILED(Result.scode))
			hr=Result.scode;

		PropVariantClear(&Result);

		return hr;
	}

	/* Writes a new file to a device. */
	class CWriteStream : public IStream
	{
	public:

		CWriteStream(const std::shared_ptr<CDevice> &pDevice,const ComPtr<IStream> &pStream,DWORD dwChunk,ULONGLONG ullSize,
			const std::wstring &strFolder,const std::wstring &strName,const std::function<void()> &fnCreated) :
			m_pDevice(pDevice),m_pStream(pStream),m_dwChunk(dwChunk ? dwChunk : 65536),m_ullSize(ullSize),
			m_strFolder(strFolder),m_strName(strName),m_fnCreated(fnCreated)
		{
		}

		HRESULT __stdcall QueryInterface(REFIID riid,void **ppv) override
		{
			if (!ppv)
				return E_POINTER;

			if (riid==IID_IUnknown || riid==IID_ISequentialStream || riid==IID_IStream)
			{
				*ppv=static_cast<IStream *>(this);
				AddRef();

				return S_OK;
			}

			*ppv=NULL;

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
			{
				try
				{
					Abandon();
				}
				catch (...)
				{
				}

				delete this;
			}

			return lRefCount;
		}

		HRESULT __stdcall Write(const void *pv,ULONG cb,ULONG *pcbWritten) override
		{
			ULONG ulTotal=0;
			HRESULT hr;

			try
			{
				hr=m_pDevice->Run([this,pv,cb,&ulTotal]() -> HRESULT
				{
					if (!m_pStream)
						return STG_E_REVERTED;

					/* The phone was told how much to expect. */
					if (cb>m_ullSize-m_ullWritten)
						return STG_E_MEDIUMFULL;

					while (ulTotal<cb)
					{
						ULONG ulWritten=0;
						HRESULT hrWrite=m_pStream->Write(static_cast<const BYTE *>(pv)+ulTotal,std::min(cb-ulTotal,m_dwChunk),
							&ulWritten);

						if (FAILED(hrWrite) || ulWritten==0)
						{
							if (!m_pDevice->IsConnected())
								return Disconnected();

							return FAILED(hrWrite) ? hrWrite : STG_E_WRITEFAULT;
						}

						ulTotal+=ulWritten;
						m_ullWritten+=ulWritten;
					}

					return S_OK;
				});
			}
			catch (...)
			{
				hr=E_FAIL;
			}

			if (pcbWritten)
				*pcbWritten=ulTotal;

			return hr;
		}

		HRESULT __stdcall Commit(DWORD) override
		{
			try
			{
				HRESULT hr=m_pDevice->Run([this]() -> HRESULT
				{
					if (!m_pStream)
						return STG_E_REVERTED;

					if (m_ullWritten!=m_ullSize)
						return HRESULT_FROM_WIN32(ERROR_HANDLE_EOF);

					HRESULT hrCommit=m_pStream->Commit(STGC_DEFAULT);

					if (FAILED(hrCommit))
						return m_pDevice->IsConnected() ? hrCommit : Disconnected();

					m_pStream.Reset();
					m_bCommitted=true;

					return S_OK;
				});

				if (SUCCEEDED(hr))
					m_fnCreated();

				return hr;
			}
			catch (...)
			{
				return E_FAIL;
			}
		}

		HRESULT __stdcall Read(void *,ULONG,ULONG *) override { return E_ACCESSDENIED; }
		HRESULT __stdcall Seek(LARGE_INTEGER,DWORD,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
		HRESULT __stdcall CopyTo(IStream *,ULARGE_INTEGER,ULARGE_INTEGER *,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall Revert() override { return E_NOTIMPL; }
		HRESULT __stdcall LockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall UnlockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Stat(STATSTG *,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Clone(IStream **) override { return E_NOTIMPL; }

	private:

		/* Leaves nothing behind of a file that was not committed. */
		void Abandon()
		{
			if (m_bCommitted)
				return;

			m_pDevice->Run([this]
			{
				if (m_pStream)
					m_pStream->Revert();

				m_pStream.Reset();

				return S_OK;
			});

			m_pDevice->RemoveAbandoned(m_strFolder,m_strName);
		}

		LONG						m_lRefCount=1;
		std::shared_ptr<CDevice>	m_pDevice;
		ComPtr<IStream>				m_pStream;
		DWORD						m_dwChunk;
		ULONGLONG					m_ullSize;
		ULONGLONG					m_ullWritten=0;
		bool						m_bCommitted=false;
		std::wstring				m_strFolder;
		std::wstring				m_strName;
		std::function<void()>		m_fnCreated;
	};

	/* Reads a file of a device. The device is only talked to on its own thread. */
	class CReadStream : public IStream
	{
	public:

		CReadStream(const std::shared_ptr<CDevice> &pDevice,const ComPtr<IStream> &pStream,DWORD dwChunk) :
			m_pDevice(pDevice),m_pStream(pStream),m_dwChunk(dwChunk ? dwChunk : 65536)
		{
		}

		HRESULT __stdcall QueryInterface(REFIID riid,void **ppv) override
		{
			if (!ppv)
				return E_POINTER;

			if (riid==IID_IUnknown || riid==IID_ISequentialStream || riid==IID_IStream)
			{
				*ppv=static_cast<IStream *>(this);
				AddRef();

				return S_OK;
			}

			*ppv=NULL;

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
			{
				try
				{
					m_pDevice->Run([this] { m_pStream.Reset(); return S_OK; });
				}
				catch (...)
				{
				}

				delete this;
			}

			return lRefCount;
		}

		HRESULT __stdcall Read(void *pv,ULONG cb,ULONG *pcbRead) override
		{
			ULONG ulTotal=0;
			HRESULT hr;

			try
			{
				hr=m_pDevice->Run([this,pv,cb,&ulTotal]() -> HRESULT
				{
					while (ulTotal<cb)
					{
						ULONG ulRead=0;
						HRESULT hrRead=m_pStream->Read(static_cast<BYTE *>(pv)+ulTotal,std::min(cb-ulTotal,m_dwChunk),&ulRead);

						/* A phone that was pulled out must not look like the end of the file. */
						if ((FAILED(hrRead) || ulRead==0) && !m_pDevice->IsConnected())
							return Disconnected();

						if (FAILED(hrRead))
							return hrRead;

						if (ulRead==0)
							return S_FALSE;

						ulTotal+=ulRead;
					}

					return S_OK;
				});
			}
			catch (...)
			{
				hr=E_FAIL;
			}

			if (pcbRead)
				*pcbRead=ulTotal;

			return hr;
		}

		HRESULT __stdcall Write(const void *,ULONG,ULONG *) override { return E_ACCESSDENIED; }
		HRESULT __stdcall Seek(LARGE_INTEGER,DWORD,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall SetSize(ULARGE_INTEGER) override { return E_NOTIMPL; }
		HRESULT __stdcall CopyTo(IStream *,ULARGE_INTEGER,ULARGE_INTEGER *,ULARGE_INTEGER *) override { return E_NOTIMPL; }
		HRESULT __stdcall Commit(DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Revert() override { return E_NOTIMPL; }
		HRESULT __stdcall LockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall UnlockRegion(ULARGE_INTEGER,ULARGE_INTEGER,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Stat(STATSTG *,DWORD) override { return E_NOTIMPL; }
		HRESULT __stdcall Clone(IStream **) override { return E_NOTIMPL; }

	private:

		LONG						m_lRefCount=1;
		std::shared_ptr<CDevice>	m_pDevice;
		ComPtr<IStream>				m_pStream;
		DWORD						m_dwChunk;
	};
}

std::wstring ToPathPart(const std::wstring &strName)
{
	std::wstring strPart=strName;
	std::replace(strPart.begin(),strPart.end(),L'\\',L'_');

	return strPart;
}

std::wstring MakeUniqueName(const std::wstring &strName,NameSet_t *pTaken)
{
	std::wstring strUnique=strName;

	for (int i=2; !pTaken->insert(strUnique).second; i++)
		strUnique=strName+L" ("+std::to_wstring(i)+L")";

	return strUnique;
}

HRESULT CDevice::Open(const std::wstring &strPnpId,std::shared_ptr<CDevice> *ppDevice)
{
	std::shared_ptr<CDevice> pDevice(new CDevice());
	pDevice->m_strPnpId=strPnpId;

	CDevice *pRaw=pDevice.get();
	HRESULT hr=pDevice->m_Worker.Run([pRaw] { return pRaw->OpenOnWorker(); });

	if (hr==S_OK)
		*ppDevice=pDevice;

	return hr;
}

CDevice::~CDevice()
{
	/* Released on the worker thread, where it was created. */
	try
	{
		m_Worker.Run([this]
		{
			m_pObjectKeys.Reset();
			m_pProperties.Reset();
			m_pContent.Reset();

			if (m_pDevice)
			{
				m_pDevice->Close();
				m_pDevice.Reset();
			}

			return S_OK;
		});
	}
	catch (...)
	{
	}
}

void CDevice::Disconnect()
{
	m_bDisconnected=true;

	/* Both were set before the device was given out, and stay until it is destroyed. */
	if (m_pContent)
		m_pContent->Cancel();

	if (m_pDevice)
		m_pDevice->Cancel();
}

bool CDevice::IsConnected()
{
	if (m_bDisconnected)
		return false;

	ComPtr<IPortableDeviceValues> pValues;

	return SUCCEEDED(m_pProperties->GetValues(WPD_DEVICE_OBJECT_ID,NULL,&pValues));
}

HRESULT CDevice::OpenOnWorker()
{
	ComPtr<IPortableDeviceValues> pClientInfo;
	HRESULT hr=CreateClientInfo(GENERIC_READ|GENERIC_WRITE,&pClientInfo);

	if (FAILED(hr))
		return hr;

	ComPtr<IPortableDevice> pDevice;
	hr=CoCreateInstance(CLSID_PortableDeviceFTM,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pDevice));

	if (FAILED(hr))
		return hr;

	hr=pDevice->Open(m_strPnpId.c_str(),pClientInfo.Get());

	/* A device that cannot be written to can still be read. */
	if (hr==E_ACCESSDENIED && SUCCEEDED(CreateClientInfo(GENERIC_READ,&pClientInfo)))
		hr=pDevice->Open(m_strPnpId.c_str(),pClientInfo.Get());

	if (FAILED(hr))
		return hr;

	m_pDevice=pDevice;
	hr=pDevice->Content(&m_pContent);

	if (SUCCEEDED(hr))
		hr=m_pContent->Properties(&m_pProperties);

	/* All the properties of the device itself are asked for. */
	ComPtr<IPortableDeviceValues> pValues;

	if (SUCCEEDED(hr))
		hr=m_pProperties->GetValues(WPD_DEVICE_OBJECT_ID,NULL,&pValues);

	if (FAILED(hr))
		return hr;

	/* Only these are asked for of each item: a phone takes much longer to give all of its properties. */
	hr=CoCreateInstance(CLSID_PortableDeviceKeyCollection,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&m_pObjectKeys));

	if (FAILED(hr))
		return hr;

	const PROPERTYKEY *Keys[]={&WPD_OBJECT_ORIGINAL_FILE_NAME,&WPD_OBJECT_NAME,&WPD_OBJECT_CONTENT_TYPE,&WPD_OBJECT_SIZE,
		&WPD_OBJECT_DATE_MODIFIED,&WPD_OBJECT_ISHIDDEN,&WPD_OBJECT_ISSYSTEM,&WPD_FUNCTIONAL_OBJECT_CATEGORY,&WPD_OBJECT_PARENT_ID};

	for (const PROPERTYKEY *pKey : Keys)
		m_pObjectKeys->Add(*pKey);

	/* Not every phone can copy or move by itself. */
	ComPtr<IPortableDeviceCapabilities> pCapabilities;
	ComPtr<IPortableDeviceKeyCollection> pCommands;
	DWORD dwCommands=0;

	if (SUCCEEDED(m_pDevice->Capabilities(&pCapabilities)) && SUCCEEDED(pCapabilities->GetSupportedCommands(&pCommands)) &&
		SUCCEEDED(pCommands->GetCount(&dwCommands)))
	{
		for (DWORD i=0; i<dwCommands; i++)
		{
			PROPERTYKEY Command;

			if (FAILED(pCommands->GetAt(i,&Command)))
				continue;

			if (IsEqualPropertyKey(Command,WPD_COMMAND_OBJECT_MANAGEMENT_COPY_OBJECTS))
				m_bCanCopy=true;
			else if (IsEqualPropertyKey(Command,WPD_COMMAND_OBJECT_MANAGEMENT_MOVE_OBJECTS))
				m_bCanMove=true;
		}
	}

	if (GetString(pValues.Get(),WPD_DEVICE_PROTOCOL).compare(0,3,L"MTP")!=0)
		return S_FALSE;

	m_strName=GetString(pValues.Get(),WPD_DEVICE_FRIENDLY_NAME);

	if (m_strName.empty())
		m_strName=GetString(pValues.Get(),WPD_DEVICE_MODEL);

	if (m_strName.empty())
		m_strName=L"Phone";

	m_strName=ToPathPart(m_strName);

	m_strSerialId=GetString(pValues.Get(),WPD_DEVICE_SERIAL_NUMBER);

	/* The ID given by Windows can change with the USB port, so it is only used for a device without a serial number. */
	if (m_strSerialId.empty())
		m_strSerialId=m_strPnpId;

	m_strSerialId=ToPathPart(m_strSerialId);

	return S_OK;
}

/* Reads what a listing shows about an item. strName is not set. */
HRESULT CDevice::ReadObject(const std::wstring &strObjectId,Object_t *pObject,IPortableDeviceValues **ppValues)
{
	ComPtr<IPortableDeviceValues> pValues;
	HRESULT hr=m_pProperties->GetValues(strObjectId.c_str(),m_pObjectKeys.Get(),&pValues);

	if (FAILED(hr))
		return hr;

	pObject->strObjectId=strObjectId;
	pObject->strParentId=GetString(pValues.Get(),WPD_OBJECT_PARENT_ID);
	pObject->bCanMove=m_bCanMove;
	pObject->strRawName=GetString(pValues.Get(),WPD_OBJECT_ORIGINAL_FILE_NAME);

	if (pObject->strRawName.empty())
		pObject->strRawName=GetString(pValues.Get(),WPD_OBJECT_NAME);

	GUID ContentType=GUID_NULL;
	pValues->GetGuidValue(WPD_OBJECT_CONTENT_TYPE,&ContentType);
	pObject->bFolder=IsEqualGUID(ContentType,WPD_CONTENT_TYPE_FOLDER) ||
		IsEqualGUID(ContentType,WPD_CONTENT_TYPE_FUNCTIONAL_OBJECT);

	pObject->bHidden=GetBool(pValues.Get(),WPD_OBJECT_ISHIDDEN);
	pObject->bSystem=GetBool(pValues.Get(),WPD_OBJECT_ISSYSTEM);
	pObject->bSizeKnown=!pObject->bFolder &&
		SUCCEEDED(pValues->GetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE,&pObject->ullSize));
	pObject->bDateKnown=GetDate(pValues.Get(),WPD_OBJECT_DATE_MODIFIED,&pObject->ftModified);

	if (ppValues)
		*ppValues=pValues.Detach();

	return S_OK;
}

HRESULT CDevice::ReadStorages(std::vector<Object_t> *pStorages)
{
	ComPtr<IEnumPortableDeviceObjectIDs> pEnum;
	HRESULT hr=m_pContent->EnumObjects(0,WPD_DEVICE_OBJECT_ID,NULL,&pEnum);

	if (FAILED(hr))
		return hr;

	NameSet_t Taken;

	for (;;)
	{
		LPWSTR pszObjectId=NULL;
		ULONG uFetched=0;
		hr=pEnum->Next(1,&pszObjectId,&uFetched);

		if (FAILED(hr))
			return hr;

		if (uFetched!=1)
			break;

		std::wstring strObjectId=pszObjectId;
		CoTaskMemFree(pszObjectId);

		Object_t Storage;
		ComPtr<IPortableDeviceValues> pValues;

		if (FAILED(ReadObject(strObjectId,&Storage,&pValues)))
			continue;

		/* The device also has objects that are not storages (for its services, for example). */
		GUID Category;

		if (FAILED(pValues->GetGuidValue(WPD_FUNCTIONAL_OBJECT_CATEGORY,&Category)) ||
			!IsEqualGUID(Category,WPD_FUNCTIONAL_CATEGORY_STORAGE))
		{
			continue;
		}

		Storage.strName=MakeUniqueName(Storage.strRawName.empty() ? L"Storage" : ToPathPart(Storage.strRawName),&Taken);
		Storage.bStorage=true;
		m_Cache[Storage.strName]=Storage;
		pStorages->push_back(Storage);
	}

	return S_OK;
}

/* Drops an item, and anything inside it, from the cache. */
void CDevice::Forget(const std::wstring &strPath)
{
	m_Cache.erase(strPath);

	std::wstring strPrefix=strPath+L"\\";
	auto itr=m_Cache.lower_bound(strPrefix);

	while (itr!=m_Cache.end() && IsSameOrInside(itr->first,strPath))
		itr=m_Cache.erase(itr);
}

HRESULT CDevice::FindOnWorker(const std::wstring &strPath,Object_t *pObject)
{
	auto itr=m_Cache.find(strPath);

	if (itr!=m_Cache.end())
	{
		/* The item may have been deleted or renamed on the phone since it was seen. */
		Object_t Current;

		if (SUCCEEDED(ReadObject(itr->second.strObjectId,&Current)) && Current.strRawName==itr->second.strRawName)
		{
			Current.strName=itr->second.strName;
			Current.bStorage=itr->second.bStorage;
			itr->second=Current;
			*pObject=Current;

			return S_OK;
		}

		Forget(strPath);
	}

	std::wstring strParent=ParentPath(strPath);
	HRESULT hr;

	if (strParent.empty())
	{
		std::vector<Object_t> Storages;
		hr=ReadStorages(&Storages);
	}
	else
	{
		Object_t Parent;
		hr=FindOnWorker(strParent,&Parent);

		if (FAILED(hr))
			return hr;

		if (!Parent.bFolder)
			return NotFound();

		Listing_t Listing;
		hr=BeginListing(strParent,Parent.strObjectId,&Listing);

		while (SUCCEEDED(hr) && !Listing.bDone)
		{
			std::vector<Object_t> Objects;
			hr=ReadBatch(&Listing,NULL,&Objects);
		}
	}

	if (FAILED(hr))
		return hr;

	itr=m_Cache.find(strPath);

	if (itr==m_Cache.end())
		return NotFound();

	*pObject=itr->second;

	return S_OK;
}

HRESULT CDevice::BeginListing(const std::wstring &strFolder,const std::wstring &strObjectId,Listing_t *pListing)
{
	/* What was inside is read again. */
	std::wstring strPrefix=strFolder+L"\\";
	auto itr=m_Cache.lower_bound(strPrefix);

	while (itr!=m_Cache.end() && IsSameOrInside(itr->first,strFolder))
		itr=m_Cache.erase(itr);

	pListing->strFolder=strFolder;

	return m_pContent->EnumObjects(0,strObjectId.c_str(),NULL,&pListing->pEnum);
}

HRESULT CDevice::ReadBatch(Listing_t *pListing,ICancel *pCancel,std::vector<Object_t> *pObjects)
{
	LPWSTR Ids[BATCH_SIZE]={};
	ULONG uFetched=0;
	HRESULT hr=pListing->pEnum->Next(BATCH_SIZE,Ids,&uFetched);

	if (FAILED(hr))
		return IsConnected() ? hr : Disconnected();

	pListing->bDone=(uFetched==0);
	hr=S_OK;

	for (ULONG i=0; i<uFetched; i++)
	{
		if (hr==S_OK && pCancel && pCancel->IsCancelled())
			hr=Cancelled();

		Object_t Object;

		/* An item that cannot be read is left out, unless that is because the phone was pulled out. */
		if (hr==S_OK)
		{
			if (FAILED(ReadObject(Ids[i],&Object)))
			{
				if (!IsConnected())
					hr=Disconnected();
			}
			else if (!Object.strRawName.empty())
			{
				Object.strName=MakeUniqueName(ToPathPart(Object.strRawName),&pListing->Taken);
				m_Cache[JoinPath(pListing->strFolder,Object.strName)]=Object;
				pObjects->push_back(Object);
			}
		}

		CoTaskMemFree(Ids[i]);
	}

	/* A listing that was cut short must not look complete. */
	if (hr==S_OK && pListing->bDone && !IsConnected())
		hr=Disconnected();

	return hr;
}

HRESULT CDevice::Find(const std::wstring &strPath,Object_t *pObject)
{
	return m_Worker.Run([this,&strPath,pObject] { return FindOnWorker(strPath,pObject); });
}

HRESULT CDevice::List(const std::wstring &strFolder,ICancel *pCancel,const ObjectFn &fn)
{
	Listing_t Listing;
	std::vector<Object_t> Objects;

	HRESULT hr=m_Worker.Run([this,&strFolder,&Listing,&Objects]() -> HRESULT
	{
		if (strFolder.empty())
		{
			Listing.bDone=true;
			return ReadStorages(&Objects);
		}

		Object_t Folder;
		HRESULT hrFind=FindOnWorker(strFolder,&Folder);

		if (FAILED(hrFind))
			return hrFind;

		if (!Folder.bFolder)
			return HRESULT_FROM_WIN32(ERROR_DIRECTORY);

		return BeginListing(strFolder,Folder.strObjectId,&Listing);
	});

	while (SUCCEEDED(hr))
	{
		/* Passed on here, on the thread of the caller, so that the device is free in the meantime. */
		for (const Object_t &Object : Objects)
		{
			if (pCancel && pCancel->IsCancelled())
			{
				hr=Cancelled();
				break;
			}

			fn(Object);
		}

		if (FAILED(hr) || Listing.bDone)
			break;

		Objects.clear();
		hr=m_Worker.Run([this,&Listing,pCancel,&Objects] { return ReadBatch(&Listing,pCancel,&Objects); });
	}

	m_Worker.Run([&Listing] { Listing.pEnum.Reset(); return S_OK; });

	/* Whatever the phone gave as the reason. */
	if (FAILED(hr) && m_bDisconnected)
		hr=Disconnected();

	return hr;
}

HRESULT CDevice::GetSpace(const std::wstring &strPath,Space_t *pSpace)
{
	return m_Worker.Run([this,&strPath,pSpace]() -> HRESULT
	{
		std::vector<Object_t> Storages;

		if (strPath.empty())
		{
			HRESULT hr=ReadStorages(&Storages);

			if (FAILED(hr))
				return hr;
		}
		else
		{
			Object_t Storage;
			HRESULT hr=FindOnWorker(strPath.substr(0,strPath.find(L'\\')),&Storage);

			if (FAILED(hr))
				return hr;

			Storages.push_back(Storage);
		}

		Space_t Total={};

		for (const Object_t &Storage : Storages)
		{
			ComPtr<IPortableDeviceValues> pValues;
			HRESULT hr=m_pProperties->GetValues(Storage.strObjectId.c_str(),NULL,&pValues);

			if (FAILED(hr))
				return hr;

			ULONGLONG ullCapacity=0;
			ULONGLONG ullFree=0;
			hr=pValues->GetUnsignedLargeIntegerValue(WPD_STORAGE_CAPACITY,&ullCapacity);

			if (SUCCEEDED(hr))
				hr=pValues->GetUnsignedLargeIntegerValue(WPD_STORAGE_FREE_SPACE_IN_BYTES,&ullFree);

			if (FAILED(hr))
				return hr;

			Total.ullTotal+=ullCapacity;
			Total.ullFree+=ullFree;
		}

		*pSpace=Total;

		return Storages.empty() ? NotFound() : S_OK;
	});
}

HRESULT CDevice::OpenRead(const std::wstring &strPath,IStream **ppStream)
{
	ComPtr<IStream> pStream;
	DWORD dwChunk=0;

	HRESULT hr=m_Worker.Run([this,&strPath,&pStream,&dwChunk]() -> HRESULT
	{
		Object_t File;
		HRESULT hrFind=FindOnWorker(strPath,&File);

		if (FAILED(hrFind))
			return hrFind;

		if (File.bFolder)
			return E_ACCESSDENIED;

		ComPtr<IPortableDeviceResources> pResources;
		HRESULT hrStream=m_pContent->Transfer(&pResources);

		if (SUCCEEDED(hrStream))
			hrStream=pResources->GetStream(File.strObjectId.c_str(),WPD_RESOURCE_DEFAULT,STGM_READ,&dwChunk,&pStream);

		return hrStream;
	});

	if (SUCCEEDED(hr))
		*ppStream=new CReadStream(shared_from_this(),pStream,dwChunk);

	return hr;
}

HRESULT CDevice::ReadThumbnail(const std::wstring &strPath,std::vector<BYTE> *pData)
{
	return m_Worker.Run([this,&strPath,pData]() -> HRESULT
	{
		Object_t File;
		HRESULT hr=FindOnWorker(strPath,&File);

		if (FAILED(hr))
			return hr;

		if (File.bFolder)
			return E_NOTIMPL;

		ComPtr<IPortableDeviceResources> pResources;
		ComPtr<IStream> pStream;
		DWORD dwChunk=0;
		hr=m_pContent->Transfer(&pResources);

		if (SUCCEEDED(hr))
			hr=pResources->GetStream(File.strObjectId.c_str(),WPD_RESOURCE_THUMBNAIL,STGM_READ,&dwChunk,&pStream);

		if (FAILED(hr))
			return IsConnected() ? E_NOTIMPL : Disconnected();

		std::vector<BYTE> Chunk(dwChunk ? dwChunk : 65536);
		pData->clear();

		for (;;)
		{
			ULONG ulRead=0;
			hr=pStream->Read(Chunk.data(),static_cast<ULONG>(Chunk.size()),&ulRead);

			if (FAILED(hr))
				return IsConnected() ? hr : Disconnected();

			if (ulRead==0)
				break;

			if (pData->size()+ulRead>MAX_THUMBNAIL_BYTES)
				return E_NOTIMPL;

			pData->insert(pData->end(),Chunk.begin(),Chunk.begin()+ulRead);
		}

		if (pData->empty())
			return IsConnected() ? E_NOTIMPL : Disconnected();

		return S_OK;
	});
}

HRESULT CDevice::FindForChange(const std::wstring &strPath,Object_t *pObject)
{
	/* A second go reads again what has moved since it was seen. */
	for (int i=0; i<2; i++)
	{
		std::wstring strParentId;
		bool bMoved=false;

		for (size_t uEnd=0; uEnd!=std::wstring::npos && !bMoved; )
		{
			uEnd=strPath.find(L'\\',uEnd ? uEnd+1 : 0);
			std::wstring strPart=strPath.substr(0,uEnd);
			HRESULT hr=FindOnWorker(strPart,pObject);

			if (FAILED(hr))
				return hr;

			if (!strParentId.empty() && !pObject->strParentId.empty() && pObject->strParentId!=strParentId)
			{
				Forget(strPart);
				bMoved=true;
			}

			strParentId=pObject->strObjectId;
		}

		if (!bMoved)
			return S_OK;
	}

	return NotFound();
}

HRESULT CDevice::FindChild(const std::wstring &strFolder,const Object_t &Folder,const std::wstring &strName)
{
	Listing_t Listing;
	HRESULT hr=BeginListing(strFolder,Folder.strObjectId,&Listing);

	while (SUCCEEDED(hr) && !Listing.bDone)
	{
		std::vector<Object_t> Objects;
		hr=ReadBatch(&Listing,NULL,&Objects);
	}

	if (FAILED(hr))
		return hr;

	return m_Cache.count(JoinPath(strFolder,strName)) ? S_OK : S_FALSE;
}

HRESULT CDevice::CreateFolder(const std::wstring &strParent,const std::wstring &strName)
{
	return m_Worker.Run([this,&strParent,&strName]() -> HRESULT
	{
		Object_t Parent;
		HRESULT hr=FindForChange(strParent,&Parent);

		if (FAILED(hr))
			return hr;

		if (!Parent.bFolder)
			return HRESULT_FROM_WIN32(ERROR_DIRECTORY);

		/* Checked here, since a phone may accept a name that is taken. */
		hr=FindChild(strParent,Parent,strName);

		if (FAILED(hr))
			return hr;

		if (hr==S_OK)
			return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);

		ComPtr<IPortableDeviceValues> pValues;
		hr=CoCreateInstance(CLSID_PortableDeviceValues,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pValues));

		if (FAILED(hr))
			return hr;

		pValues->SetStringValue(WPD_OBJECT_PARENT_ID,Parent.strObjectId.c_str());
		pValues->SetStringValue(WPD_OBJECT_NAME,strName.c_str());
		pValues->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME,strName.c_str());
		pValues->SetGuidValue(WPD_OBJECT_CONTENT_TYPE,WPD_CONTENT_TYPE_FOLDER);

		LPWSTR pszObjectId=NULL;
		hr=m_pContent->CreateObjectWithPropertiesOnly(pValues.Get(),&pszObjectId);
		CoTaskMemFree(pszObjectId);

		if (FAILED(hr) && !IsConnected())
			return Disconnected();

		return hr;
	});
}

HRESULT CDevice::Rename(const std::wstring &strPath,const std::wstring &strNewName)
{
	return m_Worker.Run([this,&strPath,&strNewName]() -> HRESULT
	{
		Object_t Object;
		HRESULT hr=FindForChange(strPath,&Object);

		if (FAILED(hr))
			return hr;

		if (Object.bStorage)
			return E_ACCESSDENIED;

		/* A change of case only would find the item itself. */
		if (!NamesEqual(NameFromPath(strPath),strNewName))
		{
			std::wstring strParent=ParentPath(strPath);
			Object_t Parent;
			hr=FindOnWorker(strParent,&Parent);

			if (SUCCEEDED(hr))
				hr=FindChild(strParent,Parent,strNewName);

			if (FAILED(hr))
				return hr;

			if (hr==S_OK)
				return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
		}

		ComPtr<IPortableDeviceValues> pValues;
		hr=CoCreateInstance(CLSID_PortableDeviceValues,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pValues));

		if (FAILED(hr))
			return hr;

		pValues->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME,strNewName.c_str());

		ComPtr<IPortableDeviceValues> pResults;
		hr=m_pProperties->SetValues(Object.strObjectId.c_str(),pValues.Get(),&pResults);

		/* S_FALSE means that the property was not set, and the results say why. */
		if (hr==S_FALSE)
		{
			HRESULT hrValue=E_FAIL;

			if (pResults)
				pResults->GetErrorValue(WPD_OBJECT_ORIGINAL_FILE_NAME,&hrValue);

			hr=FAILED(hrValue) ? hrValue : E_FAIL;
		}

		if (FAILED(hr))
			return IsConnected() ? hr : Disconnected();

		Forget(strPath);

		return S_OK;
	});
}

HRESULT CDevice::DeleteItem(const std::wstring &strPath)
{
	return m_Worker.Run([this,&strPath]() -> HRESULT
	{
		Object_t Object;
		HRESULT hr=FindForChange(strPath,&Object);

		if (FAILED(hr))
			return hr;

		if (Object.bStorage)
			return E_ACCESSDENIED;

		hr=DeleteObjectId(Object.strObjectId);

		if (FAILED(hr))
			return IsConnected() ? hr : Disconnected();

		Forget(strPath);

		return S_OK;
	});
}

HRESULT CDevice::DeleteObjectId(const std::wstring &strObjectId)
{
	ComPtr<IPortableDevicePropVariantCollection> pIds;
	HRESULT hr=CreateIdList(strObjectId,&pIds);

	if (FAILED(hr))
		return hr;

	ComPtr<IPortableDevicePropVariantCollection> pResults;
	hr=m_pContent->Delete(PORTABLE_DEVICE_DELETE_NO_RECURSION,pIds.Get(),&pResults);

	return CheckResults(hr,pResults.Get());
}

HRESULT CDevice::CreateFile(const std::wstring &strFolder,const std::wstring &strName,const ItemInfo_t &Item,
	const std::function<void()> &fnCreated,IStream **ppStream)
{
	ComPtr<IStream> pStream;
	DWORD dwChunk=0;

	HRESULT hr=m_Worker.Run([this,&strFolder,&strName,&Item,&pStream,&dwChunk]() -> HRESULT
	{
		Object_t Folder;
		HRESULT hrCreate=FindForChange(strFolder,&Folder);

		if (FAILED(hrCreate))
			return hrCreate;

		if (!Folder.bFolder)
			return HRESULT_FROM_WIN32(ERROR_DIRECTORY);

		hrCreate=FindChild(strFolder,Folder,strName);

		if (FAILED(hrCreate))
			return hrCreate;

		if (hrCreate==S_OK)
			return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);

		ComPtr<IPortableDeviceValues> pValues;
		hrCreate=CoCreateInstance(CLSID_PortableDeviceValues,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pValues));

		if (FAILED(hrCreate))
			return hrCreate;

		pValues->SetStringValue(WPD_OBJECT_PARENT_ID,Folder.strObjectId.c_str());
		pValues->SetStringValue(WPD_OBJECT_NAME,strName.c_str());
		pValues->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME,strName.c_str());
		pValues->SetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE,Item.ullSize);
		pValues->SetGuidValue(WPD_OBJECT_CONTENT_TYPE,WPD_CONTENT_TYPE_GENERIC_FILE);
		pValues->SetGuidValue(WPD_OBJECT_FORMAT,WPD_OBJECT_FORMAT_UNSPECIFIED);

		/* The phone is free to ignore the date. */
		SYSTEMTIME stUtc;
		SYSTEMTIME stLocal;
		PROPVARIANT Date;
		PropVariantInit(&Date);
		Date.vt=VT_DATE;

		if (Item.bDateKnown && FileTimeToSystemTime(&Item.ftModified,&stUtc) &&
			SystemTimeToTzSpecificLocalTime(NULL,&stUtc,&stLocal) && SystemTimeToVariantTime(&stLocal,&Date.date))
		{
			pValues->SetValue(WPD_OBJECT_DATE_MODIFIED,&Date);
		}

		hrCreate=m_pContent->CreateObjectWithPropertiesAndData(pValues.Get(),&pStream,&dwChunk,NULL);

		if (FAILED(hrCreate) && !IsConnected())
			return Disconnected();

		return hrCreate;
	});

	if (SUCCEEDED(hr))
		*ppStream=new CWriteStream(shared_from_this(),pStream,dwChunk,Item.ullSize,strFolder,strName,fnCreated);

	return hr;
}

void CDevice::RemoveAbandoned(const std::wstring &strFolder,const std::wstring &strName)
{
	m_Worker.Run([this,&strFolder,&strName]() -> HRESULT
	{
		Object_t Folder;

		if (FAILED(FindForChange(strFolder,&Folder)) || FindChild(strFolder,Folder,strName)!=S_OK)
			return S_OK;

		std::wstring strPath=JoinPath(strFolder,strName);
		auto itr=m_Cache.find(strPath);

		if (itr!=m_Cache.end() && !itr->second.bFolder)
		{
			DeleteObjectId(itr->second.strObjectId);
			Forget(strPath);
		}

		return S_OK;
	});
}

HRESULT CDevice::Transfer(const std::wstring &strPath,const std::wstring &strFolder,bool bMove)
{
	return m_Worker.Run([this,&strPath,&strFolder,bMove]() -> HRESULT
	{
		Object_t Object;
		HRESULT hr=FindForChange(strPath,&Object);

		if (FAILED(hr))
			return hr;

		if (Object.bStorage)
			return E_ACCESSDENIED;

		if (IsSameOrInside(strFolder,strPath))
			return E_INVALIDARG;

		/* A folder is copied an item at a time by the caller, so that a copy is never left half done without it being known.
		Between storages, the caller copies through this computer. */
		if ((bMove ? !m_bCanMove : (!m_bCanCopy || Object.bFolder)) ||
			!NamesEqual(strPath.substr(0,strPath.find(L'\\')),strFolder.substr(0,strFolder.find(L'\\'))))
		{
			return E_NOTIMPL;
		}

		Object_t Folder;
		hr=FindForChange(strFolder,&Folder);

		if (FAILED(hr))
			return hr;

		if (!Folder.bFolder)
			return HRESULT_FROM_WIN32(ERROR_DIRECTORY);

		std::wstring strName=NameFromPath(strPath);
		hr=FindChild(strFolder,Folder,strName);

		if (FAILED(hr))
			return hr;

		if (hr==S_OK)
			return HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);

		ComPtr<IPortableDevicePropVariantCollection> pIds;
		hr=CreateIdList(Object.strObjectId,&pIds);

		if (FAILED(hr))
			return hr;

		ComPtr<IPortableDevicePropVariantCollection> pResults;
		hr=bMove ? m_pContent->Move(pIds.Get(),Folder.strObjectId.c_str(),&pResults) :
			m_pContent->Copy(pIds.Get(),Folder.strObjectId.c_str(),&pResults);
		hr=CheckResults(hr,pResults.Get());

		if (hr==E_NOTIMPL || hr==HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED))
			return E_NOTIMPL;

		if (FAILED(hr))
			return IsConnected() ? hr : Disconnected();

		if (bMove)
			Forget(strPath);

		/* Only believed once it is there. */
		hr=FindChild(strFolder,Folder,strName);

		if (FAILED(hr))
			return hr;

		return hr==S_OK ? S_OK : E_FAIL;
	});
}
