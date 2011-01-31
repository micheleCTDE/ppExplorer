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
*/
void Explorerplusplus::OnAddressBarGo(void)
{
	TCHAR szPath[MAX_PATH];
	TCHAR szFullFilePath[MAX_PATH];
	TCHAR szCurrentDirectory[MAX_PATH];
	TCHAR szPathWithoutFilter[MAX_PATH];
	TCHAR szFilterPattern[MAX_PATH];
	BOOL  bApplyFilter;
	BOOL  bFound;
	int   i;

	/* Retrieve the combobox text, and determine if it is a
	valid path. */
	SendMessage(m_hAddressBar,WM_GETTEXT,SIZEOF_ARRAY(szPath),(LPARAM)szPath);

	// Search for filter characters
	bFound = FALSE;

	for(i=0; i < lstrlen(szPath); i++)
	{
		if(szPath[i] == '*')
		{
			bFound = TRUE;
			break;
		}
	}

	if(bFound)
	{
		bApplyFilter = FALSE;

		if (m_pActiveShellBrowser->GetFilterUseRegex())
		{
			MessageBox(NULL,_T("Address bar filter can not be used in regex mode.\rPlease de-select the regex checkbox in the filter dialog."),
					   NExplorerplusplus::WINDOW_NAME,MB_ICONWARNING);
		}
		else
		{
			// Apply filter if * is found in path.
			bApplyFilter = TRUE;

			// Search for end of path
			bFound = FALSE;

			for(i=lstrlen(szPath)-1; i >= 0; i--)
			{
				if(szPath[i] == '\\')
				{
					bFound = TRUE;
					break;
				}
			}

			if(bFound)
			{
				StringCchCopy(szPathWithoutFilter,i+1,szPath);
				StringCchCopy(szFilterPattern,SIZEOF_ARRAY(szFilterPattern),&szPath[i+1]);

				// Remove the filter from the path, so the path is valid.
				StringCchCopy(szPath,SIZEOF_ARRAY(szPath),szPathWithoutFilter);

				SendMessage(m_hAddressBar,WM_SETTEXT,0,(LPARAM)szPath);
			}

			if(lstrcmpi(szFilterPattern,_T("*.*")) == 0 ||
			   lstrcmpi(szFilterPattern,_T("*")) == 0)
			{
				// Don't apply any filter if it was *.*.
				bApplyFilter = FALSE;
			}
		}

		if (bApplyFilter)
		{
			m_pActiveShellBrowser->SetFilterPattern(szFilterPattern);
			ApplyFilter(TRUE);
		}
		else
		{
			ApplyFilter(FALSE);
		}
	}

	m_pActiveShellBrowser->QueryCurrentDirectory(SIZEOF_ARRAY(szCurrentDirectory),szCurrentDirectory);
	DecodePath(szPath,szCurrentDirectory,szFullFilePath,SIZEOF_ARRAY(szFullFilePath));

	OpenItem(szFullFilePath,FALSE,FALSE);
}