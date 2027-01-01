// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef SHENG_CHARGE_MODE_H
#define SHENG_CHARGE_MODE_H

enum charge_mode { ModeMissing, ModeCharger, ModeOther };

// Only accept a single, complete argument in a terminated FDT string.
// Explicit modes, including recovery and fastboot, take priority over AC.
static inline enum charge_mode charge_mode(const char *args, int size)
{
    const char key[] = "androidboot.mode=";
    const char value[] = "charger";
    enum charge_mode mode = ModeMissing;
    if (!args || size <= 0) return ModeMissing;
    if (args[size - 1] != 0) return ModeOther;
    int i = 0;
    while (i < size - 1) {
        if (args[i] == ' ' || args[i] == '\t') { ++i; continue; }
        int start = i;
        while (i < size - 1 && args[i] != ' ' && args[i] != '\t') {
            if (!args[i] || args[i] == '"' || args[i] == '\'') return ModeOther;
            ++i;
        }
        int j = 0;
        while (start < i && key[j] && args[start] == key[j]) { ++start; ++j; }
        if (key[j]) continue;
        if (mode != ModeMissing) return ModeOther;
        j = 0;
        while (start < i && value[j] && args[start] == value[j]) { ++start; ++j; }
        if (start != i || value[j]) return ModeOther;
        mode = ModeCharger;
    }
    return mode;
}

static inline int charge_wait(enum charge_mode mode, int offmode, int present)
{
    if (mode == ModeOther || present == 0) return 0;
    return mode == ModeCharger || (offmode == 1 && present == 1);
}
#endif
