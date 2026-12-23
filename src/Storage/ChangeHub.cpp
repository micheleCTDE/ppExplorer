#include "stdafx.h"
#include <algorithm>
#include "ChangeHub.h"

using namespace NStorage;

void CChangeHub::Subscribe(IChangeSink *pSink)
{
	std::lock_guard<std::recursive_mutex> Lock(m_Mutex);
	m_Sinks.push_back(pSink);
}

void CChangeHub::Unsubscribe(IChangeSink *pSink)
{
	std::lock_guard<std::recursive_mutex> Lock(m_Mutex);
	m_Sinks.erase(std::remove(m_Sinks.begin(),m_Sinks.end(),pSink),m_Sinks.end());
}

void CChangeHub::OnChange(LPCWSTR pszProviderId,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath)
{
	std::lock_guard<std::recursive_mutex> Lock(m_Mutex);

	/* A copy, since a subscriber may change the list. */
	std::vector<IChangeSink *> Sinks=m_Sinks;

	for (IChangeSink *pSink : Sinks)
		pSink->OnChange(pszProviderId,Type,pszPath,pszNewPath);
}
