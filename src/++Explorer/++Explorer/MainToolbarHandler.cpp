#include "stdafx.h"
#include "++Explorer.h"
#include "../Helper/Macros.h"

void Explorerplusplus::HandleToolbarItemStates(void)
{
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,TOOLBAR_BACK,m_pActiveShellBrowser->m_pHistoryManager->GetNumBackPathsStored());
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,TOOLBAR_FORWARD,m_pActiveShellBrowser->m_pHistoryManager->GetNumForwardPathsStored());
	SendMessage(m_hMainToolbar,TB_ENABLEBUTTON,(WPARAM)TOOLBAR_SHOWCOMMANDPROMPT,!m_pActiveShellBrowser->m_bVirtualFolder);
	SendMessage(m_hMainToolbar,TB_CHECKBUTTON,(WPARAM)TOOLBAR_APPLYFILTER,(LPARAM)m_pActiveShellBrowser->m_bApplyFilter);
	SendMessage(m_hMainToolbar,TB_CHECKBUTTON,(WPARAM)TOOLBAR_THUMBNAILS,(LPARAM)(m_pActiveShellBrowser->m_ViewMode==VM_THUMBNAILS));
}