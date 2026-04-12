#pragma once
#include <windows.h>

long SendServiceStopCommand();
bool SendLaunchRequestToService(DWORD sessionId, bool hidden);