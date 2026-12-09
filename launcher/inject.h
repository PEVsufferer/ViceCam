#pragma once

#include <Windows.h>

#include <string>
#include <vector>

namespace vcl {

// ViceCam.asi next to ViceCamLauncher.exe.
std::wstring DefaultDllPath();

// Starts the game suspended, loads the DLL into it, then lets it run (ViceCam is in
// place before the game creates its swap chain). The game's folder is the working dir.
bool LaunchWithDll(const std::wstring& exePath, const std::wstring& args, const std::wstring& dllPath,
    DWORD& pid, std::wstring& message);

// Loads the DLL into a running process (refuses when it is already loaded there).
bool InjectIntoProcess(DWORD pid, const std::wstring& dllPath, std::wstring& message);

struct ProcessEntry {
    DWORD pid;
    std::wstring name;
};
// Running processes sorted by name (system idle/system and this launcher excluded).
std::vector<ProcessEntry> ListProcesses();

} // namespace vcl
