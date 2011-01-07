/******************************************************************
 *
 * Project: Explorer++
 * File: AddressBarHandler.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles the address bar.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "Explorer++.h"
#include "Explorer++_internal.h"
#include "../Helper/ShellHelper.h"


/* Called when the user presses 'Enter' while
the address bar has focus, or when the 'Go'
toolbar button to the right of the address
bar is pressed.

The path entered may be relative to the current
directory, or absolute.
Basic procedure:
1. Filter is extracted from path and applied if one exists (removed otherwise)
2. Path is expanded (if possible)
3. Any special character sequences ("..", ".") are removed
4. If the path is a URL, pass it straight out, else
5. If the path is relative, add it onto onto the current directory
6. Refresh view after filter changes
*/
void Explorerplusplus::OnAddressBarGo(void)
{
	m_pActiveShellBrowser->SetDirChangedKeepFilter(true);

	TCHAR szPath[MAX_PATH];
	TCHAR szPathOriginal[MAX_PATH];
	TCHAR szFullFilePath[MAX_PATH];
	TCHAR szCurrentDirectory[MAX_PATH];

	/* Retrieve the combobox text, and determine if it is a
	valid path. */
	SendMessage(m_hAddressBar,WM_GETTEXT,SIZEOF_ARRAY(szPath),(LPARAM)szPath);
	memcpy(szPathOriginal, szPath, SIZEOF_ARRAY(szPath));

	// Apply or remove filter.
	std::wstring wPath = szPath;
	bool applyFilter = false;
	std::wstring wFilter;
	if (wPath.rfind(TEXT("*"))!=std::wstring::npos)
	{
		// Apply filter if found * in path.
		applyFilter = true;
		size_t pos = wPath.rfind(TEXT("\\"))+1;
		wFilter = wPath.substr(pos);
		std::wstring wPathWithoutFilter = wPath;

		// Remove the filter from the path, so the path is valid.
		wPathWithoutFilter = wPathWithoutFilter.substr(0, pos);
		memcpy(szPath, wPathWithoutFilter.c_str(), 
			(wPathWithoutFilter.length() + 1) * sizeof(TCHAR));

		if (wFilter.compare(TEXT("*.*"))==0)
		{
			// Don't apply any filter if it was *.*.
			applyFilter = false;
		}
	}
	if (applyFilter)
	{
		Filter_t filter;
		const TCHAR* cFilter = wFilter.c_str();
		size_t tSize = (wFilter.length() + 1) * sizeof(TCHAR);
		filter.pszFilterString = (TCHAR *)malloc(tSize);
		memcpy(filter.pszFilterString, cFilter, tSize);

		m_pActiveShellBrowser->SetFilter(filter.pszFilterString);

		if (!m_pActiveShellBrowser->GetFilterStatus())
		{
			m_pActiveShellBrowser->SetFilterStatus(TRUE);
		}
	}
	else
	{
		if (m_pActiveShellBrowser->GetFilterStatus())
		{
			m_pActiveShellBrowser->SetFilterStatus(FALSE);
		}
	}

	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(szCurrentDirectory),szCurrentDirectory);
	DecodePath(szPath,szCurrentDirectory,szFullFilePath,SIZEOF_ARRAY(szFullFilePath));

	OpenItem(szFullFilePath,FALSE,FALSE);

	OnRefresh();

	SendMessage(m_hAddressBar,WM_SETTEXT,0,(LPARAM)szPathOriginal);

	m_pActiveShellBrowser->SetDirChangedKeepFilter(false);
}