/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Minimal ZX279131 Denali indexed/PIO read backend.
 * Compile-check workflow builds this file as an isolated AArch64 object.
 *
 * Register semantics follow the upstream Denali controller driver. This is
 * intentionally read-only at the NAND level: no erase/program operations are
 * implemented here. Controller timing and ECC configuration are inherited
 * from the vendor boot chain and are not reprogrammed.
 */
#include "hw.h"
#include "denali_hw.h"

#define DENALI_REG_BASE       0x01000000UL
#define DENALI_HOST_BASE      0x01080000UL
#define DENALI_INDEX_CTRL     0x00U
#define DENALI_INDEX_DATA     0x10U

#define DENALI_MAP01          (1U << 26)
#define DENALI_MAP11          (3U << 26)
#define DENALI_MAP11_CMD      (DENALI_MAP11 | 0U)
#define DENALI_MAP11_ADDR     (DENALI_MAP11 | 1U)
#define DENALI_MAP11_DATA     (DENALI_MAP11 | 2U)

#define DENALI_DEVICE_RESET   0x000U
#define DENALI_PAGES_PER_BLOCK 0x150U
#define DENALI_DEVICE_MAIN_AREA_SIZE 0x170U
#define DENALI_DEVICE_SPARE_AREA_SIZE 0x180U
#define DENALI_SPARE_AREA_SKIP_BYTES 0x230U
#define DENALI_REVISION       0x370U
#define DENALI_FEATURES       0x3f0U
#define DENALI_INTR_STATUS0   0x410U
#define DENALI_ECC_COR_INFO0   0x650U
#define DENALI_ECC_COR_INFO_MAX_ERRORS 0x7fU
#define DENALI_ECC_COR_INFO_UNCOR_ERR  (1U << 7)

#define DENALI_FEATURE_ECC_MAX_ERR  (0x0fU << 2)
#define DENALI_FEATURE_INDEX_ADDR   (1U << 11)

#define DENALI_INTR_ECC_UNCOR_ERR   (1U << 0)
#define DENALI_INTR_ECC_ERR         (1U << 1)
#define DENALI_INTR_TIMEOUT         (1U << 3)
#define DENALI_INTR_PROGRAM_FAIL    (1U << 4)
#define DENALI_INTR_ERASE_FAIL      (1U << 5)
#define DENALI_INTR_LOAD_COMP       (1U << 6)
#define DENALI_INTR_PROGRAM_COMP    (1U << 7)
#define DENALI_INTR_ERASE_COMP      (1U << 8)
#define DENALI_INTR_INT_ACT         (1U << 12)
#define DENALI_INTR_PAGE_XFER_INC   (1U << 15)
#define DENALI_INTR_ERASED_PAGE     (1U << 16)

#define NAND_CMD_READ0              0x00U
#define NAND_CMD_READSTART          0x30U
#define NAND_CMD_RNDOUT             0x05U
#define NAND_CMD_RNDOUTSTART        0xe0U
#define NAND_CMD_READID             0x90U

#define DENALI_TIMEOUT_US           1000000U
#define DENALI_PAGE_BYTES           2048U

static uint32_t denali_reg_read(uint32_t offset)
{
    return mmio_r32(DENALI_REG_BASE + offset);
}

static uint32_t denali_host_read(uint32_t index)
{
    mmio_w32(DENALI_HOST_BASE + DENALI_INDEX_CTRL, index);
    __asm__ volatile("dsb sy" ::: "memory");
    return mmio_r32(DENALI_HOST_BASE + DENALI_INDEX_DATA);
}

static void denali_host_write(uint32_t index, uint32_t value)
{
    mmio_w32(DENALI_HOST_BASE + DENALI_INDEX_CTRL, index);
    __asm__ volatile("dsb sy" ::: "memory");
    mmio_w32(DENALI_HOST_BASE + DENALI_INDEX_DATA, value);
    __asm__ volatile("dsb sy" ::: "memory");
}

static int denali_wait_status(uint32_t mask, uint32_t *status_out)
{
    uint32_t elapsed = 0;
    uint32_t status;

    while (elapsed < DENALI_TIMEOUT_US) {
        status = denali_reg_read(DENALI_INTR_STATUS0);
        if (status & mask) {
            /* Denali interrupt status bits are write-one-to-clear. */
            mmio_w32(DENALI_REG_BASE + DENALI_INTR_STATUS0, status);
            __asm__ volatile("dsb sy" ::: "memory");
            if (status_out)
                *status_out = status;
            if (status & DENALI_INTR_TIMEOUT)
                return -1;
            return 0;
        }
        udelay(1);
        elapsed++;
    }

    if (status_out)
        *status_out = denali_reg_read(DENALI_INTR_STATUS0);
    return -1;
}

static void denali_clear_status(void)
{
    uint32_t status = denali_reg_read(DENALI_INTR_STATUS0);
    if (status)
        mmio_w32(DENALI_REG_BASE + DENALI_INTR_STATUS0, status);
    __asm__ volatile("dsb sy" ::: "memory");
}

static void denali_cmd(uint8_t command)
{
    denali_host_write(DENALI_MAP11_CMD, command);
}

static void denali_addr(uint8_t address)
{
    denali_host_write(DENALI_MAP11_ADDR, address);
}

/* HX3: 2KiB page, four BCH4/512 steps, seven ECC bytes per step. */
#define DENALI_OOB_BYTES          64U
#define DENALI_ECC_STEP_BYTES     512U
#define DENALI_ECC_STEPS          4U
#define DENALI_ECC_BYTES_PER_STEP 7U
#define DENALI_ECC_STRENGTH       4U
#define DENALI_OOB_ECC_OFFSET     2U

static int denali_read_oob(uint32_t page, uint8_t oob[DENALI_OOB_BYTES])
{
    uint32_t status = 0, i;

    denali_clear_status();
    denali_cmd(NAND_CMD_READ0);
    denali_addr(0x00U);
    denali_addr(0x00U);
    denali_addr((uint8_t)page);
    denali_addr((uint8_t)(page >> 8));
    denali_addr((uint8_t)(page >> 16));
    denali_cmd(NAND_CMD_READSTART);
    if (denali_wait_status(DENALI_INTR_INT_ACT, &status) != 0)
        return -1;

    /* Column 2048 is the first OOB byte on this 2KiB-page NAND. */
    denali_cmd(NAND_CMD_RNDOUT);
    denali_addr(0x00U);
    denali_addr(0x08U);
    denali_cmd(NAND_CMD_RNDOUTSTART);
    for (i = 0; i < DENALI_OOB_BYTES; i++)
        oob[i] = (uint8_t)denali_host_read(DENALI_MAP11_DATA);
    return 0;
}

static unsigned int denali_count_zero_bits(const uint8_t *buf, uint32_t len)
{
    uint32_t i;
    unsigned int zeros = 0;

    for (i = 0; i < len; i++) {
        uint8_t v = (uint8_t)~buf[i];
        v = (uint8_t)(v - ((v >> 1) & 0x55U));
        v = (uint8_t)((v & 0x33U) + ((v >> 2) & 0x33U));
        zeros += (unsigned int)((v + (v >> 4)) & 0x0fU);
    }
    return zeros;
}

/*
 * ECC_COR_INFO.UNCOR_ERR is page-wide and does not identify the failing
 * sector. Apply the Linux NAND erased-chunk fallback to all four sectors:
 * count zero bits in 512 data bytes plus that sector's seven ECC bytes.
 */
static int denali_recover_erased_sectors(uint32_t page,
                                         uint8_t data[DENALI_PAGE_BYTES],
                                         uint32_t ecc_cor)
{
    uint8_t oob[DENALI_OOB_BYTES];
    uint32_t step;
    int recovered = 0;

    if (denali_read_oob(page, oob) != 0) {
        bprintf("[Denali] OOB read failed during erased-page check page=%u\\n", page);
        return -1;
    }

    for (step = 0; step < DENALI_ECC_STEPS; step++) {
        uint32_t ecc_off = DENALI_OOB_ECC_OFFSET +
                           step * DENALI_ECC_BYTES_PER_STEP;
        unsigned int flips;

        flips = denali_count_zero_bits(data + step * DENALI_ECC_STEP_BYTES,
                                       DENALI_ECC_STEP_BYTES);
        flips += denali_count_zero_bits(oob + ecc_off,
                                        DENALI_ECC_BYTES_PER_STEP);
        if (flips > DENALI_ECC_STRENGTH) {
            bprintf("[Denali] real ECC failure page=%u sector=%u "
                    "ECC_COR_INFO=0x%02x erased_bits=%u\\n",
                    page, step, ecc_cor & 0xffU, flips);
            return -1;
        }

        for (uint32_t i = 0; i < DENALI_ECC_STEP_BYTES; i++)
            data[step * DENALI_ECC_STEP_BYTES + i] = 0xffU;

        if (flips) {
            bprintf("[Denali] erased sector recovered page=%u sector=%u "
                    "bitflips=%u\\n", page, step, flips);
            recovered++;
        }
    }
    return recovered;
}

int denali_hw_probe(struct denali_hw_info *info)
{
    uint32_t features;
    uint32_t ecc_enable, ecc_correction, ecc_step, ecc_blocks;

    if (!info)
        return -1;

    features = denali_reg_read(DENALI_FEATURES);
    if (!(features & DENALI_FEATURE_INDEX_ADDR)) {
        bprintf("[Denali] unsupported direct-address mode, FEATURES=0x%08x\n",
                features);
        return -1;
    }

    info->features = features;
    info->revision_raw = denali_reg_read(DENALI_REVISION);
    info->main_area_size = denali_reg_read(DENALI_DEVICE_MAIN_AREA_SIZE) & 0xffffU;
    info->spare_area_size = denali_reg_read(DENALI_DEVICE_SPARE_AREA_SIZE) & 0xffffU;
    info->pages_per_block = denali_reg_read(DENALI_PAGES_PER_BLOCK) & 0xffffU;
    info->spare_skip_bytes = denali_reg_read(DENALI_SPARE_AREA_SKIP_BYTES) & 0x3fU;
    ecc_enable = denali_reg_read(0x0e0U);
    ecc_correction = denali_reg_read(0x1b0U);
    ecc_step = denali_reg_read(0x6b0U);
    ecc_blocks = denali_reg_read(0x6d0U);
    info->indexed = 1U;
    info->bank = 0U;

    bprintf("[Denali] FEATURES=0x%08x REVISION(raw)=0x%08x\n",
            info->features, info->revision_raw);
    bprintf("[Denali] page=%u spare=%u pages/block=%u spare-skip=%u bank=%u\n",
            info->main_area_size, info->spare_area_size,
            info->pages_per_block, info->spare_skip_bytes, info->bank);
    bprintf("[Denali] ECC_ENABLE=0x%08x ECC_CORRECTION=0x%08x DATA_BLOCK_SIZE=%u NUM_DATA_BLOCKS=%u\n",
            ecc_enable, ecc_correction, ecc_step, ecc_blocks);

    /*
     * Do not reset the controller or rewrite timing/ECC/WRITE_PROTECT here.
     * The vendor boot chain already initialized this controller.
     */
    if (info->main_area_size != DENALI_PAGE_BYTES ||
        info->pages_per_block != 64U) {
        bprintf("[Denali] geometry mismatch; read path disabled\n");
        return -1;
    }

    return 0;
}

int denali_hw_read_id(uint8_t id[8])
{
    uint32_t i;

    if (!id)
        return -1;

    denali_clear_status();
    denali_cmd(NAND_CMD_READID);
    denali_addr(0x00U);

    /* The NAND bus is x8: MAP11 data reads return one byte per cycle. */
    for (i = 0; i < 8U; i++)
        id[i] = (uint8_t)denali_host_read(DENALI_MAP11_DATA);
    return 0;
}

int denali_hw_read_page(uint32_t page, uint8_t data[DENALI_PAGE_BYTES])
{
    uint32_t i, ready_status = 0, xfer_status = 0;
    uint32_t index, ecc_cor, max_errors;

    if (!data || page >= 0x01000000U)
        return -1;

    denali_clear_status();

    /* Match the ZX279131 Denali driver's READ0 + column/row cycle order. */
    denali_cmd(NAND_CMD_READ0);
    denali_addr(0x00U);
    denali_addr(0x00U);
    denali_addr((uint8_t)page);
    denali_addr((uint8_t)(page >> 8));
    denali_addr((uint8_t)(page >> 16));
    denali_cmd(NAND_CMD_READSTART);

    if (denali_wait_status(DENALI_INTR_INT_ACT, &ready_status) != 0) {
        bprintf("[Denali] read-ready timeout page=%u irq=0x%08x\n", page, ready_status);
        return -1;
    }

    index = DENALI_MAP01 | page;
    for (i = 0; i < DENALI_PAGE_BYTES / 4U; i++) {
        uint32_t value = denali_host_read(index);
        data[i * 4U + 0U] = (uint8_t)value;
        data[i * 4U + 1U] = (uint8_t)(value >> 8);
        data[i * 4U + 2U] = (uint8_t)(value >> 16);
        data[i * 4U + 3U] = (uint8_t)(value >> 24);
    }

    if (denali_wait_status(DENALI_INTR_PAGE_XFER_INC, &xfer_status) != 0) {
        bprintf("[Denali] page-transfer timeout page=%u irq=0x%08x\n",
                page, xfer_status);
        return -1;
    }

    if ((ready_status | xfer_status) & DENALI_INTR_ERASED_PAGE) {
        for (i = 0; i < DENALI_PAGE_BYTES; i++)
            data[i] = 0xffU;
        return 0;
    }

    /*
     * ZX279131's vendor Denali front-end uses ECC_COR_INFO (bank 0) for
     * hardware correction status. Correctable errors are already fixed by
     * the controller; only an uncorrectable summary is fatal.
     */
    ecc_cor = denali_reg_read(DENALI_ECC_COR_INFO0) & 0xffU;
    if (ecc_cor & DENALI_ECC_COR_INFO_UNCOR_ERR) {
        int recovered;

        bprintf("[Denali] ECC_COR_INFO uncorrectable page=%u "
                "ECC_COR_INFO=0x%02x irq=0x%08x; checking erased chunks\\n",
                page, ecc_cor, ready_status | xfer_status);
        recovered = denali_recover_erased_sectors(page, data, ecc_cor);
        if (recovered < 0)
            return -2;
        return 0;
    }

    max_errors = ecc_cor & DENALI_ECC_COR_INFO_MAX_ERRORS;
    if (max_errors)
        bprintf("[Denali] corrected page=%u max_bitflips=%u\n", page, max_errors);

    return 0;
}

/*
 * Read the two-byte BBM area reserved by the HX3 Denali configuration
 * (SPARE_AREA_SKIP_BYTES=2). Follow the controller driver's random-output
 * column sequence; this routine never changes timing, ECC or write registers.
 */
int denali_hw_read_bad_marker(uint32_t page, uint8_t marker[2])
{
    uint32_t status = 0;

    if (!marker || page >= 0x01000000U)
        return -1;

    denali_clear_status();
    denali_cmd(NAND_CMD_READ0);
    denali_addr(0x00U);
    denali_addr(0x00U);
    denali_addr((uint8_t)page);
    denali_addr((uint8_t)(page >> 8));
    denali_addr((uint8_t)(page >> 16));
    denali_cmd(NAND_CMD_READSTART);

    if (denali_wait_status(DENALI_INTR_INT_ACT, &status) != 0)
        return -1;

    /* NAND random-output at column 2048: first two OOB marker bytes. */
    denali_cmd(NAND_CMD_RNDOUT);
    denali_addr(0x00U);
    denali_addr(0x08U);
    denali_cmd(NAND_CMD_RNDOUTSTART);

    marker[0] = (uint8_t)denali_host_read(DENALI_MAP11_DATA);
    marker[1] = (uint8_t)denali_host_read(DENALI_MAP11_DATA);
    return 0;
}
