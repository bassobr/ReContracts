// ReContractsConfig: a small command-line editor for ReContracts.ini. It uses the same key table as the game, so a
// value written here is validated exactly like a value read at start. Works beside ReContracts.exe (or use --config).
#include "configedit.h"
#include "log.h"
#include "modern/config.h"
#include "modern/modern.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
void Help() {
    printf("ReContractsConfig - edit ReContracts.ini\n"
           "  --path                 print the ini path\n"
           "  --list                 list keys: key  value  default  type  description\n"
           "  --set KEY VALUE        set one key (validated against the schema)\n"
           "  --preset NAME          original | remaster | deck | ultrawide\n"
           "  --config FILE          use FILE instead of ReContracts.ini beside the program\n");
}

bool Report(bool ok, const char* error) {
    if (!ok) printf("%s\n", error);
    return ok;
}
}  // namespace

int main(int argc, char** argv) {
    LogSetFile("ReContractsConfig.log");  // (never overwrite the game's ReContracts.log)
    ConfigInit();
    if (argc <= 1) {
        Help();
        return 0;
    }
    int result = 0;
    for (int i = 1; i < argc; ++i) {
        if (!_stricmp(argv[i], "--help") || !_stricmp(argv[i], "-h")) {
            Help();
        } else if (!_stricmp(argv[i], "--path")) {
            printf("%s\n", ConfigPath());
        } else if (!_stricmp(argv[i], "--list") || !_stricmp(argv[i], "--dump")) {
            printf("path: %s\n", ConfigPath());
            for (unsigned k = 0; k < ConfigKeyCount(); ++k) {
                const ConfigKeyInfo& info = ConfigKeyAt(k);
                char value[128] = "";
                if (!strcmp(info.type, "int")) {
                    snprintf(value, sizeof value, "%d", ModernSetting(info.key, atoi(info.defaultText)));
                } else {
                    ModernSettingText(info.key, value, sizeof value);
                }
                printf("%-24s %-16s default=%-10s %-5s %s\n", info.key, *value ? value : "(empty)", info.defaultText,
                       info.type, info.description);
            }
        } else if (!_stricmp(argv[i], "--set") && i + 2 < argc) {
            char error[256];
            if (!Report(ConfigEditSet(argv[i + 1], argv[i + 2], error, sizeof error), error)) result = 1;
            i += 2;
        } else if (!_stricmp(argv[i], "--preset") && i + 1 < argc) {
            char error[256];
            if (!Report(ConfigEditPreset(argv[i + 1], error, sizeof error), error)) result = 1;
            ++i;
        } else if (!_stricmp(argv[i], "--config") && i + 1 < argc) {
            // ConfigInit already parsed --config from the full command line; nothing to do here.
            ++i;
        } else {
            printf("unknown argument: %s\n", argv[i]);
            result = 1;
        }
    }
    return result;
}
