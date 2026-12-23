#ifndef STORAGEPATHS_INCLUDED
#define STORAGEPATHS_INCLUDED

#include <string>

/* Helpers for provider paths (see Storage.h). Names are compared without regard to case, as on Windows disks and Android. */
namespace NStorage
{
	inline bool NamesEqual(const std::wstring &strFirst,const std::wstring &strSecond)
	{
		return CompareStringOrdinal(strFirst.c_str(),-1,strSecond.c_str(),-1,TRUE)==CSTR_EQUAL;
	}

	inline std::wstring JoinPath(const std::wstring &strFolder,const std::wstring &strName)
	{
		return strFolder.empty() ? strName : strFolder+L"\\"+strName;
	}

	inline std::wstring ParentPath(const std::wstring &strPath)
	{
		size_t uSeparator=strPath.find_last_of(L'\\');
		return (uSeparator==std::wstring::npos) ? std::wstring() : strPath.substr(0,uSeparator);
	}

	inline std::wstring NameFromPath(const std::wstring &strPath)
	{
		size_t uSeparator=strPath.find_last_of(L'\\');
		return (uSeparator==std::wstring::npos) ? strPath : strPath.substr(uSeparator+1);
	}

	/* True if strPath is strFolder or is anywhere inside it. */
	inline bool IsSameOrInside(const std::wstring &strPath,const std::wstring &strFolder)
	{
		if (strFolder.empty() || NamesEqual(strPath,strFolder))
			return true;

		return strPath.size()>strFolder.size() && strPath[strFolder.size()]==L'\\' &&
			NamesEqual(strPath.substr(0,strFolder.size()),strFolder);
	}

	inline bool IsValidName(const std::wstring &strName)
	{
		return !strName.empty() && strName!=L"." && strName!=L".." &&
			strName.find_first_of(L"\\/:*?\"<>|")==std::wstring::npos;
	}
}

#endif
