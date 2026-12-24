#include "stdafx.h"
#include <new>
#include "Device.h"
#include "../Storage/Paths.h"
#include "../Storage/Storage.h"

using namespace NStorage;
using Microsoft::WRL::ComPtr;

/* The provider for Android phones, through Windows Portable Devices (MTP). A path is "ID\Storage\folder\file", where ID is the
serial number of the phone; GetDisplayPath() puts the name of the phone in its place.

So far it only lists the phones and their storages. */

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

	void SendFolder(const std::wstring &strName,IItemSink *pSink)
	{
		ItemInfo_t Info={};
		Info.pszName=strName.c_str();
		Info.dwFlags=ITEM_FOLDER;
		pSink->OnItem(Info);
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

		HRESULT Parse(LPCWSTR,IStringSink *) override
		{
			return E_NOTIMPL;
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

		HRESULT GetItemInfo(LPCWSTR,IItemSink *) override
		{
			return E_NOTIMPL;
		}

		HRESULT Enumerate(LPCWSTR pszFolder,IItemSink *pSink,ICancel *pCancel) override
		{
			if (!pszFolder || !pSink)
				return E_INVALIDARG;

			return Guard([&]() -> HRESULT
			{
				std::wstring strFolder=pszFolder;
				std::vector<std::wstring> Names;

				if (strFolder.empty())
				{
					std::vector<Listed_t> Devices;
					HRESULT hr=Refresh(&Devices);

					if (FAILED(hr))
						return hr;

					for (const Listed_t &Device : Devices)
						Names.push_back(Device.strId);
				}
				else if (strFolder.find(L'\\')==std::wstring::npos)
				{
					Listed_t Device;
					HRESULT hr=FindDevice(strFolder,&Device);

					if (FAILED(hr))
						return hr;

					std::vector<Storage_t> Storages;
					hr=Device.pDevice->GetStorages(&Storages);

					if (FAILED(hr))
						return hr;

					for (const Storage_t &Storage : Storages)
						Names.push_back(Storage.strName);
				}
				else
				{
					return E_NOTIMPL;
				}

				/* The sink is called here, on the thread of the caller, rather than on a worker thread. */
				for (const std::wstring &strName : Names)
				{
					if (pCancel && pCancel->IsCancelled())
						return HRESULT_FROM_WIN32(ERROR_CANCELLED);

					SendFolder(strName,pSink);
				}

				return S_OK;
			});
		}

		/* The phone is read only so far. */
		HRESULT CreateFolder(LPCWSTR,LPCWSTR) override { return E_ACCESSDENIED; }
		HRESULT Rename(LPCWSTR,LPCWSTR) override { return E_ACCESSDENIED; }
		HRESULT Delete(LPCWSTR,DWORD,ICancel *) override { return E_ACCESSDENIED; }
		HRESULT CopyWithin(LPCWSTR,LPCWSTR) override { return E_ACCESSDENIED; }
		HRESULT MoveWithin(LPCWSTR,LPCWSTR) override { return E_ACCESSDENIED; }

		HRESULT Create(LPCWSTR,const ItemInfo_t &,IStream **ppStream) override
		{
			if (ppStream)
				*ppStream=NULL;

			return E_ACCESSDENIED;
		}

		HRESULT OpenRead(LPCWSTR,IStream **ppStream) override
		{
			if (ppStream)
				*ppStream=NULL;

			return E_NOTIMPL;
		}

		HRESULT GetSpace(LPCWSTR,Space_t *) override
		{
			return E_NOTIMPL;
		}

		HRESULT GetThumbnail(LPCWSTR,UINT,HBITMAP *phBitmap) override
		{
			if (phBitmap)
				*phBitmap=NULL;

			return E_NOTIMPL;
		}

		HRESULT Watch(IChangeSink *) override { return E_NOTIMPL; }
		HRESULT Unwatch(IChangeSink *) override { return E_NOTIMPL; }

	private:

		/* Finds the phones that are connected now. Phones that were open already stay open. */
		HRESULT Refresh(std::vector<Listed_t> *pDevices)
		{
			std::lock_guard<std::mutex> Lock(m_Mutex);

			std::vector<std::wstring> PnpIds;
			HRESULT hr=m_ManagerWorker.Run([&PnpIds] { return GetPnpIds(&PnpIds); });

			if (FAILED(hr))
				return hr;

			std::map<std::wstring,std::shared_ptr<CDevice>> Open;
			std::set<std::wstring> Ignored;

			for (const std::wstring &strPnpId : PnpIds)
			{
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
			std::vector<std::wstring> TakenIds;
			std::vector<std::wstring> TakenNames;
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
		HRESULT FindDevice(const std::wstring &strId,Listed_t *pFound)
		{
			for (int i=0; i<2; i++)
			{
				{
					std::lock_guard<std::mutex> Lock(m_Mutex);

					for (const Listed_t &Device : m_Listed)
					{
						if (NamesEqual(Device.strId,strId))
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
		std::map<std::wstring,std::shared_ptr<CDevice>>	m_Open;		// By PnP ID
		std::set<std::wstring>							m_Ignored;	// Portable devices that are not phones
		std::vector<Listed_t>							m_Listed;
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
