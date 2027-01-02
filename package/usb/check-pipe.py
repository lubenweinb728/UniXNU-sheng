#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise the actual DP mux and host recovery code with fake MMIO."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).with_name('QcomDwc3.cpp').read_text()
def section(start, end):
    pos = src.index(start)
    return src[pos:src.index(end, pos)]

test = r'''
#include <cassert>
#include <cstdint>
struct Region { volatile uint32_t *va; };
uint32_t scratch[4], phy[3072], gcc[65536], native_usb_stats[64];
Region gScratch{scratch}, gQmpPhy{phy}, gGcc{gcc};
bool gDpModeActive, gDpFourLane, gDpReverse, gUsbSsDisabled, gHostNub;
bool gSuperSpeed=true, initOK=true, retimerOK=true, locked=false;
int gPhyMuxLock=1, gCoreRole=2, kRoleHost=2;
enum { kQmpComMode=0, kQmpComReset=4, kQmpComPower=8, kQmpComSwi=12,
       kQmpComTypec=16, kQmpComResetOvrd=28, kQmpStatus=0x1c14 };
void barrier() {}
void IOSleep(int) {}
void IOLockLock(int) { assert(!locked); locked=true; }
void IOLockUnlock(int) { assert(locked); locked=false; }
bool mapRegion(Region&, int, int) { return false; }
bool branch(int) { return true; }
bool rcg(int,int) { return true; }
bool retimerInit(bool, bool host) { assert(locked && host); return retimerOK; }
bool qmpInit(bool) { assert(locked && !gDpModeActive && !gHostNub); return initOK; }
'''
test += section('void selectUtmiClock()', 'void vbusOverride(')
test += section('static uint32_t gPipePending', '    if (gCoreRole == role) return;')
test += '    assert(role == gCoreRole);\n}\n'
test += section('extern "C" int qcom_qmp_set_dp_mode(bool dpActive', 'extern "C" void qcom_dwc3_host_load(int result)')
test += r'''
int main() {
    auto &cfg = scratch[2];
    cfg=4;
    setCoreRole(2);
    assert(!gPipeRestored && cfg==4);
    auto dp=[](bool enabled, bool four) {
        assert(qcom_qmp_set_dp_mode(enabled, four, false)==0 && !locked);
    };
    dp(true,true);
    setCoreRole(2);
    assert(cfg==13 && !gPipeRestored);
    dp(false,false);
    assert(gPipePending && cfg==13);
    gHostNub=true; setCoreRole(2); gHostNub=false;
    gUsbSsDisabled=true; setCoreRole(2); gUsbSsDisabled=false;
    assert(cfg==13 && !gPipeRestored);
    setCoreRole(2);
    assert(cfg==4 && gPipeRestored==1 && !gPipePending && !gPipeReinit);
    setCoreRole(2);
    assert(gPipeRestored==1);
    dp(true,false); setCoreRole(2); dp(false,false);
    assert(!gPipePending && cfg==4);
    dp(true,true); dp(false,false);
    phy[kQmpStatus/4]=64; initOK=false; setCoreRole(2);
    assert(cfg==13 && gPipePending && gPipeFailed==1 && !gSuperSpeed);
    initOK=true; setCoreRole(2);
    assert(cfg==4 && gPipeReinit==2 && gSuperSpeed && !gPipePending);
    phy[kQmpStatus/4]=0; cfg=0x10d; setCoreRole(2);
    assert(cfg==4 && !locked && gPipeRestored==3);
}
'''
with tempfile.TemporaryDirectory() as td:
    exe = Path(td)/'check'
    subprocess.run(['c++','-std=c++17','-Wall','-Werror','-x','c++','-o',exe,'-'],input=test,text=True,check=True)
    subprocess.run([exe],check=True)
print('PASS DP4 exit, unchanged host role, active host guard, USB2-only, DP2, failed PHY and retry')
