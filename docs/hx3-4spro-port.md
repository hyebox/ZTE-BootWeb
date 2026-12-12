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
| 1 | parameter tags | Only a dedicated boot-flag field updater may write; no generic erase/program API. |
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

The parameter-tags partition is intentionally not generally writable. Existing
device observations show ARM64 code at mtd1-relative offsets 0x10000 and
0x20000, strings/data at 0x40000, and erased (all 0xff) contents at the
inspected offsets 0x60000, 0x80000, 0xa0000, 0xc0000, 0xe0000, and 0x100000.
The `TAGH0201` backup header has not yet been fully decoded into an on-flash
record map. No boot-flag offset or checksum algorithm is confirmed.

Therefore the boot-flag writer is NOT implemented. It must first identify the
actual record structure, validate its length/version/checksum, and prove the
target field. It must then update only that field while preserving all
unrelated bytes. Never erase all of mtd1 to change a boot flag.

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
4. Add a format-aware parameter-tag boot-flag updater only after the on-flash
   record and checksum are proven.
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
