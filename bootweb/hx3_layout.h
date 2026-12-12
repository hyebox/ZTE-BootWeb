/* SPDX-License-Identifier: GPL-2.0 */
/*
 * HX3-4sPro / ZX279131 physical NAND layout.
 *
 * Geometry and offsets are taken from the device's observed /proc/mtd table.
 * This file is metadata only: it does not implement NAND I/O.
 *
 * Safety policy:
 *   - mtd0 (U-Boot executable): NEVER writable by BootWeb.
 *   - mtd1 (parameter tags): no generic erase/program. A future dedicated
 *     updater may touch only a validated U-Boot environment/boot field.
 *   - All other partitions default to protected until a target-specific
 *     image format and update procedure have been explicitly implemented.
 */
#ifndef HX3_LAYOUT_H
#define HX3_LAYOUT_H

#include <stdint.h>
#include <stddef.h>

#define HX3_NAND_TOTAL_SIZE       0x10000000U
#define HX3_NAND_PAGE_SIZE        2048U
#define HX3_NAND_OOB_SIZE         64U
#define HX3_NAND_PAGES_PER_BLOCK  64U
#define HX3_NAND_BLOCK_SIZE       0x00020000U
#define HX3_NAND_TOTAL_BLOCKS     2048U

#define HX3_MTD_COUNT             14U

/*
 * Original port author's U-Boot environment layout, confirmed by the user:
 * offsets below are relative to the beginning of mtd1 (parameter tags).
 *
 * mtd1-relative: [0x000c0000, 0x00100000), size 0x40000 (256 KiB).
 * NAND physical: [0x002c0000, 0x00300000).
 *
 * This is a reserved layout declaration, NOT proof that a valid environment
 * currently exists there. Earlier device inspection saw erased bytes at
 * mtd1+0x000c0000. Do not initialize or overwrite it until the actual U-Boot
 * environment format, CRC, redundancy and NAND/OOB handling are verified.
 */
#define HX3_UBOOT_ENV_MTD             1U
#define HX3_UBOOT_ENV_OFFSET_MTD1     0x000c0000U
#define HX3_UBOOT_ENV_SIZE            0x00040000U
#define HX3_UBOOT_ENV_END_MTD1        0x00100000U
#define HX3_UBOOT_ENV_PHYS_OFFSET     0x002c0000U
#define HX3_UBOOT_ENV_PHYS_END        0x00300000U

enum hx3_partition_id {
    HX3_MTD_UBOOT = 0,
    HX3_MTD_PARAMETER_TAGS,
    HX3_MTD_KERNEL0,
    HX3_MTD_MIDDLEWARE,
    HX3_MTD_USERCFG,
    HX3_MTD_KERNEL1,
    HX3_MTD_OTHERS,
    HX3_MTD_WLAN,
    HX3_MTD_PHONEAPP,
    HX3_MTD_OSGI,
    HX3_MTD_PLUGIN_DATA,
    HX3_MTD_OSGI1,
    HX3_MTD_PHONEAPP1,
    HX3_MTD_GN25L95_DATA
};

enum hx3_write_policy {
    HX3_WRITE_NEVER = 0,
    /* Not generally writable: only a dedicated validated field update. */
    HX3_WRITE_BOOT_FLAGS_ONLY,
    /* Firmware slot payload; enabled only by an explicit image handler. */
    HX3_WRITE_FIRMWARE_HANDLER_ONLY
};

struct hx3_partition {
    const char *name;
    uint32_t offset;
    uint32_t size;
    enum hx3_write_policy policy;
};

static const struct hx3_partition hx3_partitions[HX3_MTD_COUNT] = {
    { "u-boot",         0x00000000U, 0x00200000U, HX3_WRITE_NEVER },
    { "parameter tags", 0x00200000U, 0x00400000U, HX3_WRITE_BOOT_FLAGS_ONLY },
    { "kernel0",        0x00600000U, 0x02000000U, HX3_WRITE_FIRMWARE_HANDLER_ONLY },
    { "middleware",     0x02600000U, 0x00400000U, HX3_WRITE_NEVER },
    { "usercfg",        0x02a00000U, 0x00800000U, HX3_WRITE_NEVER },
    { "kernel1",        0x03200000U, 0x02000000U, HX3_WRITE_FIRMWARE_HANDLER_ONLY },
    { "others",         0x05200000U, 0x00600000U, HX3_WRITE_NEVER },
    { "wlan",           0x05800000U, 0x00400000U, HX3_WRITE_NEVER },
    { "phoneapp",       0x05c00000U, 0x00200000U, HX3_WRITE_NEVER },
    { "osgi",           0x05e00000U, 0x01e00000U, HX3_WRITE_NEVER },
    { "plugin_data",    0x07c00000U, 0x06300000U, HX3_WRITE_NEVER },
    { "osgi1",          0x0df00000U, 0x01e00000U, HX3_WRITE_NEVER },
    { "phoneapp1",      0x0fd00000U, 0x00200000U, HX3_WRITE_NEVER },
    { "GN25L95_datas",  0x0ff00000U, 0x00100000U, HX3_WRITE_NEVER }
};

/* Reject overflow and any request crossing a partition boundary. */
static inline int hx3_partition_contains(unsigned int id,
                                         uint32_t offset, uint32_t length)
{
    const struct hx3_partition *p;

    if (id >= HX3_MTD_COUNT || length == 0U)
        return 0;
    p = &hx3_partitions[id];
    if (offset > p->size || length > p->size - offset)
        return 0;
    return 1;
}

/*
 * Check a range expressed as an mtd1-relative offset. This helper only
 * identifies the reserved environment window; it does not authorize I/O.
 */
static inline int hx3_uboot_env_contains(uint32_t offset, uint32_t length)
{
    if (length == 0U || offset < HX3_UBOOT_ENV_OFFSET_MTD1 ||
        offset > HX3_UBOOT_ENV_END_MTD1)
        return 0;
    return length <= HX3_UBOOT_ENV_END_MTD1 - offset;
}

/*
 * A generic page writer must never use this predicate as authorization.
 * Kernel slots can only be written by their explicit image handlers.
 */
static inline int hx3_requires_firmware_handler(unsigned int id)
{
    return id < HX3_MTD_COUNT &&
           hx3_partitions[id].policy == HX3_WRITE_FIRMWARE_HANDLER_ONLY;
}

#endif /* HX3_LAYOUT_H */
