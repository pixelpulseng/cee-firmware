#!/usr/bin/env python3
"""Package cee.hex as a Pixelpulse/Nonolith Connect firmware update image (JSON).

usage: make_fwupdate.py cee.hex FW_VERSION GIT_VERSION [HW_VERSION [DEVICE]]

HW_VERSION and DEVICE must match what the device's bootloader reports
(REQ_INFO hw_version / hw_product) for the updater's hardware check to pass.
"""
import base64
import json
import sys

DEVICE_MATCH = "com.nonolithlabs.cee"
MEMSIZE = 32767  # last byte of the application section (ATxmega32A4U)
PAGESIZE = 256
CRC32_POLY = 0x0080001B


def read_ihex(fname):
    """Return {address: byte} for an Intel HEX file (types 00/01/02/04)."""
    mem = {}
    base = 0
    with open(fname) as f:
        for lineno, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            if line[0] != ':':
                raise ValueError(f"{fname}:{lineno}: not an Intel HEX record")
            rec = bytes.fromhex(line[1:])
            n, addr, rtype, data = rec[0], (rec[1] << 8) | rec[2], rec[3], rec[4:-1]
            if len(data) != n or sum(rec) & 0xFF:
                raise ValueError(f"{fname}:{lineno}: bad length or checksum")
            if rtype == 0x00:
                for i, b in enumerate(data):
                    mem[base + addr + i] = b
            elif rtype == 0x01:
                break
            elif rtype == 0x02:
                base = ((data[0] << 8) | data[1]) << 4
            elif rtype == 0x04:
                base = ((data[0] << 8) | data[1]) << 16
            # 03/05 (start address) carry no data
    return mem


def to_bin(mem, end):
    """Bytes 0..end inclusive, unprogrammed bytes padded with 0xFF."""
    return bytes(mem.get(a, 0xFF) for a in range(end + 1))


def atmel_crc(data):
    """XMEGA NVM CRC over 16-bit little-endian words (matches SP_ApplicationCRC)."""
    crc = 0
    for addr in range(0, len(data), 2):
        ha = (crc << 1) & 0x00FFFFFE
        hb = 0x00FFFFFF if crc & (1 << 23) else 0
        d = data[addr] | (data[addr + 1] << 8)
        crc = ((ha ^ d) ^ (hb & CRC32_POLY)) & 0x00FFFFFF
    return crc


def image_bytes(mem):
    """Application image rounded up to a whole flash page."""
    maxaddr = max(mem)
    if maxaddr > MEMSIZE:
        raise IOError(f"Input file size ({maxaddr}) is too large to fit in flash ({MEMSIZE})")
    maxaddr = maxaddr + (PAGESIZE - maxaddr % PAGESIZE - 1)
    return to_bin(mem, maxaddr)


def hex_to_dict(fname, version, gitversion="", hwversion="1.0", device="Nonolith CEE"):
    mem = read_ihex(fname)
    return {
        "crc": atmel_crc(to_bin(mem, MEMSIZE)),
        "size": max(mem),
        "data": base64.b64encode(image_bytes(mem)).decode("ascii"),
        "device_match": DEVICE_MATCH,
        "device": device,
        "hwVersion": hwversion,
        "fwVersion": version,
        "gitVersion": gitversion,
    }


if __name__ == "__main__":
    if not 4 <= len(sys.argv) <= 6:
        sys.exit(__doc__)
    d = hex_to_dict(*sys.argv[1:])
    out = sys.argv[1].replace(".hex", ".json")
    with open(out, "w") as f:
        json.dump(d, f)
    print(f"wrote {out}: {d['device']} {d['hwVersion']} fw {d['fwVersion']} crc {d['crc']:#08x}")
