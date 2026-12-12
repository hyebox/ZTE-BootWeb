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
- IRQ: SPI 35. The bare-metal implementation will poll status and will not
  depend on the Linux IRQ subsystem.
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

The parameter-tags partition is intentionally not marked generally writable.
The device's boot flag is to be changed by parsing the TAGH record, validating
its structure/checksum, changing only the identified flag field, updating the
required checksum, and preserving all unrelated bytes. The exact field offset
and checksum algorithm must be established from the complete tag format before
the writer is implemented. Never erase all of mtd1 to change a boot flag.

## Implementation sequence

1. Keep the F7610 SPI-NAND driver and F7610 partition/state logic out of the
   HX3 target build.
2. Add the Denali indexed-register and PIO backend using the ZX279131 register
   map. The Linux Denali driver is a reference for register semantics only;
   Linux MTD/IRQ/DMA code cannot be linked into this standalone image.
3. Implement read, bad-block discovery, erase, page program, and read-back
   verification against the Denali backend. A failed read/status check must
   fail closed.
4. Add a format-aware parameter-tag boot-flag updater. It must never call the
   generic partition erase/program path.
5. Add separately validated kernel0/kernel1 firmware handlers and an explicit
   slot-selection sequence. Never write mtd0.
6. Wire the HX3 target into the build only after the Denali backend and
   memory/linker layout are complete.

## Current safety status

`hx3_layout.h` is metadata and policy only; it does not perform NAND I/O.
The current `hw.c`, `main.c`, and `ubi_flash.c` are still the legacy
F7610-oriented implementation. In particular, the legacy hardware path uses
SPIFC/SPI-NAND commands and must not be built or executed on the HX3-4sPro.
No HX3 flashable image is produced by this change.
