#pragma once

// Unhandled-exception filter: writes a minidump next to the program (CrashDump=1) and optionally shows a message box
// (CrashDialog=1). Self-test faults are left to the test harness, which reports them itself.
void InstallCrashHandler();
