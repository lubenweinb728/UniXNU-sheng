// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <PiDxe.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/FdtLib.h>
#include <Library/HobLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/EFIChargerEx.h>
#include "ShengBootGuard.h"
#include "ChargeMode.h"

STATIC enum charge_mode
BootMode (VOID)
{
  EFI_HOB_GUID_TYPE *Hob = GetFirstGuidHob (&gSiliciumEntryArgHobGuid);
  if (Hob == NULL || GET_GUID_HOB_DATA_SIZE (Hob) < sizeof (UINT64)) return ModeMissing;
  CONST VOID *Fdt = (CONST VOID *)(UINTN)*(UINT64 *)GET_GUID_HOB_DATA (Hob);
  if (!Fdt || ((UINTN)Fdt & 3) || FdtCheckHeader (Fdt)) return ModeMissing;
  INT32 Node = FdtPathOffset (Fdt, "/chosen");
  if (Node < 0) return ModeMissing;
  INT32 Size = 0;
  CONST CHAR8 *Args = FdtGetProp (Fdt, Node, "bootargs", &Size);
  return charge_mode (Args, Size);
}

STATIC int
Present (EFI_CHARGER_EX_PROTOCOL *Ex)
{
  BOOLEAN Value = FALSE;
  if (!Ex || !Ex->GetChargerPresence ||
      Ex->GetChargerPresence (&Value) != EFI_SUCCESS) return -1;
  return Value != FALSE;
}

// Only the UniXNU firmware boot option has this marker. Leave external
// application launches and recovery media alone.
EFI_STATUS EFIAPI
ShengChargeEntry (EFI_HANDLE Image, EFI_SYSTEM_TABLE *System)
{
  STATIC CONST CHAR16 Marker[] = L"unixnu:firmware";
  EFI_LOADED_IMAGE_PROTOCOL *Loaded;
  if (EFI_ERROR (gBS->HandleProtocol (Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Loaded)) ||
      !Loaded->LoadOptions || Loaded->LoadOptionsSize != sizeof (Marker) ||
      CompareMem (Loaded->LoadOptions, Marker, sizeof (Marker))) return EFI_SUCCESS;

  enum charge_mode Mode = BootMode ();
  EFI_CHARGER_EX_PROTOCOL *Ex = NULL;
  int Off = -1;
  BOOLEAN Value = FALSE;
  if (EFI_ERROR (gBS->LocateProtocol (&gChargerExProtocolGuid, NULL, (VOID **)&Ex)) ||
      !Ex || Ex->Revision < CHARGER_EX_REVISION) Ex = NULL;
  if (Ex && Ex->IsOffModeCharging && Ex->IsOffModeCharging (&Value) == EFI_SUCCESS)
    Off = Value != FALSE;
  int Cable = Present (Ex);
  DEBUG ((DEBUG_ERROR, "SHENGCHARGE: mode=%d off=%d cable=%d\n", Mode, Off, Cable));
  if (!charge_wait (Mode, Off, Cable) || !System->ConIn) return EFI_SUCCESS;

  // Renew both watchdogs only while the input loop is making progress.
  // GuardDxe stops its own periodic ping after 180 seconds.
  UINTN Absent = 0;
  if (System->ConOut)
    System->ConOut->OutputString (System->ConOut, L"Charger boot: press Power or Enter to start UniXNU.\r\n");
  for (;;) {
    if (ShengWatchdogCall (BR_WDT_PING, 0, 0) != 0) break;
    gBS->SetWatchdogTimer (300, 0x10001, 0, NULL);
    for (UINTN Tick = 0; Tick < 10; ++Tick) {
      EFI_INPUT_KEY Key;
      EFI_STATUS Status = System->ConIn->ReadKeyStroke (System->ConIn, &Key);
      if (Status == EFI_SUCCESS && Key.UnicodeChar == CHAR_CARRIAGE_RETURN) return EFI_SUCCESS;
      if (EFI_ERROR (Status) && Status != EFI_NOT_READY) return EFI_SUCCESS;
      gBS->Stall (100000);
    }
    Absent = Present (Ex) == 0 ? Absent + 1 : 0;
    if (Absent >= 3) {
      gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
      break;
    }
  }
  return EFI_SUCCESS;
}
