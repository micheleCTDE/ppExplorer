#include "stdafx.h"
#include <list>
#include <string>
#include "RegistrySettings.h"
#include "Macros.h"


LONG NRegistrySettings::ReadString(HKEY hKey,const TCHAR *szKey,TCHAR *szOutput,DWORD BufferSize)
{
	DWORD	dwType;
	DWORD dwBufSize=BufferSize-2;
	LONG lRes=RegQueryValueEx(hKey,szKey,0,&dwType,(LPBYTE)(szOutput),&dwBufSize);

	/* The returned buffer size includes any terminating NULL bytes (if the string was stored with a NULL byte).
	Therefore, if the string was stored with a NULL byte, the returned character String[dwBufSize - 1] will be
	a NULL byte; if a string was not stored with a NULL byte, the size (and string) will not include any NULL bytes,
	and a NULL byte must be placed at String[dwBufSize], providing that buffer size is smaller than the size
	of the incoming buffer. */
	if (dwBufSize==0 || dwType!=REG_SZ || dwBufSize>(BufferSize-2))
	{
		szOutput[0] = '\0';
		szOutput[1] = '\0';  // Double null-terminated in case we are reading unicode strings
	}
	return lRes;
}

LONG NRegistrySettings::ReadString(HKEY hKey,std::wstring strKey,std::wstring &strOutput)
{
	TCHAR szTemp[MAX_PATH*2*2];
	LONG lRes=NRegistrySettings::ReadString(hKey,strKey.c_str(),szTemp,SIZEOF_ARRAY(szTemp));
	if (lRes==ERROR_SUCCESS)
		strOutput=szTemp;
	return lRes;
}

bool NRegistrySettings::ReadBool(HKEY hKey,const TCHAR *szKey)
{
	DWORD dwSize=sizeof(DWORD), pReturnValue;
	if (RegQueryValueEx(hKey,szKey,0,0,(LPBYTE)(&pReturnValue),&dwSize)==ERROR_SUCCESS)
		return (pReturnValue!=0);
	return false;
}
