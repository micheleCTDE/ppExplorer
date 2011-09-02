/******************************************************************
 *
 * Project: Helper
 * File: RegistrySettings.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Provides various registry functionality.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include <list>
#include <string>
#include "RegistrySettings.h"
#include "Macros.h"


LONG NRegistrySettings::SaveDwordToRegistry(HKEY hKey,const TCHAR *szKey,DWORD dwValue)
{
	return RegSetValueEx(hKey,szKey,0,REG_DWORD,reinterpret_cast<const BYTE *>(&dwValue),sizeof(dwValue));
}

LONG NRegistrySettings::ReadDwordFromRegistry(HKEY hKey,const TCHAR *szKey,DWORD *pReturnValue)
{
	DWORD dwSize = sizeof(DWORD);

	return RegQueryValueEx(hKey,szKey,0,0,reinterpret_cast<LPBYTE>(pReturnValue),&dwSize);
}

LONG NRegistrySettings::SaveStringToRegistry(HKEY hKey,const TCHAR *szKey,const TCHAR *szValue)
{
	return RegSetValueEx(hKey,szKey,0,REG_SZ,reinterpret_cast<const BYTE *>(szValue),
		lstrlen(szValue) * sizeof(TCHAR));
}

LONG NRegistrySettings::ReadStringFromRegistry(HKEY hKey,const TCHAR *szKey,TCHAR *szOutput,DWORD BufferSize)
{
	LONG	lRes;
	DWORD	dwType;
	DWORD	dwBufSize;

	dwBufSize = BufferSize-2;

	lRes = RegQueryValueEx(hKey,szKey,0,&dwType,reinterpret_cast<LPBYTE>(szOutput),&dwBufSize);

	/* The returned buffer size includes any terminating
	NULL bytes (if the string was stored with a NULL byte).
	Therefore, if the string was stored with a NULL byte,
	the returned character String[dwBufSize - 1] will be
	a NULL byte; if a string was not stored with a NULL byte,
	the size (and string) will not include any NULL bytes,
	and a NULL byte must be placed at String[dwBufSize],
	providing that buffer size is smaller than the size
	of the incoming buffer. */
	if(dwBufSize == 0 || dwType != REG_SZ || dwBufSize>(BufferSize-2))
	{
		szOutput[0] = '\0';
		szOutput[1] = '\0';  // Double null-terminated in case we are reading unicode strings
	}

	return lRes;
}

LONG NRegistrySettings::ReadStringFromRegistry(HKEY hKey,std::wstring strKey,std::wstring &strOutput)
{
	TCHAR szTemp[MAX_PATH*2*2];
	LONG lRes = NRegistrySettings::ReadStringFromRegistry(hKey,strKey.c_str(),szTemp,SIZEOF_ARRAY(szTemp));

	if(lRes == ERROR_SUCCESS)
	{
		strOutput = szTemp;
	}

	return lRes;
}

/* Saves a set of strings to the registry. Returns something other
than ERROR_SUCCESS on failure. If this function does fail, any values
that have been written will not be deleted (i.e. this function is
not transactional). */
LONG NRegistrySettings::SaveStringListToRegistry(HKEY hKey,const TCHAR *szKeyName,
			const TCHAR *szEntryName, const std::list<std::wstring> &strList)
{
	RegDeleteKey(hKey,szKeyName);  // Delete old entries

	HKEY hTempKey;
	LONG lRes = RegCreateKeyEx(hKey,szKeyName,
		0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hTempKey,NULL);

	if(lRes == ERROR_SUCCESS)
	{
		TCHAR szItemKey[128];
		int i = 0;

		for each(auto str in strList)
		{
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%s%03d"),szEntryName,i++);
			lRes = SaveStringToRegistry(hTempKey,szItemKey,str.c_str());

			if(lRes != ERROR_SUCCESS)
				break;
		}

		RegCloseKey(hTempKey);
	}

	return lRes;
}

LONG NRegistrySettings::ReadStringListFromRegistry(HKEY hKey,const TCHAR *szKeyName,
			const TCHAR *szEntryName, std::list<std::wstring> &strList)
{
	HKEY hTempKey;
	LONG lRes = RegCreateKeyEx(hKey,szKeyName,
		0,NULL,REG_OPTION_NON_VOLATILE,KEY_READ,NULL,&hTempKey,NULL);

	if(lRes == ERROR_SUCCESS)
	{
		TCHAR szItemKey[128];
		TCHAR szTemp[MAX_PATH*2*2];
		int i = 0;

		lRes = ERROR_SUCCESS;

		while(lRes == ERROR_SUCCESS)
		{
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%s%03d"),szEntryName,i++);
			lRes = ReadStringFromRegistry(hTempKey,szItemKey,szTemp,SIZEOF_ARRAY(szTemp));

			if(lRes != ERROR_SUCCESS)
				break;

			strList.push_back(szTemp);
		}

		RegCloseKey(hTempKey);
	}

	return lRes;
}