// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - program entry (Windows): one EXE for GUI and command line
// Copyright (c) 2026 Markus Debus
//
// The program is built as a console application so that cmd and PowerShell wait
// for it and receive its output and exit code. The manifest sets the console
// allocation policy "detached" (Windows 11 24H2 / Server 2025 and later), so a
// start from Explorer opens no console window. On older Windows the console that
// was created only for this process is released again before the GUI starts.
//
// Mode selection:
//   no arguments                       -> GUI
//   --gui [files]                      -> GUI with these files
//   any option (-x, --xyz, /?)         -> command line
//   output redirected (pipe or file)   -> command line
//   started from an existing console   -> command line
//   otherwise (files only, e.g. dropped onto the program icon) -> GUI

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cwchar>
#include <filesystem>
#include <vector>

#include "app.h"

namespace {

bool IsRedirected(DWORD stdHandle) {
    HANDLE h = GetStdHandle(stdHandle);
    if (h == nullptr || h == INVALID_HANDLE_VALUE) return false;
    const DWORD type = GetFileType(h);
    return type == FILE_TYPE_PIPE || type == FILE_TYPE_DISK;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    DWORD pids[2];
    const DWORD consoleProcesses = GetConsoleProcessList(pids, 2); // 0 = no console
    const bool sharedConsole = consoleProcesses > 1;

    bool gui = (argc <= 1);
    int firstFile = 1;
    if (argc > 1 && std::wcscmp(argv[1], L"--gui") == 0) {
        gui = true;
        firstFile = 2;
    }
    if (!gui) {
        bool option = false;
        for (int i = 1; i < argc; ++i)
            if (argv[i][0] == L'-' || std::wcscmp(argv[i], L"/?") == 0) option = true;
        const bool redirected = IsRedirected(STD_OUTPUT_HANDLE) || IsRedirected(STD_ERROR_HANDLE);
        if (option || redirected || sharedConsole) return fsb::RunCli(argc, argv);
        gui = true;
    }

    // Release a console that exists only for this process (older Windows, Explorer start).
    if (consoleProcesses == 1) FreeConsole();

    std::vector<std::filesystem::path> files;
    for (int i = firstFile; i < argc; ++i) files.emplace_back(argv[i]);
    return fsb::RunGui(files);
}
