/* SPDX-License-Identifier: GPL-2.0 */
/*
 * First-stage HX3-4sPro standalone entry.
 *
 * This image is intentionally diagnostic-only: it proves the U-Boot
 * standalone entry, UART, timer and Denali identification path. It does not
 * initialize the legacy F7610U Ethernet/SPI-NAND stack and performs no NAND
 * erase/program operations.
 */
#include "hw.h"
#include "denali_hw.h"

static uint32_t g_bootm_magic_once = 0x4f4e4345U;

int bootweb_main(int argc, char *const argv[])
{
    struct denali_hw_info info;
    uint8_t id[8];
    int rc;

    (void)argc;
    (void)argv;

    /* U-Boot 2016.01 invokes standalone images once as FAKE_GO, then GO. */
    if (g_bootm_magic_once != 0x4f4e4345U)
        return 0;
    g_bootm_magic_once = 0U;

    timer_init();
    bprintf("\n\n[HX3-BootWeb] ZX279131 standalone image started\n");
    bprintf("[HX3-BootWeb] U-Boot RAM entry is alive; no U-Boot/NAND writes\n");

    rc = denali_hw_probe(&info);
    if (rc != 0) {
        bprintf("[HX3-BootWeb] Denali probe failed; stopping safely\n");
        for (;;)
            ;
    }

    rc = denali_hw_read_id(id);
    if (rc != 0) {
        bprintf("[HX3-BootWeb] NAND READID failed; stopping safely\n");
        for (;;)
            ;
    }

    bprintf("[HX3-BootWeb] NAND ID:");
    for (unsigned int i = 0; i < 8U; i++)
        bprintf(" %02x", id[i]);
    bprintf("\n");

    bprintf("[HX3-BootWeb] Geometry: main=%u spare=%u pages/block=%u skip=%u\n",
            info.main_area_size, info.spare_area_size,
            info.pages_per_block, info.spare_skip_bytes);
    bprintf("[HX3-BootWeb] Diagnostic stage complete. Ethernet/HTTP and NAND "
            "write paths are not enabled in this image.\n");

    for (;;)
        ;
    return 0;
}
