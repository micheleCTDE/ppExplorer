#ifndef STORAGELOCATION_INCLUDED
#define STORAGELOCATION_INCLUDED

#include <string>

namespace NStorage
{
	/* Where something is: the provider that holds it, and its path there (see Storage.h). A location without a provider is
	empty, which is used for places that are only known to the shell (Control Panel, libraries and so on). */
	struct Location_t
	{
		std::wstring	strProvider;
		std::wstring	strPath;

		bool IsEmpty() const
		{
			return strProvider.empty();
		}
	};
}

#endif
