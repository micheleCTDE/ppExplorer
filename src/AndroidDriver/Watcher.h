#ifndef ANDROIDWATCHER_INCLUDED
#define ANDROIDWATCHER_INCLUDED

/* A portable device that was plugged in or pulled out, by the ID that Windows gives it. */
struct DeviceChange_t
{
	std::wstring	strPnpId;
	bool			bArrival;
};

typedef std::function<void(const std::vector<DeviceChange_t> &)> DeviceChangeFn;

/* Waits for portable devices to come and go. The function is called on a thread of the watcher, in the multithreaded
apartment: once for the changes themselves, and then a few more times with no changes, since a phone that has just been plugged
in may not open at once. It is also called like that a few times after Start(). */
class CDeviceWatcher
{
public:

	CDeviceWatcher() = default;

	/* Must not be called from DllMain or from the function, since it waits for the thread. */
	~CDeviceWatcher();

	/* Only to be called once. */
	HRESULT	Start(const DeviceChangeFn &fn);

private:

	static DWORD CALLBACK OnNotification(HCMNOTIFICATION hNotification,PVOID pContext,CM_NOTIFY_ACTION Action,
		PCM_NOTIFY_EVENT_DATA pEventData,DWORD dwEventDataSize);
	void	ThreadProc();

	DeviceChangeFn				m_fn;
	HCMNOTIFICATION				m_hNotification=NULL;

	/* Guards the two members below. */
	std::mutex					m_Mutex;
	std::condition_variable		m_Condition;
	std::vector<DeviceChange_t>	m_Changes;
	bool						m_bStop=false;

	std::thread					m_Thread;
};

#endif
