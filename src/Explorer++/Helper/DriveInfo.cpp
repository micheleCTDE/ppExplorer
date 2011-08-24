/******************************************************************
 *
 * Project: Helper
 * File: DriveInfo.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Provides a set of drive information functions.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "Helper.h"
#include "FileOperations.h"
#include "Macros.h"

LONG GetClusterSize(TCHAR *Drive)
{
	DWORD SectorsPerCluster, BytesPerSector;
	GetDiskFreeSpace(Drive,&SectorsPerCluster,&BytesPerSector,NULL,NULL);
	return BytesPerSector * SectorsPerCluster;
}

LONG GetSectorSize(TCHAR *Drive)
{
	DWORD BytesPerSector;
	GetDiskFreeSpace(Drive,NULL,&BytesPerSector,NULL,NULL);
	return BytesPerSector;
}

TCHAR GetFirstDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex)
{
	if (!ulUnitmask)
	{
		iBitIndex=-1;
		return '\0';
	}

	iBitIndex=0;
	ULONG ulMask=ulUnitmask;
	while (!(ulMask & 0x1))
	{
		ulMask>>=1;
		iBitIndex++;
	}
	return (TCHAR)('A'+iBitIndex);
}

TCHAR GetNextDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex)
{
	if (!ulUnitmask || iBitIndex<0)
	{
		iBitIndex=-1;
		return '\0';
	}

	iBitIndex++;
	ULONG ulMask=ulUnitmask;
	for (int i=0; i<iBitIndex; i++)
		ulMask>>=1;
	if (!ulMask)
	{
		iBitIndex=-1;
		return '\0';
	}

	while (!(ulMask & 0x1))
	{
		ulMask>>=1;
		iBitIndex++;
	}
	return (TCHAR)('A'+iBitIndex);
}
