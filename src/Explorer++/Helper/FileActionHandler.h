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

	BOOL	RenameFiles(const std::list<RenamedItem_t> &ItemList);

	void	Undo();
	BOOL	CanUndo();

private:

	enum UndoType_t
	{
		FILE_ACTION_RENAMED,
		FILE_ACTION_COPIED,
		FILE_ACTION_MOVED
	};

	struct UndoItem_t
	{
		UndoType_t Type;
		void *pInfo;
	};

	void UndoRenameOperation(const std::list<RenamedItem_t> &RenamedItemList);

	std::stack<UndoItem_t>	stackFileActions;
};

#endif