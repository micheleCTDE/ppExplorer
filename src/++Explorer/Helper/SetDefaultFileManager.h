#ifndef SETDEFAULTFILEMANAGER_INCLUDED
#define SETDEFAULTFILEMANAGER_INCLUDED

namespace NDefaultFileManager
{
	enum ReplaceExplorerModes_t
	{
		REPLACEEXPLORER_NONE=1,
		REPLACEEXPLORER_FILESYSTEM
	};

	BOOL	SetAsDefaultFileManagerFileSystem(TCHAR *szInternalCommand,TCHAR *szMenuText);
	BOOL	RemoveAsDefaultFileManagerFileSystem(TCHAR *szInternalCommand);
}

#endif