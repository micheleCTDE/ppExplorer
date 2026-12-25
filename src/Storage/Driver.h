#ifndef STORAGEDRIVER_INCLUDED
#define STORAGEDRIVER_INCLUDED

#include <string>
#include "Storage.h"

namespace NStorage
{
	/* A driver DLL, and the provider that it made. */
	class CDriver
	{
	public:

		CDriver() = default;
		~CDriver();

		CDriver(const CDriver &) = delete;
		CDriver &operator=(const CDriver &) = delete;

		/* Fails, and leaves nothing loaded, if the DLL is missing, is not a driver, or was built for another version of the
		interface (ERROR_REVISION_MISMATCH). */
		HRESULT	Load(const std::wstring &strPath,UINT uInterfaceVersion=INTERFACE_VERSION);

		/* Releases the provider, which nothing else may hold by then, and the DLL. */
		void	Unload();

		/* NULL if no driver is loaded. */
		IStorageProvider	*GetProvider() const { return m_pProvider; }

	private:

		HMODULE				m_hModule=NULL;
		IStorageProvider	*m_pProvider=nullptr;
	};
}

#endif
