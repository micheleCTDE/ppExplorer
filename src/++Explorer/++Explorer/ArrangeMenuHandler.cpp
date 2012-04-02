#include "stdafx.h"
#include "../Helper/Macros.h"
#include "++Explorer.h"


UINT Explorerplusplus::GetArrangeMenuItemStringIndex(UINT uItemId)
{
	switch (uItemId)
	{
	case IDM_SORTBY_NAME:
		return IDS_SORTBY_NAME;
		break;
	case IDM_SORTBY_SIZE:
		return IDS_SORTBY_SIZE;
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
	case IDM_SORTBY_NUMPRINTERDOCUMENTS:
		return IDS_SORTBY_NUMPRINTERDOCUMENTS;
		break;
	case IDM_SORTBY_PRINTERSTATUS:
		return IDS_SORTBY_PRINTERSTATUS;
		break;
	}
	return 0;
}

int Explorerplusplus::DetermineSortModeMenuId(int SortMode)
{
	switch (SortMode)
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

		case FSM_NUMPRINTERDOCUMENTS:
			return IDM_SORTBY_NUMPRINTERDOCUMENTS;
			break;

		case FSM_PRINTERSTATUS:
			return IDM_SORTBY_PRINTERSTATUS;
			break;
	}

	return -1;
}

void Explorerplusplus::DeletePreviousArrangeMenuItems(void)
{
}

void Explorerplusplus::UpdateArrangeMenuItems(void)
{
}