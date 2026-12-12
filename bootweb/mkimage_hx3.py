#!/usr/bin/env python3
"""Wrap an HX3 AArch64 standalone payload in a U-Boot legacy uImage."""
import struct
import sys
import zlib

IH_MAGIC = 0x27051956
IH_OS_U_BOOT = 17
IH_ARCH_ARM64 = 22
IH_TYPE_STANDALONE = 1
IH_COMP_NONE = 0


def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <in.bin> <out.uImage>")
        return 2
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    if not data:
        raise SystemExit("empty payload")
    addr = 0x8F000000
    name = b"ZTE HX3-4sPro BootWeb".ljust(32, b"\0")[:32]
    fields = (IH_MAGIC, 0, 0, len(data), addr, addr,
              zlib.crc32(data) & 0xffffffff,
              IH_OS_U_BOOT, IH_ARCH_ARM64, IH_TYPE_STANDALONE,
              IH_COMP_NONE, name)
    raw = struct.pack(">IIIIIIIBBBB32s", *fields)
    fields = (IH_MAGIC, zlib.crc32(raw) & 0xffffffff, 0, len(data),
              addr, addr, zlib.crc32(data) & 0xffffffff,
              IH_OS_U_BOOT, IH_ARCH_ARM64, IH_TYPE_STANDALONE,
              IH_COMP_NONE, name)
    header = struct.pack(">IIIIIIIBBBB32s", *fields)
    with open(sys.argv[2], "wb") as f:
        f.write(header)
        f.write(data)
    print(f"Created {sys.argv[2]}: payload={len(data)} total={len(data)+64}")


if __name__ == "__main__":
    main()
