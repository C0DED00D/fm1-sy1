#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# A line-for-line Python port of fm1_open's sdk/Package.cs (MIT: Copyright (c) 2023 Andrey Grigoryev (kagaimiq),
# 2026 M-VAVE; JieLi formats and ciphers from jl-misctools 0a5b12d; see LICENSES/fm1_open-THIRD_PARTY.md), so an
# FM-1 package can be made on Linux without PowerShell or .NET.
#
#   python3 tools/fw_package.py [OUT.fwsc]       (after tools/fw_build.sh; default fw/build/SY1.fwsc)
#
# Reads fw/build/generated/{text,data,ram0_data,cache_ram_data}.bin and product.txt, fm1_open's sdk/tools/pack
# (FM1_OPEN, default third_party/fm1_open), and writes the update package the FM-1's loader installs.
import os
import re
import struct
import sys

AREA, ENTRY_POINT, APP_DATA = 0x4000, 0x02000120, 0x120
FLASH_LIMIT, USER_SIZE, BT_SIZE, MINIMUM_VM = 0xFF000, 536576, 4096, 32768
PUBLIC_CODE = 0x980F


def _crc_table():
    t = []
    for i in range(256):
        v = i << 8
        for _ in range(8):
            v = (v << 1) ^ (0x1021 if v & 0x8000 else 0)
        t.append(v & 0xFFFF)
    return t


CRC_TABLE = _crc_table()


def crc(b, begin, length):
    v = 0
    for i in range(begin, begin + length):
        v = ((v << 8) ^ CRC_TABLE[(v >> 8) ^ b[i]]) & 0xFFFF
    return v


def cipher(b, begin, length, state):
    for i in range(begin, begin + length):
        b[i] ^= state & 0xFF
        state = ((state << 1) ^ (0x1021 if state & 0x8000 else 0)) & 0xFFFF


def round_up(size, alignment):
    return (size + alignment - 1) & -alignment


class Image:
    def __init__(self, size, fill):
        self.b = bytearray([fill]) * size

    def number(self, off, value, width):
        for n in range(width):
            self.b[off + n] = (value >> (8 * n)) & 0xFF

    def copy(self, off, data):
        self.b[off:off + len(data)] = data

    def text(self, off, s):
        self.copy(off, s.encode("ascii"))

    def checksum(self, field, off, size):
        self.number(field, crc(self.b, off, size), 2)

    def record(self, off, name, c, address, size, attributes, last, extra):
        self.b[off:off + 32] = bytes(32)
        self.number(off + 2, c, 2)
        self.number(off + 4, address & 0xFFFFFFFF, 4)
        self.number(off + 8, size & 0xFFFFFFFF, 4)
        self.number(off + 12, attributes, 2)
        self.number(off + 14, last, 2)
        for n in range(16, 32):
            self.b[off + n] = 255
        self.text(off + 16, name)
        self.b[off + 16 + len(name)] = 0
        if extra is not None:
            self.number(off + 28, extra, 4)
        self.checksum(off, off + 2, 30)


def read_resource(directory, name, size):
    b = open(os.path.join(directory, name), "rb").read()
    if len(b) != size:
        raise ValueError("Unexpected FM1 resource: " + name)
    return b


def encode_boot(plain):
    result = bytearray(plain)
    banks = struct.unpack_from("<H", plain, 0)[0]
    if banks < 1 or banks > len(plain) // 16:
        raise ValueError("Invalid boot directory.")
    previous_end = banks * 16
    for i in range(banks):
        header = i * 16
        length = struct.unpack_from("<H", plain, header + 2)[0]
        start = struct.unpack_from("<i", plain, header + 8)[0]
        if (length == 0 or start < previous_end or start > len(plain) - length
                or crc(plain, header, 14) != struct.unpack_from("<H", plain, header + 14)[0]
                or crc(plain, start, length) != struct.unpack_from("<H", plain, header + 12)[0]):
            raise ValueError("Invalid boot bank.")
        cipher(result, header, 16, 65535)
        cipher(result, start, length, 65535)
        previous_end = start + length
    return result


def build_flash(application, directory, end, vm_end):
    boot = read_resource(directory, "uboot.boot", 14488)
    config = read_resource(directory, "boot-config.bin", 721)
    tool = read_resource(directory, "cfg_tool.bin", 383)
    image, settings = Image(end, 255), Image(34 + len(config), 0)
    for bit in range(16):                       # the public image's chipkeybin descriptor
        settings.b[bit] = 16
        settings.b[16 + bit] = 16 ^ (255 if ((PUBLIC_CODE >> bit) & 1) == 0 else 0)
    settings.checksum(32, 0, 32)
    settings.copy(34, config)
    image.copy(0, bytes([0, 0, 0x20, 2, 0x2F, 0x10, 0x4C, 0xC9, 0, 0xF0, 0x0F, 0, 0x10, 0x10, 0xA4, 0xFF,
                         0x4E, 0x5D, 0x0B, 0x41, 0xE0, 0xCD, 0x78, 0x1D, 0xC8, 0x56, 0x41, 0x7F, 0xB3, 0x67, 0xCF, 0x9F]))
    image.checksum(0, 2, 30)
    config_at = 160 + len(boot)
    image.record(32, "uboot.boot", crc(boot, 0, len(boot)), 160, len(boot), 0, 0, None)
    image.record(64, "isd_config.ini", crc(settings.b, 0, len(settings.b)), config_at, len(settings.b), 0x8002, 0, None)
    image.record(96, "app_dir_head", 65535, AREA, 0xFFFFFFFF, 0xFF81, 0, None)
    image.record(128, "key_mac", 65535, FLASH_LIMIT, 4096, 0x0112, 65535, None)
    for p in range(0, 160, 32):
        cipher(image.b, p, 32, 65535)
    image.copy(160, encode_boot(boot))
    image.copy(config_at, settings.b)
    payload_size = APP_DATA + len(application) + len(tool)
    app = AREA + APP_DATA
    image.copy(app, application)
    image.copy(app + len(application), tool)
    image.record(AREA + 32, "app.bin", crc(application, 0, len(application)), APP_DATA, len(application), 0xFF82, 0, None)
    image.record(AREA + 64, "cfg_tool.bin", crc(tool, 0, len(tool)), APP_DATA + len(application), len(tool), 0xFF82, 0, None)
    image.record(AREA + 96, "VM", 65535, end, vm_end - end, 0x8112, 0, MINIMUM_VM)
    image.record(AREA + 128, "PRCT", 65535, 0, end, 0x8292, 0, 0x45444F43)
    image.record(AREA + 160, "BTIF", 65535, vm_end, BT_SIZE, 0x8192, 1, 0x4F545541)
    image.record(AREA, "app_area_head", crc(image.b, AREA + 32, payload_size - 32), ENTRY_POINT, payload_size, 0xFF83, 0, None)
    reserved = AREA + payload_size
    image.record(reserved + 32, "USER", 65535, FLASH_LIMIT - USER_SIZE, USER_SIZE, 0x8192, 1, 0x4F545541)
    image.record(reserved, "EXT_RESERVED", crc(image.b, reserved + 32, 32), 32, 64, 0xFF93, 1, None)
    for p in range(0, payload_size + 64, 32):
        cipher(image.b, AREA + p, min(32, payload_size + 64 - p), PUBLIC_CODE ^ (p >> 2))
    return image


def wrap(flash, loader, product):
    if len(loader) < 1 or len(loader) >= 32768:
        raise ValueError("Invalid FM1 update loader.")
    loader_at = 1024 + round_up(len(flash.b), 32)
    total = loader_at + round_up(len(loader), 32)
    ufw = Image(total, 255)
    ufw.b[0:224] = bytes(224)
    files, names = [flash.b, loader], ["flash.bin", "ota.bin"]
    for i, f in enumerate(files):
        record = 64 + i * 80
        ufw.number(record, 0 if i == 0 else 100, 2)
        ufw.number(record + 2, i, 2)
        ufw.number(record + 4, crc(f, 0, len(f)), 2)
        ufw.number(record + 8, 1024 if i == 0 else loader_at, 4)
        ufw.number(record + 12, len(f), 4)
        ufw.number(record + 16, round_up(len(f), 32), 4)
        ufw.text(record + 64, names[i])
        cipher(ufw.b, record, 80, 65535)
    ufw.number(4, total, 4)
    ufw.number(8, 2, 2)
    ufw.number(10, 4, 2)
    ufw.number(12, 512, 4)
    ufw.text(16, "AC791N")
    ufw.checksum(2, 64, 160)
    ufw.checksum(0, 2, 62)
    cipher(ufw.b, 0, 64, 65535)
    ufw.copy(1024, flash.b)
    ufw.copy(loader_at, loader)
    out = bytearray()
    for source in range(total):
        out.append(ufw.b[source])
        if source < 940 and (source + 1) % 47 == 0:
            index = source // 47
            out.append((ord(product[index]) + index + 1) & 0xFF if index < len(product) else 125)
    return bytes(out)


def create(app, resources, output, user_bytes, product):
    if not product or not re.fullmatch(r"FM-1_8[0-9]{6}", product):
        raise ValueError("Invalid FM1 update identity.")
    if not app or len(app) > FLASH_LIMIT - USER_SIZE - BT_SIZE - MINIMUM_VM - AREA - APP_DATA - 383 - 64 or user_bytes != USER_SIZE:
        raise ValueError("Application does not fit the FM1 layout.")
    image_size = round_up(AREA + APP_DATA + len(app) + 383 + 64, 4096)
    user_at = FLASH_LIMIT - USER_SIZE
    vm_end = user_at - BT_SIZE
    if image_size > vm_end - MINIMUM_VM:
        raise ValueError("Insufficient FM1 settings space.")
    image = build_flash(app, resources, image_size, vm_end)
    package = wrap(image, open(os.path.join(resources, "ota.bin"), "rb").read(), product)
    open(output, "wb").write(package)
    return {"FLASH_BIN_SIZE": image_size, "VM_REAL_SIZE": vm_end - image_size, "user_bytes": USER_SIZE}


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    sdk = os.path.join(os.environ.get("FM1_OPEN", os.path.join(root, "third_party", "fm1_open")), "sdk")
    gen = os.path.join(root, "fw", "build", "generated")
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "fw", "build", "SY1.fwsc"))
    elf = open(os.path.join(root, "fw", "build", "sdk.elf"), "rb").read()
    if struct.unpack_from("<I", elf, 24)[0] != ENTRY_POINT:
        raise SystemExit("Package entry must match the FM1 firmware entry (0x02000120).")
    product = open(os.path.join(gen, "product.txt")).read().strip()
    app = b"".join(open(os.path.join(gen, s + ".bin"), "rb").read() for s in ("text", "data", "ram0_data", "cache_ram_data"))
    layout = create(app, os.path.join(sdk, "tools", "pack"), out, USER_SIZE, product)
    print(f"{out} ({product}): image {layout['FLASH_BIN_SIZE']}, VM {layout['VM_REAL_SIZE']}, user {layout['user_bytes']} bytes")


if __name__ == "__main__":
    main()
