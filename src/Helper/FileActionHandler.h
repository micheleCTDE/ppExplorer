#ifndef FILEACTIONHANDLER_INCLUDED
#define FILEACTIONHANDLER_INCLUDED

#include <stack>

class CFileActionHandler
{
public:

	struct RenamedItem_t
	{
		std::wstring	strOldFilename;
		std::wstring	strNewFilename;
	};

	CFileActionHandler();
	~CFileActionHandler();

	bool	RenameFiles(const std::list<RenamedItem_t> &ItemList);

	void	Undo();
	inline bool	CanUndo();

private:

	enum UndoType_t
	{
		FILE_ACTION_RENAMED,
		FILE_ACTION_COPIED,
		FILE_ACTION_MOVED
	};

	struct UndoOperation_t
	{
		UndoType_t Type;
		std::list<RenamedItem_t> RenameItemList;
	};

	void UndoRenameOperation(const std::list<RenamedItem_t> &RenamedItemList);

	std::stack<UndoOperation_t> stackFileActions;
};


// ----- Inline functions definition -----
inline bool CFileActionHandler::CanUndo()
{
	return !stackFileActions.empty();
}

#endif