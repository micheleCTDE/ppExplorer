#include "stdafx.h"
#include <new>
#include "Device.h"
#include "Watcher.h"
#include "../Storage/Paths.h"
#include "../Storage/Storage.h"

using namespace NStorage;
using Microsoft::WRL::ComPtr;

/* The provider for Android phones, through Windows Portable Devices (MTP). A path is "ID\Storage\folder\file", where ID is the
serial number of the phone; GetDisplayPath() puts the name of the phone in its place.

Items can be created, renamed and deleted, and copied or moved where the phone can do that itself. */

namespace
{
	/* A connected phone, with its ID in paths and the name that is shown for it. */
	struct Listed_t
	{
		std::wstring				strId;
		std::wstring				strName;
		std::shared_ptr<CDevice>	pDevice;
	};

	HRESULT NotFound()
	{
		return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
	}

	/* No C++ exception may leave the DLL. */
	template <typename Function>
	HRESULT Guard(Function fn)
	{
		try
		{
			return fn();
		}
		catch (const std::bad_alloc &)
		{
			return E_OUTOFMEMORY;
		}
		catch (...)
		{
			return E_FAIL;
		}
	}

	/* The phone itself, which is a folder of the root. */
	void SendDevice(const std::wstring &strName,IItemSink *pSink)
	{
		ItemInfo_t Info={};
		Info.pszName=strName.c_str();
		Info.dwFlags=ITEM_FOLDER;
		pSink->OnItem(Info);
	}

	void SendObject(const Object_t &Object,IItemSink *pSink)
	{
		ItemInfo_t Info={};
		Info.pszName=Object.strName.c_str();
		Info.dwFlags=(Object.bFolder ? ITEM_FOLDER : 0) | (Object.bHidden ? ITEM_HIDDEN : 0) | (Object.bSystem ? ITEM_SYSTEM : 0);
		/* A storage itself can only be filled. */
		Info.dwCapabilities=Object.bStorage ? CAP_CREATE :
			(CAP_COPY | CAP_RENAME | CAP_DELETE | (Object.bCanMove ? CAP_MOVE : 0) |
			(Object.bFolder ? CAP_CREATE : 0));
		Info.ullSize=Object.ullSize;
		Info.ftModified=Object.ftModified;
		Info.bSizeKnown=Object.bSizeKnown;
		Info.bDateKnown=Object.bDateKnown;
		pSink->OnItem(Info);
	}

	/* Splits a path into the ID of the phone and the path inside it. */
	void SplitPath(const std::wstring &strPath,std::wstring *pstrDevice,std::wstring *pstrRest)
	{
		size_t uSeparator=strPath.find(L'\\');
		*pstrDevice=strPath.substr(0,uSeparator);
		*pstrRest=(uSeparator==std::wstring::npos) ? std::wstring() : strPath.substr(uSeparator+1);
	}

	/* Turns an image file held in memory into a bitmap of no more than uSize pixels wide or high. */
	HRESULT DecodeImage(std::vector<BYTE> &Data,UINT uSize,HBITMAP *phBitmap)
	{
		ComPtr<IWICImagingFactory> pFactory;
		HRESULT hr=CoCreateInstance(CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pFactory));

		ComPtr<IWICStream> pStream;

		if (SUCCEEDED(hr))
			hr=pFactory->CreateStream(&pStream);

		if (SUCCEEDED(hr))
			hr=pStream->InitializeFromMemory(Data.data(),static_cast<DWORD>(Data.size()));

		ComPtr<IWICBitmapDecoder> pDecoder;

		if (SUCCEEDED(hr))
			hr=pFactory->CreateDecoderFromStream(pStream.Get(),NULL,WICDecodeMetadataCacheOnDemand,&pDecoder);

		ComPtr<IWICBitmapFrameDecode> pFrame;

		if (SUCCEEDED(hr))
			hr=pDecoder->GetFrame(0,&pFrame);

		UINT uWidth=0;
		UINT uHeight=0;

		if (SUCCEEDED(hr))
			hr=pFrame->GetSize(&uWidth,&uHeight);

		if (FAILED(hr))
			return hr;

		if (uWidth==0 || uHeight==0)
			return E_FAIL;

		ComPtr<IWICBitmapSource> pSource=pFrame;
		UINT uLargest=(std::max)(uWidth,uHeight);

		if (uLargest>uSize)
		{
			uWidth=(std::max)(1u,static_cast<UINT>(static_cast<ULONGLONG>(uWidth)*uSize/uLargest));
			uHeight=(std::max)(1u,static_cast<UINT>(static_cast<ULONGLONG>(uHeight)*uSize/uLargest));

			ComPtr<IWICBitmapScaler> pScaler;
			hr=pFactory->CreateBitmapScaler(&pScaler);

			if (SUCCEEDED(hr))
				hr=pScaler->Initialize(pSource.Get(),uWidth,uHeight,WICBitmapInterpolationModeFant);

			if (FAILED(hr))
				return hr;

			pSource=pScaler;
		}

		ComPtr<IWICFormatConverter> pConverter;
		hr=pFactory->CreateFormatConverter(&pConverter);

		if (SUCCEEDED(hr))
		{
			hr=pConverter->Initialize(pSource.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,NULL,0.0,
				WICBitmapPaletteTypeCustom);
		}

		if (FAILED(hr))
			return hr;

		BITMAPINFO Info={};
		Info.bmiHeader.biSize=sizeof(Info.bmiHeader);
		Info.bmiHeader.biWidth=static_cast<LONG>(uWidth);
		Info.bmiHeader.biHeight=-static_cast<LONG>(uHeight); // Top down
		Info.bmiHeader.biPlanes=1;
		Info.bmiHeader.biBitCount=32;
		Info.bmiHeader.biCompression=BI_RGB;

		void *pBits=NULL;
		HBITMAP hBitmap=CreateDIBSection(NULL,&Info,DIB_RGB_COLORS,&pBits,NULL,0);

		if (!hBitmap)
			return E_OUTOFMEMORY;

		hr=pConverter->CopyPixels(NULL,uWidth*4,uWidth*4*uHeight,static_cast<BYTE *>(pBits));

		if (FAILED(hr))
		{
			DeleteObject(hBitmap);
			return hr;
		}

		*phBitmap=hBitmap;

		return S_OK;
	}

	class CAndroidProvider : public IStorageProvider
	{
	public:

		HRESULT __stdcall QueryInterface(REFIID riid,void **ppv) override
		{
			if (!ppv)
				return E_POINTER;

			if (riid==IID_IUnknown)
			{
				*ppv=static_cast<IStorageProvider *>(this);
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
				delete this;

			return lRefCount;
		}

		LPCWSTR GetId() override
		{
			return L"android";
		}

		DWORD GetProviderFlags() override
		{
			return PROVIDER_SINGLE_STREAM;
		}

		/* Accepts a path as it is kept, and as it is shown (with the name of the phone). */
		HRESULT Parse(LPCWSTR pszInput,IStringSink *pSink) override
		{
			if (!pszInput || !pSink)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strInput=pszInput;
				size_t uFirst=strInput.find_first_not_of(L" \t\"");

				if (uFirst==std::wstring::npos)
				{
					pSink->OnString(L"");
					return S_OK;
				}

				strInput=strInput.substr(uFirst,strInput.find_last_not_of(L" \t\"")-uFirst+1);
				std::replace(strInput.begin(),strInput.end(),L'/',L'\\');

				while (!strInput.empty() && strInput.back()==L'\\')
					strInput.pop_back();

				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(strInput,&strDevice,&strRest);

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (hr==NotFound())
					hr=FindDevice(strDevice,&Device,true);

				if (FAILED(hr))
					return hr;

				/* Each part is looked up in turn, which also gives it the case that the phone uses. */
				std::wstring strFound;

				for (size_t uStart=0; uStart<strRest.size(); )
				{
					size_t uEnd=(std::min)(strRest.find(L'\\',uStart),strRest.size());

					if (uEnd==uStart)
						return E_INVALIDARG;

					Object_t Object;
					hr=Device.pDevice->Find(JoinPath(strFound,strRest.substr(uStart,uEnd-uStart)),&Object);

					if (FAILED(hr))
						return hr;

					strFound=JoinPath(strFound,Object.strName);
					uStart=uEnd+1;
				}

				pSink->OnString((strFound.empty() ? Device.strId : JoinPath(Device.strId,strFound)).c_str());

				return S_OK;
			});
		}

		HRESULT GetDisplayPath(LPCWSTR pszPath,IStringSink *pSink) override
		{
			if (!pszPath || !pSink)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strPath=pszPath;

				if (strPath.empty())
				{
					pSink->OnString(L"");
					return S_OK;
				}

				size_t uSeparator=strPath.find(L'\\');
				Listed_t Device;
				HRESULT hr=FindDevice(strPath.substr(0,uSeparator),&Device);

				if (FAILED(hr))
					return hr;

				std::wstring strShown=Device.strName;

				if (uSeparator!=std::wstring::npos)
					strShown+=strPath.substr(uSeparator);

				pSink->OnString(strShown.c_str());

				return S_OK;
			});
		}

		HRESULT GetItemInfo(LPCWSTR pszPath,IItemSink *pSink) override
		{
			if (!pszPath || !pSink)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszPath,&strDevice,&strRest);

				if (strDevice.empty())
				{
					SendDevice(L"",pSink);
					return S_OK;
				}

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				if (strRest.empty())
				{
					SendDevice(Device.strId,pSink);
					return S_OK;
				}

				Object_t Object;
				hr=Device.pDevice->Find(strRest,&Object);

				if (FAILED(hr))
					return hr;

				SendObject(Object,pSink);

				return S_OK;
			});
		}

		HRESULT Enumerate(LPCWSTR pszFolder,IItemSink *pSink,ICancel *pCancel) override
		{
			if (!pszFolder || !pSink)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszFolder,&strDevice,&strRest);

				if (strDevice.empty())
				{
					std::vector<Listed_t> Devices;
					HRESULT hr=Refresh(&Devices);

					if (FAILED(hr))
						return hr;

					for (const Listed_t &Device : Devices)
					{
						if (pCancel && pCancel->IsCancelled())
							return HRESULT_FROM_WIN32(ERROR_CANCELLED);

						SendDevice(Device.strId,pSink);
					}

					return S_OK;
				}

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				return Device.pDevice->List(strRest,pCancel,[pSink](const Object_t &Object) { SendObject(Object,pSink); });
			});
		}

		HRESULT CreateFolder(LPCWSTR pszParent,LPCWSTR pszName) override
		{
			if (!pszParent || !pszName || !IsValidName(pszName))
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszParent,&strDevice,&strRest);

				/* Only inside a storage. */
				if (strRest.empty())
					return E_ACCESSDENIED;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (SUCCEEDED(hr))
					hr=Device.pDevice->CreateFolder(strRest,pszName);

				if (SUCCEEDED(hr))
					Raise(CHANGE_CREATED,JoinPath(pszParent,pszName));

				return hr;
			});
		}

		HRESULT Rename(LPCWSTR pszPath,LPCWSTR pszNewName) override
		{
			if (!pszPath || !pszNewName || !IsValidName(pszNewName))
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszPath,&strDevice,&strRest);

				/* Neither a phone nor a storage. */
				if (strRest.find(L'\\')==std::wstring::npos)
					return E_ACCESSDENIED;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (SUCCEEDED(hr))
					hr=Device.pDevice->Rename(strRest,pszNewName);

				if (SUCCEEDED(hr))
					Raise(CHANGE_RENAMED,pszPath,JoinPath(ParentPath(pszPath),pszNewName));

				return hr;
			});
		}

		/* A phone has no Recycle Bin, so a delete is always for good. */
		HRESULT Delete(LPCWSTR pszPath,DWORD,ICancel *pCancel) override
		{
			if (!pszPath)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszPath,&strDevice,&strRest);

				/* Neither a phone nor a storage. */
				if (strRest.find(L'\\')==std::wstring::npos)
					return E_ACCESSDENIED;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				bool bChanged=false;
				hr=DeleteTree(*Device.pDevice,strRest,pCancel,&bChanged);

				if (SUCCEEDED(hr))
					Raise(CHANGE_DELETED,pszPath);
				else if (bChanged)
					Raise(CHANGE_MODIFIED,pszPath); // Part of the folder is gone

				return hr;
			});
		}
		HRESULT CopyWithin(LPCWSTR pszPath,LPCWSTR pszFolder) override
		{
			return TransferWithin(pszPath,pszFolder,false);
		}

		HRESULT MoveWithin(LPCWSTR pszPath,LPCWSTR pszFolder) override
		{
			return TransferWithin(pszPath,pszFolder,true);
		}

		/* The size must be known: the phone is told it before the content. */
		HRESULT Create(LPCWSTR pszFolder,const ItemInfo_t &Item,IStream **ppStream) override
		{
			if (!ppStream)
				return E_INVALIDARG;

			*ppStream=NULL;

			if (!pszFolder || !Item.pszName || !IsValidName(Item.pszName) || !Item.bSizeKnown || (Item.dwFlags & ITEM_FOLDER))
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszFolder,&strDevice,&strRest);

				/* Only inside a storage. */
				if (strRest.empty())
					return E_ACCESSDENIED;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				/* The stream may outlive the caller's reference to the provider. */
				ComPtr<IStorageProvider> pSelf(this);
				std::wstring strPath=JoinPath(pszFolder,Item.pszName);

				return Device.pDevice->CreateFile(strRest,Item.pszName,Item,
					[this,pSelf,strPath] { Raise(CHANGE_CREATED,strPath); },ppStream);
			});
		}

		HRESULT OpenRead(LPCWSTR pszPath,IStream **ppStream) override
		{
			if (!pszPath || !ppStream)
				return E_INVALIDARG;

			*ppStream=NULL;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszPath,&strDevice,&strRest);

				if (strRest.empty())
					return E_ACCESSDENIED;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				return Device.pDevice->OpenRead(strRest,ppStream);
			});
		}

		HRESULT GetSpace(LPCWSTR pszPath,Space_t *pSpace) override
		{
			if (!pszPath || !pSpace)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszPath,&strDevice,&strRest);

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				return Device.pDevice->GetSpace(strRest,pSpace);
			});
		}

		/* The caller must have initialised COM, which is used to decode the picture. */
		HRESULT GetThumbnail(LPCWSTR pszPath,UINT uSize,HBITMAP *phBitmap) override
		{
			if (!pszPath || !phBitmap || uSize==0)
				return E_INVALIDARG;

			*phBitmap=NULL;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				SplitPath(pszPath,&strDevice,&strRest);

				if (strRest.empty())
					return E_NOTIMPL;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (FAILED(hr))
					return hr;

				std::vector<BYTE> Data;
				hr=Device.pDevice->ReadThumbnail(strRest,&Data);

				if (FAILED(hr))
					return hr;

				return DecodeImage(Data,uSize,phBitmap);
			});
		}

		/* Reports phones that are plugged in or pulled out, as items of the root that are created or deleted, and the changes
		made through this provider (not those made on the phone). The sink is called on a thread of the driver or of the caller,
		and must not release the provider from there. */
		HRESULT Watch(IChangeSink *pSink) override
		{
			if (!pSink)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::lock_guard<std::recursive_mutex> Lock(m_SinkMutex);

				if (!m_bWatching)
				{
					/* Held until the phones that are there now are noted, so that the watcher waits. */
					std::lock_guard<std::mutex> ReportLock(m_ReportMutex);
					HRESULT hr=m_Watcher.Start([this](const std::vector<DeviceChange_t> &Changes) { OnDevicesChanged(Changes); });

					if (FAILED(hr))
						return hr;

					m_bWatching=true;

					std::vector<Listed_t> Devices;

					if (SUCCEEDED(Refresh(&Devices)))
					{
						for (const Listed_t &Device : Devices)
							m_Reported.insert(Device.strId);
					}
				}

				m_Sinks.push_back(pSink);

				return S_OK;
			});
		}

		/* The sink is not called again once this returns. */
		HRESULT Unwatch(IChangeSink *pSink) override
		{
			return Guard([&]() -> HRESULT
			{
				std::lock_guard<std::recursive_mutex> Lock(m_SinkMutex);
				m_Sinks.erase(std::remove(m_Sinks.begin(),m_Sinks.end(),pSink),m_Sinks.end());

				return S_OK;
			});
		}

	private:

		HRESULT TransferWithin(LPCWSTR pszPath,LPCWSTR pszFolder,bool bMove)
		{
			if (!pszPath || !pszFolder)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strDevice;
				std::wstring strRest;
				std::wstring strFolderDevice;
				std::wstring strFolderRest;
				SplitPath(pszPath,&strDevice,&strRest);
				SplitPath(pszFolder,&strFolderDevice,&strFolderRest);

				/* Neither a phone nor a storage is moved, and items only go inside a storage. */
				if (strRest.find(L'\\')==std::wstring::npos || strFolderRest.empty())
					return E_ACCESSDENIED;

				if (!NamesEqual(strDevice,strFolderDevice))
					return E_NOTIMPL;

				Listed_t Device;
				HRESULT hr=FindDevice(strDevice,&Device);

				if (SUCCEEDED(hr))
					hr=Device.pDevice->Transfer(strRest,strFolderRest,bMove);

				if (SUCCEEDED(hr))
				{
					std::wstring strNewPath=JoinPath(pszFolder,NameFromPath(pszPath));

					if (bMove)
						Raise(CHANGE_RENAMED,pszPath,strNewPath);
					else
						Raise(CHANGE_CREATED,strNewPath);
				}

				return hr;
			});
		}

		/* Deletes the contents of a folder one item at a time, so that it can be cancelled, and then the folder. */
		HRESULT DeleteTree(CDevice &Device,const std::wstring &strPath,ICancel *pCancel,bool *pbChanged)
		{
			if (pCancel && pCancel->IsCancelled())
				return HRESULT_FROM_WIN32(ERROR_CANCELLED);

			Object_t Object;
			HRESULT hr=Device.Find(strPath,&Object);

			if (FAILED(hr))
				return hr;

			if (Object.bFolder)
			{
				std::vector<std::wstring> Names;
				hr=Device.List(strPath,pCancel,[&Names](const Object_t &Child) { Names.push_back(Child.strName); });

				if (FAILED(hr))
					return hr;

				for (const std::wstring &strName : Names)
				{
					hr=DeleteTree(Device,JoinPath(strPath,strName),pCancel,pbChanged);

					if (FAILED(hr))
						return hr;
				}
			}

			hr=Device.DeleteItem(strPath);

			if (SUCCEEDED(hr))
				*pbChanged=true;

			return hr;
		}

		void Raise(ChangeType_t Type,const std::wstring &strPath,const std::wstring &strNewPath=std::wstring())
		{
			std::lock_guard<std::recursive_mutex> Lock(m_SinkMutex);

			/* A copy, since a sink may stop watching. */
			std::vector<IChangeSink *> Sinks=m_Sinks;

			for (IChangeSink *pSink : Sinks)
				pSink->OnChange(GetId(),Type,strPath.c_str(),Type==CHANGE_RENAMED ? strNewPath.c_str() : NULL);
		}

		/* Finds the phones that are connected now. Phones that were open already stay open. */
		HRESULT Refresh(std::vector<Listed_t> *pDevices)
		{
			std::lock_guard<std::mutex> Lock(m_Mutex);

			std::vector<std::wstring> PnpIds;
			HRESULT hr=m_ManagerWorker.Run([&PnpIds] { return GetPnpIds(&PnpIds); });

			if (FAILED(hr))
				return hr;

			std::map<std::wstring,std::shared_ptr<CDevice>,NameLess_t> Open;
			NameSet_t Ignored;

			for (const std::wstring &strPnpId : PnpIds)
			{
				/* Windows can still list a phone for a moment after it was pulled out. */
				if (m_Gone.count(strPnpId))
					continue;

				auto Existing=m_Open.find(strPnpId);

				if (Existing!=m_Open.end())
				{
					Open.insert(*Existing);
				}
				else if (m_Ignored.count(strPnpId))
				{
					Ignored.insert(strPnpId);
				}
				else
				{
					std::shared_ptr<CDevice> pDevice;
					HRESULT hrOpen=CDevice::Open(strPnpId,&pDevice);

					/* A device that cannot be opened is left out, and tried again the next time. */
					if (hrOpen==S_OK)
						Open.insert({strPnpId,pDevice});
					else if (hrOpen==S_FALSE)
						Ignored.insert(strPnpId);
				}
			}

			m_Open.swap(Open);
			m_Ignored.swap(Ignored);

			/* Cheap phones can share a serial number. */
			NameSet_t TakenIds;
			NameSet_t TakenNames;
			m_Listed.clear();

			for (const auto &Device : m_Open)
			{
				std::wstring strId=MakeUniqueName(Device.second->GetSerialId(),&TakenIds);
				std::wstring strName=MakeUniqueName(Device.second->GetName(),&TakenNames);
				m_Listed.push_back({strId,strName,Device.second});
			}

			if (pDevices)
				*pDevices=m_Listed;

			return S_OK;
		}

		/* Looks for a phone among those found before, and then among those connected now. */
		HRESULT FindDevice(const std::wstring &strId,Listed_t *pFound,bool bByName=false)
		{
			for (int i=0; i<2; i++)
			{
				{
					std::lock_guard<std::mutex> Lock(m_Mutex);

					for (const Listed_t &Device : m_Listed)
					{
						if (NamesEqual(bByName ? Device.strName : Device.strId,strId))
						{
							*pFound=Device;
							return S_OK;
						}
					}
				}

				if (i==0)
				{
					HRESULT hr=Refresh(NULL);

					if (FAILED(hr))
						return hr;
				}
			}

			return NotFound();
		}

		/* Called by the watcher, on its thread. */
		void OnDevicesChanged(const std::vector<DeviceChange_t> &Changes)
		{
			std::vector<std::pair<ChangeType_t,std::wstring>> Events;

			{
				std::lock_guard<std::mutex> ReportLock(m_ReportMutex);

				for (const DeviceChange_t &Change : Changes)
				{
					if (Change.bArrival)
					{
						std::lock_guard<std::mutex> Lock(m_Mutex);
						m_Gone.erase(Change.strPnpId);
						m_Ignored.erase(Change.strPnpId);
						continue;
					}

					std::shared_ptr<CDevice> pDevice;
					std::wstring strId;
					Forget(Change.strPnpId,&pDevice,&strId);

					if (pDevice)
					{
						/* Stops whatever is being read from it. */
						pDevice->Disconnect();

						/* Reported here, so that a phone that is back already is reported as gone first. */
						if (m_Reported.erase(strId))
							Events.push_back({CHANGE_DELETED,strId});
					}
				}

				std::vector<Listed_t> Devices;

				if (SUCCEEDED(Refresh(&Devices)))
				{
					NameSet_t Current;

					for (const Listed_t &Device : Devices)
						Current.insert(Device.strId);

					for (const std::wstring &strId : m_Reported)
					{
						if (!Current.count(strId))
							Events.push_back({CHANGE_DELETED,strId});
					}

					for (const std::wstring &strId : Current)
					{
						if (!m_Reported.count(strId))
							Events.push_back({CHANGE_CREATED,strId});
					}

					m_Reported.swap(Current);
				}
			}

			std::lock_guard<std::recursive_mutex> Lock(m_SinkMutex);

			/* A copy, since a sink may stop watching. */
			std::vector<IChangeSink *> Sinks=m_Sinks;

			for (const auto &Event : Events)
			{
				for (IChangeSink *pSink : Sinks)
					pSink->OnChange(GetId(),Event.first,Event.second.c_str(),NULL);
			}
		}

		/* Takes a phone that was pulled out from the lists. */
		void Forget(const std::wstring &strPnpId,std::shared_ptr<CDevice> *ppDevice,std::wstring *pstrId)
		{
			std::lock_guard<std::mutex> Lock(m_Mutex);

			m_Gone.insert(strPnpId);
			auto itr=m_Open.find(strPnpId);

			if (itr==m_Open.end())
				return;

			*ppDevice=itr->second;
			m_Open.erase(itr);

			for (auto Listed=m_Listed.begin(); Listed!=m_Listed.end(); ++Listed)
			{
				if (Listed->pDevice==*ppDevice)
				{
					*pstrId=Listed->strId;
					m_Listed.erase(Listed);
					break;
				}
			}
		}

		static HRESULT GetPnpIds(std::vector<std::wstring> *pPnpIds)
		{
			ComPtr<IPortableDeviceManager> pManager;
			HRESULT hr=CoCreateInstance(CLSID_PortableDeviceManager,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pManager));

			if (FAILED(hr))
				return hr;

			pManager->RefreshDeviceList();

			DWORD dwCount=0;
			hr=pManager->GetDevices(NULL,&dwCount);

			if (FAILED(hr) || dwCount==0)
				return hr;

			std::vector<LPWSTR> Ids(dwCount,NULL);
			hr=pManager->GetDevices(Ids.data(),&dwCount);

			for (LPWSTR pszId : Ids)
			{
				if (pszId)
				{
					if (SUCCEEDED(hr))
						pPnpIds->push_back(pszId);

					CoTaskMemFree(pszId);
				}
			}

			return hr;
		}

		LONG		m_lRefCount=1;
		CWorker		m_ManagerWorker;

		/* Guards the members below. */
		std::mutex	m_Mutex;
		std::map<std::wstring,std::shared_ptr<CDevice>,NameLess_t>	m_Open;		// By PnP ID
		NameSet_t										m_Ignored;	// Portable devices that are not phones
		NameSet_t										m_Gone;		// Pulled out, and not plugged in since
		std::vector<Listed_t>							m_Listed;

		/* Guards the two members below. Recursive, so that a sink can stop watching from inside OnChange(). */
		std::recursive_mutex			m_SinkMutex;
		std::vector<IChangeSink *>		m_Sinks;
		bool							m_bWatching=false;

		/* Guards the member below. Taken before m_Mutex. */
		std::mutex						m_ReportMutex;
		NameSet_t						m_Reported;	// The IDs of the phones that the sinks know of

		/* Last, so that its thread has stopped before the rest goes. */
		CDeviceWatcher					m_Watcher;
	};
}

/* The function that the application loads the driver through. It is exported by the .def file, since __stdcall changes the name
on Win32. The provider must be released before the DLL is unloaded. */
extern "C" HRESULT __stdcall CreateStorageProvider(UINT uInterfaceVersion,IStorageProvider **ppProvider)
{
	if (!ppProvider)
		return E_POINTER;

	*ppProvider=NULL;

	if (uInterfaceVersion!=INTERFACE_VERSION)
		return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);

	return Guard([ppProvider]() -> HRESULT
	{
		*ppProvider=new CAndroidProvider();
		return S_OK;
	});
}
