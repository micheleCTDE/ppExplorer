#include "stdafx.h"
#include "Device.h"
#include "../Storage/Paths.h"

using Microsoft::WRL::ComPtr;

namespace
{
	std::wstring GetString(IPortableDeviceValues *pValues,REFPROPERTYKEY Key)
	{
		LPWSTR pszValue=NULL;

		if (FAILED(pValues->GetStringValue(Key,&pszValue)) || !pszValue)
			return std::wstring();

		std::wstring strValue=pszValue;
		CoTaskMemFree(pszValue);

		return strValue;
	}

	/* Who is asking. The device is only asked for read access. */
	HRESULT CreateClientInfo(IPortableDeviceValues **ppClientInfo)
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
		pClientInfo->SetUnsignedIntegerValue(WPD_CLIENT_DESIRED_ACCESS,GENERIC_READ);

		*ppClientInfo=pClientInfo.Detach();

		return S_OK;
	}
}

std::wstring ToPathPart(const std::wstring &strName)
{
	std::wstring strPart=strName;
	std::replace(strPart.begin(),strPart.end(),L'\\',L'_');

	return strPart;
}

std::wstring MakeUniqueName(const std::wstring &strName,std::vector<std::wstring> *pTaken)
{
	std::wstring strUnique=strName;

	for (int i=2; std::any_of(pTaken->begin(),pTaken->end(),
		[&strUnique](const std::wstring &strTaken) { return NStorage::NamesEqual(strTaken,strUnique); }); i++)
	{
		strUnique=strName+L" ("+std::to_wstring(i)+L")";
	}

	pTaken->push_back(strUnique);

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

HRESULT CDevice::OpenOnWorker()
{
	ComPtr<IPortableDeviceValues> pClientInfo;
	HRESULT hr=CreateClientInfo(&pClientInfo);

	if (FAILED(hr))
		return hr;

	ComPtr<IPortableDevice> pDevice;
	hr=CoCreateInstance(CLSID_PortableDeviceFTM,NULL,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&pDevice));

	if (FAILED(hr))
		return hr;

	hr=pDevice->Open(m_strPnpId.c_str(),pClientInfo.Get());

	if (FAILED(hr))
		return hr;

	m_pDevice=pDevice;

	ComPtr<IPortableDeviceContent> pContent;
	ComPtr<IPortableDeviceProperties> pProperties;
	ComPtr<IPortableDeviceValues> pValues;
	hr=pDevice->Content(&pContent);

	if (SUCCEEDED(hr))
		hr=pContent->Properties(&pProperties);

	/* All the properties of the device itself are asked for. */
	if (SUCCEEDED(hr))
		hr=pProperties->GetValues(WPD_DEVICE_OBJECT_ID,NULL,&pValues);

	if (FAILED(hr))
		return hr;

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

HRESULT CDevice::GetStorages(std::vector<Storage_t> *pStorages)
{
	return m_Worker.Run([this,pStorages] { return GetStoragesOnWorker(pStorages); });
}

HRESULT CDevice::GetStoragesOnWorker(std::vector<Storage_t> *pStorages)
{
	ComPtr<IPortableDeviceContent> pContent;
	ComPtr<IPortableDeviceProperties> pProperties;
	ComPtr<IEnumPortableDeviceObjectIDs> pEnum;
	HRESULT hr=m_pDevice->Content(&pContent);

	if (SUCCEEDED(hr))
		hr=pContent->Properties(&pProperties);

	if (SUCCEEDED(hr))
		hr=pContent->EnumObjects(0,WPD_DEVICE_OBJECT_ID,NULL,&pEnum);

	if (FAILED(hr))
		return hr;

	std::vector<std::wstring> Taken;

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

		ComPtr<IPortableDeviceValues> pValues;

		if (FAILED(pProperties->GetValues(strObjectId.c_str(),NULL,&pValues)))
			continue;

		/* The device also has objects that are not storages (for its services, for example). */
		GUID Category;

		if (FAILED(pValues->GetGuidValue(WPD_FUNCTIONAL_OBJECT_CATEGORY,&Category)) ||
			!IsEqualGUID(Category,WPD_FUNCTIONAL_CATEGORY_STORAGE))
		{
			continue;
		}

		std::wstring strName=GetString(pValues.Get(),WPD_OBJECT_NAME);

		if (strName.empty())
			strName=L"Storage";

		pStorages->push_back({MakeUniqueName(ToPathPart(strName),&Taken),strObjectId});
	}

	return S_OK;
}
