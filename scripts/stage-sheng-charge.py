#!/usr/bin/env python3
"""Stage the board DSC and constructor in the EDK II workspace."""
import os
import shutil
from pathlib import Path

device = Path(__file__).resolve().parents[1]
uefi = Path(os.environ["UNIXNU_UEFI"]).resolve()
target = uefi / "Build/ShengChargePkg"
target.mkdir(parents=True, exist_ok=True)
for name in ("Sheng.dsc", "ShengCharge.inf", "ChargeMode.h", "ShengCharge.c"):
    shutil.copyfile(device / "firmware/ShengChargePkg" / name, target / name)
shutil.copyfile(uefi / "Platforms/Xiaomi/shengPkg/Include/ShengBootGuard.h", target / "ShengBootGuard.h")
shutil.copyfile(device / "package/BootResetCore.h", target / "BootResetCore.h")
