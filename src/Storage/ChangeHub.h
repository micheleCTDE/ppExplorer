#ifndef CHANGEHUB_INCLUDED
#define CHANGEHUB_INCLUDED

#include <mutex>
#include <vector>
#include "Storage.h"

namespace NStorage
{
	/* The one place that the views of the application listen for changes. It is registered with each provider and passes every
	change on to its subscribers. Events arrive on the thread that raised them. */
	class CChangeHub : public IChangeSink
	{
	public:

		void	Subscribe(IChangeSink *pSink);
		void	Unsubscribe(IChangeSink *pSink);

		void	OnChange(LPCWSTR pszProviderId,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath) override;

	private:

		/* Recursive, so that a subscriber can unsubscribe from inside OnChange(). */
		std::recursive_mutex		m_Mutex;
		std::vector<IChangeSink *>	m_Sinks;
	};
}

#endif
