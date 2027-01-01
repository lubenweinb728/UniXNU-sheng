// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <assert.h>
#include "../../firmware/ShengChargePkg/ChargeMode.h"
#define MODE(s) charge_mode(s, sizeof(s))

int main(void)
{
    assert(MODE("foo androidboot.mode=charger\tbar") == ModeCharger);
    assert(MODE("androidboot.mode=charger") == ModeCharger);
    assert(MODE("xandroidboot.mode=charger") == ModeMissing);
    assert(MODE("androidboot.mode=charger2") == ModeOther);
    assert(MODE("androidboot.mode=charger androidboot.mode=normal") == ModeOther);
    assert(MODE("androidboot.mode=recovery") == ModeOther);
    assert(MODE("x\0androidboot.mode=charger") == ModeOther);
    assert(charge_mode("androidboot.mode=charger", 24) == ModeOther);
    assert(charge_mode(0, 0) == ModeMissing);
    for (int off = -1; off <= 1; ++off)
        for (int cable = -1; cable <= 1; ++cable) {
            assert(!charge_wait(ModeOther, off, cable));
            assert(charge_wait(ModeMissing, off, cable) == (off == 1 && cable == 1));
            assert(charge_wait(ModeCharger, off, cable) == (cable != 0));
        }
}
