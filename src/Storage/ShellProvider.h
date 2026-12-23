#ifndef SHELLPROVIDER_INCLUDED
#define SHELLPROVIDER_INCLUDED

#include "Storage.h"

/* The provider for disks and network shares. It does what the application has always done with them: deletes, renames, copies and
moves go through the shell, so that the Recycle Bin and the shell's own dialogs keep working.

A path is "C:", "C:\folder\file" or, for the network, "\\server\share\folder". Folders with no path of this kind (Control Panel,
libraries and so on) are not handled here.

Change events are raised for the operations done through the provider. Changes made by other programs are not watched.

The calling thread must have initialised COM, in a single threaded apartment. */
namespace NStorage
{
	/* hwndOwner owns the progress and error dialogs of the shell. Without a window nothing is shown, and a delete that would
	lose an item meant for the Recycle Bin is refused. */
	HRESULT	CreateShellProvider(HWND hwndOwner,IStorageProvider **ppProvider);
}

#endif
