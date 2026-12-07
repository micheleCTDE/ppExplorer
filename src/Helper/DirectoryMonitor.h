#ifndef DIRECTORYMONITOR_INCLUDED
#define DIRECTORYMONITOR_INCLUDED

/* Passed as the action to the directory altered callback when the change buffer overflowed and
changes were lost. The value is outside the range of the FILE_ACTION_* values. */
#define DIR_MONITOR_OVERFLOW	0xFFFF


class CDirectoryMonitor
{
public:

	CDirectoryMonitor();
	~CDirectoryMonitor();

	int WatchDirectory(HANDLE hDirectory,TCHAR *Directory,UINT WatchFlags,void (*DirectoryAltered)(TCHAR *szFileName,DWORD dwAction,void *pData),
										 BOOL bWatchSubTree,void *pData);
	BOOL StopDirectoryMonitor(int iStopId);

private:

	#define PRIMARY_BUFFER_SIZE (64*1024)

	static void CALLBACK CompletionRoutine(DWORD dwErrorCode,DWORD NumberOfBytesTransferred,LPOVERLAPPED lpOverlapped);
	static void CALLBACK StopDirectoryWatch(ULONG_PTR dwParam);
	static void CALLBACK ExitWorkerThread(ULONG_PTR dwParam);
	static void CALLBACK WatchDirectoryInternal(ULONG_PTR dwParam);

	class CDirInfo
	{
	public:
		void	(*m_DirectoryAltered)(TCHAR *szFileName,DWORD dwAction,void *pData);

		CDirectoryMonitor		*m_pDirectoryMonitor;
		FILE_NOTIFY_INFORMATION	*m_FileNotifyBuffer;
		HANDLE				m_hThread;
		HANDLE				m_hDirectory;
		OVERLAPPED		m_Async;
		LPVOID				m_pData;
		TCHAR					m_DirPath[MAX_PATH];
		UINT					m_WatchFlags;
		BOOL					m_bWatchSubTree;
		BOOL					m_bMarkedForDeletion;
		BOOL					m_bDirMonitored;
		int						m_UniqueId;
	};

	int					m_iRefCount;
	DWORD				m_ThreadId;
	HANDLE				m_hThread;
	std::list<CDirInfo>	m_DirWatchInfoList;
	CRITICAL_SECTION	m_cs;
	HANDLE				m_hStopThreadEvent;
	int					m_UniqueId;
};

#endif