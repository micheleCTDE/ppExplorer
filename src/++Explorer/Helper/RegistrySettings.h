#ifndef REGISTRYSETTINGS_INCLUDED
#define REGISTRYSETTINGS_INCLUDED

#include <tchar.h>

namespace NRegistrySettings
{
	inline LONG	SaveDword(HKEY hKey,const TCHAR *szKey,DWORD dwValue);
	inline LONG	ReadDword(HKEY hKey,const TCHAR *szKey,DWORD *pReturnValue);
	inline LONG	SaveString(HKEY hKey,const TCHAR *szKey,const TCHAR *szValue);
	inline void SaveBool(HKEY hKey,const TCHAR *szKey,bool bValue);
	bool ReadBool(HKEY hKey,const TCHAR *szKey);
	LONG ReadString(HKEY hKey,const TCHAR *szKey,TCHAR *szOutput,DWORD BufferSize);
	LONG ReadString(HKEY hKey,std::wstring strKey,std::wstring &strOutput);
}


// ----- Inline functions definition -----
inline LONG NRegistrySettings::SaveDword(HKEY hKey,const TCHAR *szKey,DWORD dwValue)
{
	return RegSetValueEx(hKey,szKey,0,REG_DWORD,(const BYTE*)(&dwValue),sizeof(dwValue));
}

inline LONG NRegistrySettings::ReadDword(HKEY hKey,const TCHAR *szKey,DWORD *pReturnValue)
{
	DWORD dwSize=sizeof(DWORD);
	return RegQueryValueEx(hKey,szKey,0,0,(LPBYTE)(pReturnValue),&dwSize);
}

 LONG NRegistrySettings::SaveString(HKEY hKey,const TCHAR *szKey,const TCHAR *szValue)
{
	return RegSetValueEx(hKey,szKey,0,REG_SZ,(const BYTE*)(szValue),lstrlen(szValue)*sizeof(TCHAR));
}

inline void NRegistrySettings::SaveBool(HKEY hKey,const TCHAR *szKey,bool bValue)
{
	DWORD dwValue=bValue;
	RegSetValueEx(hKey,szKey,0,REG_DWORD,(const BYTE*)(&dwValue),sizeof(dwValue));
}

#endif