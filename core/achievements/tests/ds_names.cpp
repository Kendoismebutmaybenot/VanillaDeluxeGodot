// The names of the variables, for reports of the test programs. The game itself has only the addresses.
#include <stdio.h>
#include <string.h>
#include <vector>
#include "../ds_map.h"

extern "C" const char ds_names[];        // ds_names.S, written by build.py: one after the other, in the order of the table, each ends with 0
extern "C" const uint32_t ds_entry_count;

const char *ds_name_of(uint32_t address, char *out, int size) {
    uint32_t entry, offset;
    int overlay;
    const int found = ds_entry_of(address, &entry, &offset, &overlay);
    if (!found) return snprintf(out, size, "%08x", address), out;
    static std::vector<const char *> names;
    if (names.empty())
        for (const char *p = ds_names; names.size() < ds_entry_count; p += strlen(p) + 1) names.push_back(p);
    char module[16] = "always";
    if (overlay >= 0) snprintf(module, sizeof module, "ov%d", overlay);
    if (found == 2) snprintf(out, size, "unnamed %08x (%s)", address, module);
    else snprintf(out, size, "%s+%x (%s)", names[entry], offset, module);
    return out;
}
