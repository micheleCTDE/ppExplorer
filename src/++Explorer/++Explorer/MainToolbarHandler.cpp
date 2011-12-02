/******************************************************************
 *
 * Project: ++Explorer
 * File: MainToolbarHandler.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles functionality associated with the main toolbar.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "++Explorer.h"
#include "../Helper/Macros.h"


void Explorerplusplus::SetInitialToolbarButtons(void)
{
	m_tbInitial.clear();
	ToolbarButton_t	tb;
	tb.iItemID=TOOLBAR_APPLYFILTER;
	m_tbInitial.push_back(tb);
	tb.iItemID=TOOLBAR_VIEWS;
	m_tbInitial.push_back(tb);
	tb.iItemID=TOOLBAR_SHOWCOMMANDPROMPT;
	m_tbInitial.push_back(tb);
	tb.iItemID=TOOLBAR_SEPARATOR;
	m_tbInitial.push_back(tb);
	tb.iItemID=TOOLBAR_BACK;
	m_tbInitial.push_back(tb);
	tb.iItemID=TOOLBAR_FORWARD;
	m_tbInitial.push_back(tb);
}

int Explorerplusplus::LookupToolbarButtonTextID(int iButtonID)
{
	switch(iButtonID)
	{
	case TOOLBAR_APPLYFILTER:
		return IDS_TOOLBAR_APPLYFILTER;
		break;
	case TOOLBAR_VIEWS:
		return IDS_TOOLBAR_VIEWS;
		break;
	case TOOLBAR_SHOWCOMMANDPROMPT:
		return IDS_TOOLBAR_SHOWCOMMANDPROMPT;
		break;
	case TOOLBAR_SEPARATOR:
		return IDS_SEPARATOR;
		break;
	case TOOLBAR_BACK:
		return IDS_TOOLBAR_BACK;
		break;
	case TOOLBAR_FORWARD:
		return IDS_TOOLBAR_FORWARD;
		break;
	}
	return 0;
}

int Explorerplusplus::LookupToolbarButtonImage(int iButtonID)
{
	switch(iButtonID)
	{
		case TOOLBAR_APPLYFILTER:
			return SHELLIMAGES_FILTER;
			break;
		case TOOLBAR_VIEWS:
			return SHELLIMAGES_VIEWS;
			break;
		case TOOLBAR_SHOWCOMMANDPROMPT:
			return SHELLIMAGES_CMD;
			break;
		case TOOLBAR_SEPARATOR:
			return -1;
			break;
		case TOOLBAR_BACK:
			return SHELLIMAGES_BACK;
			break;
		case TOOLBAR_FORWARD:
			return SHELLIMAGES_FORWARD;
			break;
	}
	return -1;
}

BYTE Explorerplusplus::LookupToolbarButtonExtraStyles(int iButtonID)
{
	switch (iButtonID)
	{
		case TOOLBAR_BACK:
		case TOOLBAR_VIEWS:
		case TOOLBAR_FORWARD:
			return BTNS_DROPDOWN;
			break;

		case TOOLBAR_SEPARATOR:
		case TOOLBAR_APPLYFILTER:
		case TOOLBAR_SHOWCOMMANDPROMPT:
			return 0;
			break;
	}
	return 0;
}

void Explorerplusplus::AddStringsToMainToolbar(void)
{
	TCHAR szText[64];

	LoadString(g_hLanguageModule,LookupToolbarButtonTextID(TOOLBAR_BACK),szText,SIZEOF_ARRAY(szText));
	szText[lstrlen(szText)+1]='\0';
	SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)szText);

	LoadString(g_hLanguageModule,LookupToolbarButtonTextID(TOOLBAR_FORWARD),szText,SIZEOF_ARRAY(szText));
	szText[lstrlen(szText)+1]='\0';
	SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)szText);

	LoadString(g_hLanguageModule,LookupToolbarButtonTextID(TOOLBAR_VIEWS),szText,SIZEOF_ARRAY(szText));
	szText[lstrlen(szText)+1]='\0';
	SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)szText);

	LoadString(g_hLanguageModule,LookupToolbarButtonTextID(TOOLBAR_SHOWCOMMANDPROMPT),szText,SIZEOF_ARRAY(szText));
	szText[lstrlen(szText)+1]='\0';
	SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)szText);

	LoadString(g_hLanguageModule,LookupToolbarButtonTextID(TOOLBAR_APPLYFILTER),szText,SIZEOF_ARRAY(szText));
	szText[lstrlen(szText)+1]='\0';
	SendMessage(m_hMainToolbar,TB_ADDSTRING,(WPARAM)0,(LPARAM)szText);
}

void Explorerplusplus::HandleToolbarItemStates(void)
{
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,TOOLBAR_BACK,m_pActiveShellBrowser->m_pHistoryManager->GetNumBackPathsStored());
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,TOOLBAR_FORWARD,m_pActiveShellBrowser->m_pHistoryManager->GetNumForwardPathsStored());
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,(WPARAM)TOOLBAR_SHOWCOMMANDPROMPT,!m_pActiveShellBrowser->m_bVirtualFolder);
	SendMessage(m_hMainToolbar,TB_CHECKBUTTON,(WPARAM)TOOLBAR_APPLYFILTER,(LPARAM)m_pActiveShellBrowser->GetFilterStatus());
}