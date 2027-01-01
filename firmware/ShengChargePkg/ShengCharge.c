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

#include <Library/BaseLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/UefiLib.h>

STATIC INT32 ConfigMode = -1;


STATIC UINT64
Address (CONST VOID *Fdt, INT32 Node, CONST CHAR8 *Key)
{
  INT32 Size;
  CONST VOID *P = FdtGetProp (Fdt, Node, Key, &Size);
  if (!P) return 0;
  if (Size == 4) return Fdt32ToCpu (ReadUnaligned32 (P));
  if (Size == 8) return Fdt64ToCpu (ReadUnaligned64 (P));
  return 0;
}

// The Android v4 vendor ramdisk is separate from the embedded UniXNU FAT.
// Read only a bounded, checksummed bootconfig tail in mapped system RAM.
STATIC INT32
Config (CONST VOID *Fdt, INT32 Node)
{
  UINT64 Start = Address (Fdt, Node, "linux,initrd-start");
  UINT64 End = Address (Fdt, Node, "linux,initrd-end");
  EFI_GCD_MEMORY_SPACE_DESCRIPTOR D;
  if (!Start || End <= Start || End - Start < 20 || End - Start > SIZE_512MB) return -2;
  if (EFI_ERROR (gDS->GetMemorySpaceDescriptor (End - 1, &D)) ||
      D.GcdMemoryType != EfiGcdMemoryTypeSystemMemory || D.BaseAddress > End - 20 ||
      (D.Attributes & EFI_MEMORY_RP)) return -3;
  CONST UINT8 *Tail = (CONST UINT8 *)(UINTN)(End - 20);
  if (CompareMem (Tail + 8, "#BOOTCONFIG\n", 12)) return -4;
  UINT32 Size = ReadUnaligned32 ((CONST UINT32 *)Tail);
  if (!Size || Size > SIZE_64KB || Size > End - 20 - Start ||
      Size > End - 20 - D.BaseAddress) return -5;
  CONST UINT8 *Text = Tail - Size;
  UINT32 Sum = 0;
  for (UINT32 I = 0; I < Size; ++I) Sum += Text[I];
  if (Sum != ReadUnaligned32 ((CONST UINT32 *)(Tail + 4))) return -6;
  while (Size && !Text[Size-1]) --Size;
  return parse_mode ((CONST CHAR8 *)Text, Size, 1);
}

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
  ConfigMode = Config (Fdt, Node);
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
  BOOLEAN Skip = EFI_ERROR (gBS->HandleProtocol (Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Loaded)) ||
      !Loaded->LoadOptions || Loaded->LoadOptionsSize != sizeof (Marker) ||
      CompareMem (Loaded->LoadOptions, Marker, sizeof (Marker));

  enum charge_mode Mode = BootMode ();
  enum charge_mode ArgsMode = Mode;
  if (ConfigMode == ModeOther || (Mode == ModeMissing && ConfigMode == ModeCharger))
    Mode = (enum charge_mode)ConfigMode;
  EFI_CHARGER_EX_PROTOCOL *Ex = NULL;
  int Off = -1;
  BOOLEAN Value = FALSE;
  if (EFI_ERROR (gBS->LocateProtocol (&gChargerExProtocolGuid, NULL, (VOID **)&Ex)) ||
      !Ex || Ex->Revision < CHARGER_EX_REVISION) Ex = NULL;
  if (Ex && Ex->IsOffModeCharging && Ex->IsOffModeCharging (&Value) == EFI_SUCCESS)
    Off = Value != FALSE;
  int Cable = Present (Ex);
  DEBUG ((DEBUG_ERROR, "SHENGCHARGE: mode=%d off=%d cable=%d\n", Mode, Off, Cable));
  BOOLEAN Wait = !Skip && charge_wait (Mode, Off, Cable) && System->ConIn;
  if (System->ConOut) {
    System->ConOut->ClearScreen (System->ConOut);
    Print (L"Sheng CHG2  args=%d cfg=%d off=%d cable=%d skip=%d wait=%d\r\n",
           ArgsMode, ConfigMode, Off, Cable, Skip, Wait);
    if (!Wait) gBS->Stall (5000000);
  }
  if (!Wait) return EFI_SUCCESS;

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
