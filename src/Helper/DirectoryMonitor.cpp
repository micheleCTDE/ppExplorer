#include "stdafx.h"
#include <list>
#include "DirectoryMonitor.h"
#include "Macros.h"


DWORD WINAPI Thread_DirModifiedInternal(LPVOID Container);

CDirectoryMonitor::CDirectoryMonitor()
{
	m_iRefCount=1;
	m_UniqueId=0;
	m_hThread=CreateThread(NULL,0,Thread_DirModifiedInternal,NULL,0,&m_ThreadId);
	InitializeCriticalSection(&m_cs);
	m_hStopThreadEvent=CreateEvent(NULL,TRUE,FALSE,NULL);
}

CDirectoryMonitor::~CDirectoryMonitor()
{
	// Queue the APC that will stop the worker thread
	QueueUserAPC(ExitWorkerThread,m_hThread,(ULONG_PTR)this);
	CloseHandle(m_hThread);
	// Wait for the worker thread to stop. Once it has been stopped, delete any dependent data (such as any critical sections)
	WaitForSingleObject(m_hStopThreadEvent,INFINITE);
	DeleteCriticalSection(&m_cs);
	m_DirWatchInfoList.clear();
	CloseHandle(m_hStopThreadEvent);
}

DWORD WINAPI Thread_DirModifiedInternal(LPVOID lpParameter)
{
	// This is the main thread. Sleeps until woken up by a change notification, and then goes back to sleep
	SetErrorMode(SEM_FAILCRITICALERRORS);
	// Warning C4127 (conditional expression is constant) temporarily disabled for this funtion
	#pragma warning (disable:4127)
	while (TRUE)
	{
		SleepEx(INFINITE,TRUE);
	}
	return 0;
}

void CALLBACK CDirectoryMonitor::ExitWorkerThread(ULONG_PTR dwParam)
{
	CDirectoryMonitor	*pdm=(CDirectoryMonitor*)dwParam;
	// Set the event indicating that it is now safe to destroy data that is shared between threads
	SetEvent(pdm->m_hStopThreadEvent);
	ExitThread(0);
}

int CDirectoryMonitor::WatchDirectory(HANDLE hDirectory,TCHAR *Directory,UINT WatchFlags,
											void (*DirectoryAltered)(TCHAR *szFileName,DWORD dwAction,void *pData),BOOL bWatchSubTree,void *pData)
{
	if (!Directory)
		return -1;

	CDirInfo	pDirInfo;
	pDirInfo.m_pDirectoryMonitor=this;
	pDirInfo.m_hThread=m_hThread;
	pDirInfo.m_WatchFlags=WatchFlags;
	pDirInfo.m_UniqueId=m_UniqueId;
	pDirInfo.m_DirectoryAltered=DirectoryAltered;
	pDirInfo.m_pData=pData;
	pDirInfo.m_bWatchSubTree=bWatchSubTree;
	pDirInfo.m_bMarkedForDeletion=FALSE;

	/* This suppresses critical error message boxes, such as the one that mey arise from CreateFile() when opening attempting to
	open a floppy drive that doesn't have a floppy disk (also CD/DVD drives etc). */
	SetErrorMode(SEM_FAILCRITICALERRORS);
	StringCchCopy(pDirInfo.m_DirPath,MAX_PATH,Directory);
	if (hDirectory)
		pDirInfo.m_hDirectory=hDirectory;
	else
	{
		pDirInfo.m_hDirectory=CreateFile(pDirInfo.m_DirPath,FILE_LIST_DIRECTORY,FILE_SHARE_READ|FILE_SHARE_DELETE|FILE_SHARE_WRITE,
																		 NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OVERLAPPED,NULL);
		if (pDirInfo.m_hDirectory==INVALID_HANDLE_VALUE)
		{
			free(pData);
			return -1;
		}
	}
	EnterCriticalSection(&m_cs);
	m_DirWatchInfoList.push_back(pDirInfo);
	m_DirWatchInfoList.back().m_Async.hEvent=&m_DirWatchInfoList.back();
	QueueUserAPC(WatchDirectoryInternal,m_hThread,(ULONG_PTR)&m_DirWatchInfoList.back());
	LeaveCriticalSection(&m_cs);
	return m_UniqueId++;
}

void CDirectoryMonitor::WatchDirectoryInternal(ULONG_PTR dwParam)
{
	CDirInfo *pDirInfo=(CDirInfo*)(dwParam);
	if (pDirInfo->m_hDirectory==INVALID_HANDLE_VALUE)
	{
		free(pDirInfo->m_pData);
		return;
	}
	pDirInfo->m_FileNotifyBuffer=(FILE_NOTIFY_INFORMATION *)malloc(PRIMARY_BUFFER_SIZE);
	pDirInfo->m_bDirMonitored=ReadDirectoryChangesW(pDirInfo->m_hDirectory,	pDirInfo->m_FileNotifyBuffer,PRIMARY_BUFFER_SIZE,
																pDirInfo->m_bWatchSubTree,pDirInfo->m_WatchFlags,NULL,&pDirInfo->m_Async,CompletionRoutine);
	if (!pDirInfo->m_bDirMonitored)
	{
		free(pDirInfo->m_FileNotifyBuffer);
		CancelIo(pDirInfo->m_hDirectory);
		CloseHandle(pDirInfo->m_hDirectory);
	}
}

void CALLBACK CDirectoryMonitor::CompletionRoutine(DWORD dwErrorCode,DWORD NumberOfBytesTransferred,LPOVERLAPPED lpOverlapped)
{
	CDirInfo *pDirInfo=NULL;
	if ((dwErrorCode==ERROR_SUCCESS) && NumberOfBytesTransferred)
	{
		if (!lpOverlapped->hEvent)
			return;

		pDirInfo=(CDirInfo*)(lpOverlapped->hEvent);
		FILE_NOTIFY_INFORMATION	*pfni=pDirInfo->m_FileNotifyBuffer;
		TCHAR	szFileName[MAX_PATH];
		StringCchCopyN(szFileName,SIZEOF_ARRAY(szFileName),pfni->FileName,pfni->FileNameLength/sizeof(TCHAR));
		pDirInfo->m_DirectoryAltered(szFileName,pfni->Action,pDirInfo->m_pData);
		while (pfni->NextEntryOffset!=0)
		{
			pfni=(FILE_NOTIFY_INFORMATION *)((LPBYTE)pfni+pfni->NextEntryOffset);
			StringCchCopyN(szFileName,SIZEOF_ARRAY(szFileName),pfni->FileName,pfni->FileNameLength/sizeof(TCHAR));
			pDirInfo->m_DirectoryAltered(szFileName,pfni->Action,pDirInfo->m_pData);
		}
		free(pDirInfo->m_FileNotifyBuffer);
		pDirInfo->m_FileNotifyBuffer=NULL;
		WatchDirectoryInternal((ULONG_PTR)pDirInfo);	// Rewatch the directory
	}
	else if (dwErrorCode==ERROR_SUCCESS)
	{
		/* A successful completion with no data means the change buffer overflowed, so changes have been lost.
		Tell the owner that the directory needs reloading, and rewatch it. */
		if (!lpOverlapped->hEvent)
			return;

		pDirInfo=(CDirInfo*)(lpOverlapped->hEvent);
		TCHAR	szFileName[MAX_PATH]=_T("");
		pDirInfo->m_DirectoryAltered(szFileName,DIR_MONITOR_OVERFLOW,pDirInfo->m_pData);
		free(pDirInfo->m_FileNotifyBuffer);
		pDirInfo->m_FileNotifyBuffer=NULL;
		WatchDirectoryInternal((ULONG_PTR)pDirInfo);	// Rewatch the directory
	}
	else if (dwErrorCode==ERROR_OPERATION_ABORTED)
	{
		pDirInfo=(CDirInfo*)(lpOverlapped->hEvent);
		// The specified directory has stop been watched. Remove its entry from the queue
		CDirectoryMonitor	*pDirectoryMonitor=pDirInfo->m_pDirectoryMonitor;
		free(pDirInfo->m_FileNotifyBuffer);
		free(pDirInfo->m_pData);
		EnterCriticalSection(&pDirectoryMonitor->m_cs);
		for (auto itr=pDirectoryMonitor->m_DirWatchInfoList.begin(); itr!=pDirectoryMonitor->m_DirWatchInfoList.end(); itr++)
		{
			if (itr->m_UniqueId==pDirInfo->m_UniqueId)
			{
				pDirectoryMonitor->m_DirWatchInfoList.erase(itr);
				break;
			}
		}
		LeaveCriticalSection(&pDirectoryMonitor->m_cs);
	}
}

BOOL CDirectoryMonitor::StopDirectoryMonitor(int iStopId)
{
	if (iStopId<0)
		return FALSE;
	EnterCriticalSection(&m_cs);
	for (auto itr=m_DirWatchInfoList.begin(); itr!=m_DirWatchInfoList.end(); itr++)
	{
		if (itr->m_UniqueId==iStopId)
		{
			if (itr->m_bDirMonitored)
				QueueUserAPC(StopDirectoryWatch,m_hThread,(ULONG_PTR)itr->m_hDirectory);
			break;
		}
	}
	LeaveCriticalSection(&m_cs);
	return TRUE;
}

void CALLBACK CDirectoryMonitor::StopDirectoryWatch(ULONG_PTR dwParam)
{
	HANDLE hDirectory=(HANDLE)(dwParam);
	CancelIo(hDirectory);
	CloseHandle(hDirectory);
}
