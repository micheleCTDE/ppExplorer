/******************************************************************
 *
 * Project: Explorer++
 * File: ArrangeMenuHandler.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles arrange menu items.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include <list>
#include "Explorer++.h"
#include "../Helper/FileOperations.h"
#include "../Helper/Helper.h"
#include "../Helper/Controls.h"
#include "../Helper/Macros.h"
#include "MainResource.h"


UINT Explorerplusplus::GetArrangeMenuItemStringIndex(UINT uItemId)
{
	switch(uItemId)
	{
	case IDM_SORTBY_NAME:
		return IDS_SORTBY_NAME;
		break;

	case IDM_SORTBY_SIZE:
		return IDS_SORTBY_SIZE;
		break;

	case IDM_SORTBY_TYPE:
		return IDS_SORTBY_TYPE;
		break;

	case IDM_SORTBY_DATEMODIFIED:
		return IDS_SORTBY_DATEMODIFIED;
		break;

	case IDM_SORTBY_TOTALSIZE:
		return IDS_SORTBY_TOTALSIZE;
		break;

	case IDM_SORTBY_FREESPACE:
		return IDS_SORTBY_FREESPACE;
		break;

	case IDM_SORTBY_ATTRIBUTES:
		return IDS_SORTBY_ATTRIBUTES;
		break;

	case IDM_SORTBY_SHORTNAME:
		return IDS_SORTBY_SHORTNAME;
		break;

	case IDM_SORTBY_OWNER:
		return IDS_SORTBY_OWNER;
		break;

	case IDM_SORTBY_VIRTUALCOMMENTS:
		return IDS_SORTBY_COMMENT;
		break;

	case IDM_SORTBY_FILESYSTEM:
		return IDS_SORTBY_FILESYSTEM;
		break;

	case IDM_SORTBY_VIRTUALTYPE:
		return IDS_SORTBY_TYPE;
		break;

	case IDM_SORTBY_NUMPRINTERDOCUMENTS:
		return IDS_SORTBY_NUMPRINTERDOCUMENTS;
		break;

	case IDM_SORTBY_PRINTERSTATUS:
		return IDS_SORTBY_PRINTERSTATUS;
		break;

	case IDM_SORTBY_PRINTERCOMMENTS:
		return IDS_SORTBY_COMMENT;
		break;

	case IDM_SORTBY_PRINTERLOCATION:
		return IDS_SORTBY_PRINTERLOCATION;
		break;

	case IDM_SORTBY_NETWORKADAPTER_STATUS:
		return IDS_SORTBY_NETWORKADAPTERSTATUS;
		break;
	}

	return 0;
}

int Explorerplusplus::SetArrangeMenuItems(HMENU hMenu, 
								const std::list<ArrangeMenuItem_t> &ArrangeList)
{
	DeletePreviousArrangeMenuItems();
	
	MENUITEMINFO mi;
	TCHAR szStringTemp[32];
	UINT uStringIndex;
	int i=0;

	for (auto itr=ArrangeList.begin(); itr!=ArrangeList.end(); itr++)
	{
		uStringIndex = GetArrangeMenuItemStringIndex(itr->SortById);
		LoadString(g_hLanguageModule,uStringIndex,szStringTemp,SIZEOF_ARRAY(szStringTemp));

		mi.cbSize		= sizeof(mi);
		mi.fMask		= MIIM_ID|MIIM_STRING;
		mi.dwTypeData	= szStringTemp;
		mi.wID			= itr->SortById;
		InsertMenuItem(hMenu,i,TRUE,&mi);					// Main menu -> View -> SortBy
		InsertMenuItem(m_hRClickSortBySubMenu,i,TRUE,&mi);  // Listview R-click menu -> SortBy

		ZeroMemory(&mi,sizeof(mi));
		mi.cbSize		= sizeof(mi);
		mi.fMask		= MIIM_ID|MIIM_STRING;
		mi.dwTypeData	= szStringTemp;
		mi.wID			= itr->GroupById;
		InsertMenuItem(m_hGroupBySubMenu,i,TRUE,&mi);		// Main menu -> View -> GroupBy
		InsertMenuItem(m_hRClickGroupBySubMenu,i,TRUE,&mi); // Listview R-click menu -> GroupBy

		i++;
	}

	return i;
}

int Explorerplusplus::DetermineSortModeMenuId(int SortMode)
{
	switch(SortMode)
	{
		case FSM_NAME:
			return IDM_SORTBY_NAME;
			break;

		case FSM_DATEMODIFIED:
			return IDM_SORTBY_DATEMODIFIED;
			break;

		case FSM_SIZE:
			return IDM_SORTBY_SIZE;
			break;

		case FSM_TYPE:
			return IDM_SORTBY_TYPE;
			break;

		case FSM_TOTALSIZE:
			return IDM_SORTBY_TOTALSIZE;
			break;

		case FSM_FREESPACE:
			return IDM_SORTBY_FREESPACE;
			break;

		case FSM_ATTRIBUTES:
			return IDM_SORTBY_ATTRIBUTES;
			break;

		case FSM_SHORTNAME:
			return IDM_SORTBY_SHORTNAME;
			break;

		case FSM_OWNER:
			return IDM_SORTBY_OWNER;
			break;

		case FSM_VIRTUALCOMMENTS:
			return IDM_SORTBY_VIRTUALCOMMENTS;
			break;

		case FSM_FILESYSTEM:
			return IDM_SORTBY_FILESYSTEM;
			break;

		case FSM_VIRTUALTYPE:
			return IDM_SORTBY_VIRTUALTYPE;
			break;

		case FSM_NUMPRINTERDOCUMENTS:
			return IDM_SORTBY_NUMPRINTERDOCUMENTS;
			break;

		case FSM_PRINTERSTATUS:
			return IDM_SORTBY_PRINTERSTATUS;
			break;

		case FSM_PRINTERCOMMENTS:
			return IDM_SORTBY_PRINTERCOMMENTS;
			break;

		case FSM_PRINTERLOCATION:
			return IDM_SORTBY_PRINTERLOCATION;
			break;

		case FSM_NETWORKADAPTER_STATUS:
			return IDM_SORTBY_NETWORKADAPTER_STATUS;
			break;
	}

	return -1;
}

int Explorerplusplus::DetermineGroupModeMenuId(int SortMode)
{
	switch(SortMode)
	{
		case FSM_NAME:
			return IDM_GROUPBY_NAME;
			break;

		case FSM_DATEMODIFIED:
			return IDM_GROUPBY_DATEMODIFIED;
			break;

		case FSM_SIZE:
			return IDM_GROUPBY_SIZE;
			break;

		case FSM_TYPE:
			return IDM_GROUPBY_TYPE;
			break;

		case FSM_TOTALSIZE:
			return IDM_GROUPBY_TOTALSIZE;
			break;

		case FSM_FREESPACE:
			return IDM_GROUPBY_FREESPACE;
			break;

		case FSM_ATTRIBUTES:
			return IDM_GROUPBY_ATTRIBUTES;
			break;

		case FSM_SHORTNAME:
			return IDM_GROUPBY_SHORTNAME;
			break;

		case FSM_OWNER:
			return IDM_GROUPBY_OWNER;
			break;

		case FSM_VIRTUALCOMMENTS:
			return IDM_GROUPBY_VIRTUALCOMMENTS;
			break;

		case FSM_FILESYSTEM:
			return IDM_GROUPBY_FILESYSTEM;
			break;

		case FSM_VIRTUALTYPE:
			return IDM_GROUPBY_VIRTUALTYPE;
			break;

		case FSM_NUMPRINTERDOCUMENTS:
			return IDM_GROUPBY_NUMPRINTERDOCUMENTS;
			break;

		case FSM_PRINTERSTATUS:
			return IDM_GROUPBY_PRINTERSTATUS;
			break;

		case FSM_PRINTERCOMMENTS:
			return IDM_GROUPBY_PRINTERCOMMENTS;
			break;

		case FSM_PRINTERLOCATION:
			return IDM_GROUPBY_PRINTERLOCATION;
			break;

		case FSM_NETWORKADAPTER_STATUS:
			return IDM_GROUPBY_NETWORKADAPTER_STATUS;
			break;
	}

	return -1;
}

void Explorerplusplus::DeletePreviousArrangeMenuItems(void)
{
	for (int i=m_iMaxArrangeMenuItem-1; i>=0; i--)
	{
		DeleteMenu(m_hSortBySubMenu,i,MF_BYPOSITION);
		DeleteMenu(m_hRClickSortBySubMenu,i,MF_BYPOSITION);
		DeleteMenu(m_hGroupBySubMenu,i,MF_BYPOSITION);
		DeleteMenu(m_hRClickGroupBySubMenu,i,MF_BYPOSITION);
	}
}

void Explorerplusplus::UpdateArrangeMenuItems(void)
{
	std::list<ArrangeMenuItem_t> ArrangeList;
	std::list<int> SortModes;

	m_pActiveShellBrowser->QueryCurrentSortModes(&SortModes);
	for each (int sortMode in SortModes)
	{
		int SortById =DetermineSortModeMenuId(sortMode);
		int GroupById=DetermineGroupModeMenuId(sortMode);

		if (SortById!=-1 && GroupById!=-1)
		{
			ArrangeMenuItem_t am;
			am.SortById =SortById;
			am.GroupById=GroupById;
			ArrangeList.push_back(am);
		}
	}

	m_iMaxArrangeMenuItem=SetArrangeMenuItems(m_hSortBySubMenu,ArrangeList);

//	SetMenuOwnerDrawInternal(m_hSortBySubMenu,m_iMaxArrangeMenuItem);
}