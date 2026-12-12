CROSS_COMPILE ?= aarch64-linux-gnu-
ifeq ($(origin CC),default)
CC := $(CROSS_COMPILE)gcc
endif
OBJCOPY := $(CROSS_COMPILE)objcopy
LINUX_CC ?= $(CC)

CFLAGS := -Os -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie \
	-mstrict-align -mgeneral-regs-only -ffixed-x18 -Wall -Wextra -Werror
LDFLAGS := -nostdlib -static -Wl,--no-warn-rwx-segments -T bootweb.ld

SRCS_C := hw.c ubi_flash.c eth_httpd.c main.c
OBJS := start.o $(SRCS_C:.c=.o)

# HX3 target keeps the original BootWeb application and swaps only the NAND
# backend. Destructive NAND operations remain fail-closed in this stage.
HX3_CFLAGS := $(CFLAGS) -DCONFIG_HX3_4SPRO
HX3_SRCS_C := hw.c ubi_flash.c eth_httpd.c main.c denali_hw.c
HX3_OBJS := start.hx3.o $(HX3_SRCS_C:.c=.hx3.o)

all: bootweb.uImage ctl/zx_bootweb_ctl ctl/zx_bootweb_ctl_ponwrt

%.o: %.c hw.h webui.h
	$(CC) $(CFLAGS) -c $< -o $@

start.o: start.S
	$(CC) $(CFLAGS) -c $< -o $@

bootweb.elf: $(OBJS) bootweb.ld
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $@

%.hx3.o: %.c hw.h webui.h
	$(CC) $(HX3_CFLAGS) -c $< -o $@

start.hx3.o: start.S
	$(CC) $(HX3_CFLAGS) -c $< -o $@

bootweb-hx3.elf: $(HX3_OBJS) bootweb.ld
	$(CC) $(HX3_CFLAGS) $(HX3_OBJS) $(LDFLAGS) -o $@

hx3-check: bootweb-hx3.elf
	$(CROSS_COMPILE)size bootweb-hx3.elf
	$(CROSS_COMPILE)nm bootweb-hx3.elf | grep -q " bootweb_main"
	$(CROSS_COMPILE)nm bootweb-hx3.elf | grep -q " bootweb_server_run"
	$(CROSS_COMPILE)nm bootweb-hx3.elf | grep -q " denali_hw_probe"

bootweb-hx3.bin: bootweb-hx3.elf
	$(OBJCOPY) -O binary $< $@

bootweb-hx3-ramtest.uImage: bootweb-hx3.bin mkimage_standalone.py
	python3 mkimage_standalone.py $< $@ 0x8f000000 "HX3-4sPro RAM test"

hx3-ramtest: bootweb-hx3-ramtest.uImage
	sha256sum bootweb-hx3-ramtest.uImage
	ls -lh bootweb-hx3-ramtest.uImage

bootweb.bin: bootweb.elf
	$(OBJCOPY) -O binary $< $@

bootweb.uImage: bootweb.bin mkimage_standalone.py
	python3 mkimage_standalone.py bootweb.bin $@ 0x8f000000

ctl/zx_bootweb_ctl: ctl/zx_bootweb_ctl.c
	$(LINUX_CC) -Os -s -static -Wall -Wextra -Werror $< -o $@

ctl/zx_bootweb_ctl_ponwrt: ctl/zx_bootweb_ctl.c
	$(LINUX_CC) -DPONWRT_FIRMWARE -Os -s -static -Wall -Wextra -Werror $< -o $@

clean:
	rm -f *.o *.elf *.bin bootweb.uImage ctl/zx_bootweb_ctl ctl/zx_bootweb_ctl_ponwrt

.PHONY: all clean hx3-check hx3-ramtest
