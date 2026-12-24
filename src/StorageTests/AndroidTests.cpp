#include "stdafx.h"
#include <cstdio>
#include <string>
#include <vector>
#include "Check.h"
#include "../Storage/Storage.h"

using namespace NStorage;

namespace
{
	class CNames : public IItemSink
	{
	public:

		std::vector<std::wstring> Names;

		void OnItem(const ItemInfo_t &Item) override
		{
			Names.push_back(Item.pszName);
		}
	};

	class CString : public IStringSink
	{
	public:

		std::wstring str;

		void OnString(LPCWSTR pszString) override
		{
			str=pszString;
		}
	};

	/* The driver is built next to the application, which is beside the folder of the tests. */
	std::wstring GetDriverPath()
	{
		WCHAR szPath[MAX_PATH];
		GetModuleFileNameW(NULL,szPath,ARRAYSIZE(szPath));

		std::wstring strPath=szPath;
		strPath.erase(strPath.find_last_of(L'\\'));
		strPath.erase(strPath.find_last_of(L'\\'));

		return strPath+L"\\bin\\ppDriverAndroid.dll";
	}

	void ListPhones(IStorageProvider *pProvider)
	{
		CNames Devices;
		CHECK(pProvider->Enumerate(L"",&Devices,nullptr)==S_OK);

		wprintf(L"%zu phone(s) found\n",Devices.Names.size());

		for (const std::wstring &strId : Devices.Names)
		{
			CString Name;
			CHECK(pProvider->GetDisplayPath(strId.c_str(),&Name)==S_OK);
			wprintf(L"%s (ID %s)\n",Name.str.c_str(),strId.c_str());

			CNames Storages;
			HRESULT hr=pProvider->Enumerate(strId.c_str(),&Storages,nullptr);
			CHECK(hr==S_OK);

			if (Storages.Names.empty())
				wprintf(L"  no storages (is the phone unlocked and set to file transfer?)\n");

			for (const std::wstring &strStorage : Storages.Names)
				wprintf(L"  %s\n",strStorage.c_str());
		}
	}
}

/* Loads the Android driver and lists what is connected. It needs no phone to pass, but only shows something with one. */
void RunAndroidTests()
{
	HMODULE hDriver=LoadLibraryW(GetDriverPath().c_str());
	CHECK(hDriver!=NULL);

	if (!hDriver)
		return;

	auto pfnCreate=reinterpret_cast<CreateStorageProviderFn>(GetProcAddress(hDriver,"CreateStorageProvider"));
	CHECK(pfnCreate!=nullptr);

	if (pfnCreate)
	{
		IStorageProvider *pProvider=nullptr;
		CHECK(FAILED(pfnCreate(INTERFACE_VERSION-1,&pProvider)) && !pProvider);
		CHECK(pfnCreate(INTERFACE_VERSION,&pProvider)==S_OK && pProvider);

		if (pProvider)
		{
			CHECK(std::wstring(pProvider->GetId())==L"android");

			CNames None;
			CHECK(pProvider->Enumerate(L"no such phone",&None,nullptr)==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
			CHECK(pProvider->Delete(L"a\\b",0,nullptr)==E_ACCESSDENIED);

			ListPhones(pProvider);
			CHECK(pProvider->Release()==0);
		}
	}

	FreeLibrary(hDriver);
}
