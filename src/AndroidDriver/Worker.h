#ifndef ANDROIDWORKER_INCLUDED
#define ANDROIDWORKER_INCLUDED

/* A thread that runs one task at a time, in the multithreaded apartment. A phone handles one request at a time, so each device
has one of these, and the callers (which are in apartments of their own) wait their turn. */
class CWorker
{
public:

	CWorker() :
		m_Thread(&CWorker::ThreadProc,this)
	{
	}

	/* Must not be called from DllMain, since it waits for the thread. */
	~CWorker()
	{
		{
			std::lock_guard<std::mutex> Lock(m_Mutex);
			m_bStop=true;
		}

		m_Condition.notify_one();
		m_Thread.join();
	}

	/* Runs a task on the thread, and waits for it. Must not be called from the thread itself. */
	HRESULT Run(const std::function<HRESULT()> &Task)
	{
		std::packaged_task<HRESULT()> Packaged(Task);
		std::future<HRESULT> Result=Packaged.get_future();

		{
			std::lock_guard<std::mutex> Lock(m_Mutex);
			m_Tasks.push_back(std::move(Packaged));
		}

		m_Condition.notify_one();

		/* Throws anything that the task threw. */
		return Result.get();
	}

private:

	void ThreadProc()
	{
		HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);

		for (;;)
		{
			std::packaged_task<HRESULT()> Task;

			{
				std::unique_lock<std::mutex> Lock(m_Mutex);
				m_Condition.wait(Lock,[this] { return m_bStop || !m_Tasks.empty(); });

				if (m_Tasks.empty())
					break;

				Task=std::move(m_Tasks.front());
				m_Tasks.pop_front();
			}

			Task();
		}

		if (SUCCEEDED(hr))
			CoUninitialize();
	}

	std::mutex									m_Mutex;
	std::condition_variable						m_Condition;
	std::deque<std::packaged_task<HRESULT()>>	m_Tasks;
	bool										m_bStop=false;

	/* Last, so that the rest exists before the thread starts. */
	std::thread									m_Thread;
};

#endif
