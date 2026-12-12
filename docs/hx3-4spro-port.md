# HX3-4sPro / ZX279131 port status

This directory documents the target-specific port of ZTE HX3-4sPro. The
existing BootWeb implementation was originally written for an F7610U-class
SPI-NAND board and must not be run on the HX3-4sPro.

## Confirmed board data

- SoC: ZTE ZX279131, Cortex-A53, 512 MiB RAM.
- NAND: parallel SLC NAND, 256 MiB total.
- Geometry observed on the device: 2048-byte data page, 64-byte OOB,
  64 pages per 128 KiB erase block, 2048 physical blocks.
- Controller: Denali, indexed addressing, PIO mode, Bank 0.
- DTB node: `/soc/nand@01080000`, compatible `denali,denali-nand-dt`.
- Denali register window: `0x01000000`, size `0x80000`.
- NAND host/data aperture: `0x01080000`, size `0x80000`.
- IRQ: SPI 35. The bare-metal backend polls status and does not depend on the
  Linux IRQ subsystem.
- Preserve the NAND timing registers initialized by the vendor boot chain;
  do not blindly reinitialize timing values.

The physical partition table is encoded in `bootweb/hx3_layout.h`. It is
based on the device's observed `/proc/mtd` offsets and sizes and covers
exactly 0x10000000 bytes.

## Mandatory write policy

| mtd | Name | Policy |
|---:|---|---|
| 0 | u-boot | Never erase/program. U-Boot executable must remain untouched. |
| 1 | parameter tags | No generic erase/program. Only a format-aware updater for the reserved environment/boot field may eventually write. |
| 2 | kernel0 | Firmware-handler-only. |
| 3 | middleware | Preserve. |
| 4 | usercfg | Preserve. |
| 5 | kernel1 | Firmware-handler-only. |
| 6 | others | Preserve. |
| 7 | wlan | Preserve calibration/configuration. |
| 8 | phoneapp | Preserve until its image format is understood. |
| 9 | osgi | Preserve until its image format is understood. |
| 10 | plugin_data | Preserve. |
| 11 | osgi1 | Preserve until its image format is understood. |
| 12 | phoneapp1 | Preserve until its image format is understood. |
| 13 | GN25L95_datas | Preserve calibration data. |

### U-Boot environment window inside mtd1

The user confirmed the original port author's layout. The range
`0x000C0000..0x00100000` is relative to the beginning of mtd1:

- mtd1-relative offset: `0x000C0000`
- size: `0x00040000` (256 KiB)
- physical NAND range: `0x002C0000..0x00300000` (end exclusive)
- intended variables: `bootcmd` and the `.flags=bootcmd:sr` protection entry.

This reservation is represented by `HX3_UBOOT_ENV_*` constants and the
`hx3_uboot_env_contains()` bounds helper. The helper is not an I/O
authorization and no environment writer is implemented yet.

Important discrepancy: earlier inspection of this device reported erased
(0xff) contents at mtd1-relative `0x000c0000`. Therefore the author's
layout identifies where the environment is intended to live, but does not
prove a valid environment is currently present on this particular unit.
Before any write, we must identify the actual U-Boot environment encoding,
CRC, any redundant-copy scheme, environment size semantics, and NAND bad-block
handling. Do not create a new environment or erase this window just because
the reserved range is known.

The parameter-tags partition is otherwise not generally writable. Existing
device observations show ARM64 code at mtd1-relative offsets 0x10000 and
0x20000, strings/data at 0x40000, and erased (all 0xff) contents at the
inspected offsets 0x60000, 0x80000, and 0xa0000. The 0xc0000 range is
reserved for the environment according to the original author's layout, but
was also observed erased in the inspected dump. The `TAGH0201` backup header
has not yet been fully decoded into an on-flash record map.

Never erase all of mtd1 to change a boot flag. mtd0 is permanently excluded
from every BootWeb write path.

## Denali backend progress

- `bootweb/denali_hw.h` defines a separate target backend API.
- `bootweb/denali_hw.c` implements indexed register access, a polled status
  wait path, controller geometry inspection, NAND READID cycles, and a
  2 KiB PIO page-read path.
- The backend does not reset the controller, change NAND timings, change ECC
  configuration, alter write protection, erase blocks, or program pages.
- The PIO page transfer uses MAP01; command/address cycles use MAP11.
- This code is not yet wired into the legacy `hw.c`, `main.c`, or
  `ubi_flash.c`. It is a bring-up component, not a flashable BootWeb image.

## Implementation sequence

1. Keep the F7610 SPI-NAND driver and F7610 partition/state logic out of the
   HX3 target build.
2. Validate the new Denali read backend's compile and hardware bring-up
   independently before adding any destructive operation.
3. Implement bad-block discovery and raw OOB access; fail closed on uncertain
   ECC/status results.
4. Decode and validate the U-Boot environment format in the reserved mtd1
   window. Only then add a dedicated environment-field updater for
   `bootcmd` and its `.flags=bootcmd:sr` guard.
5. Add separately validated kernel0/kernel1 firmware handlers and an explicit
   slot-selection sequence. Never write mtd0.
6. Wire the HX3 target into a separate build and link layout only after the
   Denali backend and memory/linker layout are complete.

## Current safety status

`hx3_layout.h` is metadata and policy only. `denali_hw.c` currently provides
a limited read/diagnostic path only. The current `hw.c`, `main.c`, and
`ubi_flash.c` are still the legacy F7610-oriented implementation. In
particular, the legacy hardware path uses SPIFC/SPI-NAND commands and must not
be built or executed on the HX3-4sPro. No HX3 flashable image is produced by
these commits.
