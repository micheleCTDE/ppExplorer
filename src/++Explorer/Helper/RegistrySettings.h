#ifndef REGISTRYSETTINGS_INCLUDED
#define REGISTRYSETTINGS_INCLUDED

#include <tchar.h>

namespace NRegistrySettings
{
	LONG	SaveDwordToRegistry(HKEY hKey,const TCHAR *szKey,DWORD dwValue);
	LONG	ReadDwordFromRegistry(HKEY hKey,const TCHAR *szKey,DWORD *pReturnValue);
	LONG	SaveStringToRegistry(HKEY hKey,const TCHAR *szKey,const TCHAR *szValue);
	LONG	ReadStringFromRegistry(HKEY hKey,const TCHAR *szKey,TCHAR *szOutput,DWORD BufferSize);
	LONG	ReadStringFromRegistry(HKEY hKey,std::wstring strKey,std::wstring &strOutput);
}

#endif