// SPDX-License-Identifier: GPL-3.0-or-later
// FixSomeBits UVPConvert - entry points of the command line and the GUI mode
// Copyright (c) 2026 Markus Debus
#pragma once

#include <filesystem>
#include <vector>

namespace fsb {

#ifdef _WIN32
// Command line mode; argv as passed to wmain (argv[0] = program).
int RunCli(int argc, wchar_t** argv);

// Graphical user interface, optionally with files to load.
int RunGui(const std::vector<std::filesystem::path>& files);
#endif

} // namespace fsb
