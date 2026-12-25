#include "stdafx.h"
#include "Driver.h"

using namespace NStorage;

CDriver::~CDriver()
{
	Unload();
}

HRESULT CDriver::Load(const std::wstring &strPath,UINT uInterfaceVersion)
{
	if (m_hModule)
		return E_UNEXPECTED;

	/* The DLLs that the driver needs are looked for beside it. */
	HMODULE hModule=LoadLibraryExW(strPath.c_str(),NULL,LOAD_WITH_ALTERED_SEARCH_PATH);

	if (!hModule)
		return HRESULT_FROM_WIN32(GetLastError());

	auto pfnCreate=reinterpret_cast<CreateStorageProviderFn>(GetProcAddress(hModule,"CreateStorageProvider"));
	IStorageProvider *pProvider=nullptr;
	HRESULT hr=pfnCreate ? pfnCreate(uInterfaceVersion,&pProvider) : HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);

	if (FAILED(hr))
	{
		FreeLibrary(hModule);
		return hr;
	}

	m_hModule=hModule;
	m_pProvider=pProvider;

	return S_OK;
}

void CDriver::Unload()
{
	if (m_pProvider)
	{
		m_pProvider->Release();
		m_pProvider=nullptr;
	}

	if (m_hModule)
	{
		FreeLibrary(m_hModule);
		m_hModule=NULL;
	}
}
