/* SPDX-License-Identifier: GPL-2.0 */
#ifndef BOOTWEB_DENALI_HW_H
#define BOOTWEB_DENALI_HW_H

#include <stdint.h>
#include <stddef.h>

/*
 * ZX279131 Denali rev 5.x, indexed addressing, PIO, bank 0.
 * The API exposes diagnostics, corrected main-page reads and OOB BBM marker reads.
 * No timing, reset, ECC, write-protect, or NAND write registers are changed.
 */
struct denali_hw_info {
    uint32_t features;
    uint32_t revision_raw;
    uint32_t main_area_size;
    uint32_t spare_area_size;
    uint32_t pages_per_block;
    uint32_t spare_skip_bytes;
    uint8_t indexed;
    uint8_t bank;
};

int denali_hw_probe(struct denali_hw_info *info);
int denali_hw_read_id(uint8_t id[8]);
int denali_hw_read_page(uint32_t page, uint8_t data[2048]);
int denali_hw_read_bad_marker(uint32_t page, uint8_t marker[2]);

#endif
