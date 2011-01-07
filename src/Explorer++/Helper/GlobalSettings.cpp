/******************************************************************
 *
 * Project: Helper
 * File:	GlobalSettings.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Manages the settings which are global to all projects
 *
 * Written by Michele (Michael) Calgaro
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "StdAfx.h"
#include "GlobalSettings.h"
#include "../ShellBrowser/iShellView.h"

CGlobalSettings* CGlobalSettings::m_pInstance = NULL;

CGlobalSettings::CGlobalSettings(void)
{
	// Options -> Files and folders
	m_bDisableFolderSizesNetworkRemovable	= FALSE;
	m_bForceSize							= FALSE;
	m_bHandleZipFiles						= FALSE;
	m_bHideLinkExtension					= FALSE;
	m_bHideRecycleBin						= FALSE;
	m_bHideSystemFiles						= FALSE;
	m_bHideSysVolInfo						= FALSE;
	m_InfoTipType							= INFOTIP_SYSTEM;
	m_bInsertSorted							= TRUE;
	m_bOneClickActivate						= FALSE;
	m_bOverwriteExistingFilesConfirmation	= TRUE;
	m_bPlayNavigationSound					= TRUE;
	m_bShowExtensions						= TRUE;
	m_bShowFolderSizes						= FALSE;
	m_bShowFriendlyDates    				= TRUE;
	m_bShowInfoTips							= TRUE;

	// Options -> Window
	m_bShowGridlines		= TRUE;

	// Options -> Default Settings
	m_bAutoArrange			= TRUE;
	m_bShowHiddenFiles		= FALSE;
	m_bShowInGroups			= FALSE;
	m_bSortAscending		= TRUE;
	m_ViewMode				= VM_ICONS;
}

CGlobalSettings::~CGlobalSettings(void)
{
}

CGlobalSettings* CGlobalSettings::GetInstance(void)
{
    HANDLE hMutex = CreateMutex(NULL,FALSE,_T("CommonSettings"));
	
	WaitForSingleObject(hMutex,INFINITE);

	if(!m_pInstance)
    {
        m_pInstance = new CGlobalSettings();
    }

	ReleaseMutex(hMutex);

    return m_pInstance;
}

