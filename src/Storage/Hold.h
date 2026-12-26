#ifndef STORAGEHOLD_INCLUDED
#define STORAGEHOLD_INCLUDED

#include <memory>
#include "Storage.h"

namespace NStorage
{
	/* A reference to a provider for a thread that may still be using it when the driver is unloaded (when the program is closed).
	It holds on to both the provider and its DLL. */
	inline std::shared_ptr<IStorageProvider> HoldProvider(IStorageProvider *pProvider)
	{
		HMODULE hModule=NULL;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,*reinterpret_cast<LPCWSTR *>(pProvider),&hModule);
		pProvider->AddRef();

		return std::shared_ptr<IStorageProvider>(pProvider,[hModule](IStorageProvider *pHeld)
		{
			pHeld->Release();

			if (hModule)
				FreeLibrary(hModule);
		});
	}
}

#endif
