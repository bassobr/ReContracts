#pragma once

// Editing ReContracts.ini with the mod's own key table (ReContractsConfig on the command line, ReContractsSettings in
// a window): a text value is checked as the mod reads it at start, an integer clamped to its range.

// One key set; false with the reason in `error` (an unknown key, an invalid text, no integer, not writable).
bool ConfigEditSet(const char* key, const char* value, char* error, unsigned size);
// A preset written (original | remaster | deck | ultrawide); false for an unknown name or a failed write.
bool ConfigEditPreset(const char* name, char* error, unsigned size);
// The values a key takes, for a chooser (nullptr-terminated; "" the original / unset), else nullptr: free input.
const char* const* ConfigEditChoices(const char* key);
