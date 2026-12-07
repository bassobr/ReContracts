#pragma once

// Appends one line to ReContracts.log next to the game executable.
void Log(const char* fmt, ...);
// Use another file name (e.g. ReContractsConfig.log in the config tool) or "" to disable logging.
void LogSetFile(const char* name);
