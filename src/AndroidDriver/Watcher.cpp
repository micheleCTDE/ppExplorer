#include "stdafx.h"
#include "Watcher.h"

namespace
{
	/* How long to wait before the function is called again, after a change. */
	const DWORD RETRY_DELAYS[]={1000,2000,7000};
}

CDeviceWatcher::~CDeviceWatcher()
{
	/* First, since this waits for notifications that are being handled. */
	if (m_hNotification)
		CM_Unregister_Notification(m_hNotification);

	{
		std::lock_guard<std::mutex> Lock(m_Mutex);
		m_bStop=true;
	}

	m_Condition.notify_one();

	if (m_Thread.joinable())
		m_Thread.join();
}

HRESULT CDeviceWatcher::Start(const DeviceChangeFn &fn)
{
	m_fn=fn;

	CM_NOTIFY_FILTER Filter={};
	Filter.cbSize=sizeof(Filter);
	Filter.FilterType=CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
	Filter.u.DeviceInterface.ClassGuid=GUID_DEVINTERFACE_WPD;

	CONFIGRET cr=CM_Register_Notification(&Filter,this,OnNotification,&m_hNotification);

	if (cr!=CR_SUCCESS)
	{
		m_hNotification=NULL;
		return HRESULT_FROM_WIN32(CM_MapCrToWin32Err(cr,ERROR_GEN_FAILURE));
	}

	m_Thread=std::thread(&CDeviceWatcher::ThreadProc,this);

	return S_OK;
}

/* Called by Windows on a thread of its own. It only passes the change on to the thread of the watcher. */
DWORD CALLBACK CDeviceWatcher::OnNotification(HCMNOTIFICATION,PVOID pContext,CM_NOTIFY_ACTION Action,
	PCM_NOTIFY_EVENT_DATA pEventData,DWORD)
{
	if (Action!=CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL && Action!=CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL)
		return ERROR_SUCCESS;

	CDeviceWatcher *pWatcher=static_cast<CDeviceWatcher *>(pContext);

	try
	{
		std::lock_guard<std::mutex> Lock(pWatcher->m_Mutex);
		pWatcher->m_Changes.push_back({pEventData->u.DeviceInterface.SymbolicLink,
			Action==CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL});
	}
	catch (...)
	{
	}

	pWatcher->m_Condition.notify_one();

	return ERROR_SUCCESS;
}

void CDeviceWatcher::ThreadProc()
{
	HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);
	size_t uRetry=0;

	for (;;)
	{
		std::vector<DeviceChange_t> Changes;

		{
			std::unique_lock<std::mutex> Lock(m_Mutex);
			auto Woken=[this] { return m_bStop || !m_Changes.empty(); };

			if (uRetry<ARRAYSIZE(RETRY_DELAYS))
				m_Condition.wait_for(Lock,std::chrono::milliseconds(RETRY_DELAYS[uRetry]),Woken);
			else
				m_Condition.wait(Lock,Woken);

			if (m_bStop)
				break;

			Changes.swap(m_Changes);
		}

		uRetry=Changes.empty() ? uRetry+1 : 0;

		try
		{
			m_fn(Changes);
		}
		catch (...)
		{
		}
	}

	if (SUCCEEDED(hr))
		CoUninitialize();
}
