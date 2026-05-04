#pragma once
#include <windows.h>

bool InitProcessManager();
void CleanupProcessManager();
void LaunchClientInSession(DWORD sessionId, bool hidden = true);
void LaunchInAllActiveSessions();