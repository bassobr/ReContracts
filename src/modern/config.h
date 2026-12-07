#pragma once
#include <cstdint>

// Central configuration for the modern paths. Every key is documented once here; values are read from
// ReContracts.ini (or --config), validated/clamped and logged. The game's own options stay in HitmanContracts.ini.
//
// A key is either an integer (clamped to min/max) or text. Dynamic key families (Pad_*, Menu_*) are passed through
// unchanged; unknown keys are logged once and otherwise left alone.

void ConfigInit();                 // parse the command line, load/validate the INI, log the effective values
void ConfigDump();                 // one line per known key (also used by --dump-config)
const char* ConfigPath();          // absolute path of ReContracts.ini (or --config)
bool ConfigSafeMode();             // --safe-mode: all modern paths use their original/default behaviour

// All known keys, for tools and documentation. Returned arrays are static.
struct ConfigKeyInfo {
    const char* key;
    const char* type;        // "int" or "text"
    const char* defaultText; // as written in the INI
    int minimum, maximum;    // int keys only
    const char* description;
    const char* scope;       // "start", "restart" or "live"
};
unsigned ConfigKeyCount();
const ConfigKeyInfo& ConfigKeyAt(unsigned index);
