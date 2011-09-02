/******************************************************************
 *
 * Project: Helper
 * File: FileActionHandler.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Performs file actions and saves information about them.
 * Also allows file actions to be undone.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include <vector>
#include "FileActionHandler.h"
#include "../Helper/FileOperations.h"


CFileActionHandler::CFileActionHandler()
{

}

CFileActionHandler::~CFileActionHandler()
{
}

bool CFileActionHandler::RenameFiles(const std::list<RenamedItem_t> &ItemList)
{
	UndoOperation_t UndoOp;
	for each (auto Item in ItemList)
	{
		if (NFileOperations::RenameFile(Item.strOldFilename,Item.strNewFilename))
			UndoOp.RenameItemList.push_back(Item);
	}

	// Only store an undo operation if at least one file was actually renamed
	if (UndoOp.RenameItemList.size()>0)
	{
		UndoOp.Type=FILE_ACTION_RENAMED;
		stackFileActions.push(UndoOp);
		return true;
	}
	return false;
}

void CFileActionHandler::Undo()
{
	if (!stackFileActions.empty())
	{
		UndoOperation_t UndoOp=stackFileActions.top();
		stackFileActions.pop();
		if (UndoOp.RenameItemList.size()>0)
		{
			switch (UndoOp.Type)
			{
				case FILE_ACTION_RENAMED:
					UndoRenameOperation(UndoOp.RenameItemList);
					break;

				case FILE_ACTION_COPIED:
					// TODO
					break;

				case FILE_ACTION_MOVED:
					// TODO
					break;
			}
		}
	}
}

void CFileActionHandler::UndoRenameOperation(const std::list<RenamedItem_t> &RenamedItemList)
{
	// When undoing a rename operation, the new name becomes the old name, and vice versa
	std::list<RenamedItem_t> UndoList;
	for each(auto RenamedItem in RenamedItemList)
	{
		RenamedItem_t UndoItem;
		UndoItem.strOldFilename=RenamedItem.strNewFilename;
		UndoItem.strNewFilename=RenamedItem.strOldFilename;
		UndoList.push_back(UndoItem);
	}
	RenameFiles(UndoList);
}

BOOL CFileActionHandler::CanUndo()
{
	return !stackFileActions.empty();
}