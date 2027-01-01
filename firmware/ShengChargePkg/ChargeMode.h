// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef SHENG_CHARGE_MODE_H
#define SHENG_CHARGE_MODE_H

enum charge_mode { ModeMissing, ModeCharger, ModeOther };

static inline int blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

// Parse one key per bootconfig line, or space-delimited kernel arguments.
// Never interpret text inside another quoted value as a boot mode.
static inline enum charge_mode parse_mode(const char *s, int n, int lines)
{
    const char key[] = "androidboot.mode";
    const char val[] = "charger";
    enum charge_mode mode = ModeMissing;
    int i = 0;
    while (i < n) {
        if (blank(s[i]) || s[i] == '\n') { ++i; continue; }
        int a = i, q = 0;
        while (i < n && s[i] != '\n' && (lines || q || !blank(s[i]))) {
            if (!s[i]) return ModeOther;
            if (!q && (s[i] == '"' || s[i] == 39)) q = s[i];
            else if (q == s[i]) q = 0;
            ++i;
        }
        if (q) return ModeOther;
        int j = 0;
        while (a < i && key[j] && s[a] == key[j]) { ++a; ++j; }
        if (key[j]) continue;
        while (a < i && blank(s[a])) ++a;
        if (a == i || s[a++] != '=') continue;
        if (mode != ModeMissing) return ModeOther;
        while (a < i && blank(s[a])) ++a;
        int end = i;
        while (end > a && blank(s[end-1])) --end;
        if (end-a >= 2 && s[a] == '"' && s[end-1] == '"') { ++a; --end; }
        j = 0;
        while (a < end && val[j] && s[a] == val[j]) { ++a; ++j; }
        if (a != end || val[j]) return ModeOther;
        mode = ModeCharger;
    }
    return mode;
}

static inline enum charge_mode charge_mode(const char *s, int n)
{
    if (!s || n <= 0) return ModeMissing;
    return s[n-1] ? ModeOther : parse_mode(s, n-1, 0);
}

static inline int charge_wait(enum charge_mode mode, int offmode, int present)
{
    if (mode == ModeOther || present == 0) return 0;
    return mode == ModeCharger || (offmode == 1 && present == 1);
}
#endif
