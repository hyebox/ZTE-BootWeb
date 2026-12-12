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

## Denali backend and original BootWeb integration

- The original application body is retained: `main.c`, `eth_httpd.c`,
  `webui.h`, and the UBI/FIT management source remain in the HX3 build.
  The network server and WebUI have not been rewritten.
- `hw.c` has a separate `CONFIG_HX3_4SPRO` branch. The original F7610
  SPIFC/SPI-NAND implementation remains available in the non-HX3 build.
- The HX3 branch uses the observed 14-entry `/proc/mtd` map from
  `hx3_layout.h`; the layout header is the single source of partition
  names, offsets and sizes.
- `denali_hw.c` implements indexed register access, polled status waits,
  READID, 2 KiB PIO reads, the ZX279131 `ECC_COR_INFO` summary and the
  two-byte OOB BBM read sequence. It follows the register/column conventions
  in the HX3 bring-up Denali driver.
- The probe logs the inherited ECC registers and geometry. It does not reset
  the controller or rewrite timing, ECC, write-protect or clock registers.
- The HX3 NAND API currently supports read-only page access and factory
  bad-block marker checks. Erase/program always return failure.

## HX3 build verification

The separate `make hx3-check` target compiles the original BootWeb sources
with `CONFIG_HX3_4SPRO`, adds `denali_hw.c`, and links
`bootweb-hx3.elf`. GitHub Actions has successfully linked the original
WebUI/server and the HX3 Denali backend together. This is a compile/link
check only; the Denali page/OOB sequences still require UART testing on the
actual board before the ELF can be packaged for RAM boot.

## Current safety status

- `mtd0` is never writable.
- `mtd1` parameter tags and its reserved environment window are never
  modified; `uboot_env_ensure_order()` is disabled for HX3.
- Legacy F7610 state storage and its old physical offsets are disabled.
- The legacy 1612-block UBI scanner does not run on HX3. UBI rebuild,
  FIT loading/flashing and BootWeb self-update return a clear failure until
  the real HX3 firmware/slot layout is identified.
- Kernel0/kernel1 remain firmware-handler-only in the metadata; no handler
  currently writes either slot. Calibration and data partitions remain
  protected.
- No HX3 flashable image is produced yet. Do not flash or boot an artifact
  until the first hardware RAM-boot test validates UART, Denali ID, ECC
  register values, page reads, OOB BBM reads, and the unchanged Ethernet
  server path.
