/******************************************************************
 *
 * Project: Helper
 * File: StatusBar.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Provides a degree of abstraction for a status bar.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include <string>
#include "StatusBar.h"


CStatusBar::CStatusBar(HWND hwnd)
{
	m_hwnd = hwnd;
}

CStatusBar::~CStatusBar()
{

}
