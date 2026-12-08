#!/usr/bin/env python3
"""Flash CEE firmware over USB through the XMEGA bootloader (Python 3 + pyusb).

usage:
  flash.py info            show app-mode or bootloader info
  flash.py enter           ask a running CEE to jump into its bootloader
  flash.py cee.hex         enter the bootloader if needed, then erase/write/verify/reset
  flash.py crc | reset     bootloader app CRC / leave the bootloader

If the application is broken, hold PE3 low at power-up (PROG header MOSI to
GND) to force the bootloader.
"""
import struct
import sys
import time

import usb.core

from make_fwupdate import MEMSIZE, atmel_crc, image_bytes, read_ihex, to_bin

VID = 0x59E3
APP_PID = 0xCEE1
BOOT_PID = 0xBBBB

REQ_INFO, REQ_ERASE, REQ_START_WRITE = 0xB0, 0xB1, 0xB2
REQ_CRC_APP, REQ_CRC_BOOT, REQ_RESET = 0xB3, 0xB4, 0xBF
VENDOR_IN = 0xC0


def find(pid):
    return usb.core.find(idVendor=VID, idProduct=pid)


def app_info(dev):
    s = lambda i: bytes(dev.ctrl_transfer(VENDOR_IN, 0x00, 0, i, 64)).rstrip(b"\0").decode(errors="replace")
    return {"hw": s(0), "fw": s(1), "git": s(2), "serial": dev.serial_number}


def boot_info(dev):
    data = bytes(dev.ctrl_transfer(VENDOR_IN, REQ_INFO, 0, 0, 64))
    magic, version, part, pagesize, memsize, _jump, prod, ver = struct.unpack("<4sB4sHII16s16s", data[:51])
    z = lambda b: b.split(b"\0")[0].decode(errors="replace")
    return {"magic": magic.hex(), "version": version, "part": part.hex(), "pagesize": pagesize,
            "memsize": memsize, "hw_product": z(prod), "hw_version": z(ver)}


def enter_bootloader(timeout=60.0):
    boot = find(BOOT_PID)
    if boot:
        return boot
    app = find(APP_PID)
    if not app:
        # Nothing usable on the bus (e.g. a broken app that never enumerates):
        # wait for the user to force the bootloader with PE3 low at power-up.
        print(f"no CEE found; waiting {timeout:.0f}s for the bootloader (hold PE3/PROG-MOSI low and replug)")
        deadline = time.time() + timeout
        while time.time() < deadline:
            time.sleep(0.25)
            boot = find(BOOT_PID)
            if boot:
                return boot
        raise SystemExit("no CEE found (neither 59e3:cee1 nor 59e3:bbbb)")
    try:
        app.ctrl_transfer(VENDOR_IN, 0xBB, 0, 0, 1)
    except usb.core.USBError:
        pass  # the device detaches without completing the request
    deadline = time.time() + timeout
    while time.time() < deadline:
        time.sleep(0.25)
        boot = find(BOOT_PID)
        if boot:
            return boot
    raise SystemExit("device did not re-enumerate as the bootloader")


def flash(fname):
    mem = read_ihex(fname)
    image = image_bytes(mem)
    want_crc = atmel_crc(to_bin(mem, MEMSIZE))
    dev = enter_bootloader()
    info = boot_info(dev)
    print(f"bootloader: {info}")
    if info["pagesize"] and len(image) % info["pagesize"]:
        raise SystemExit("image is not a whole number of flash pages")
    print(f"image: {len(image)} bytes, crc {want_crc:#08x}")
    print("erasing")
    dev.ctrl_transfer(VENDOR_IN, REQ_ERASE, 0, 0, 0)
    print("writing")
    dev.ctrl_transfer(VENDOR_IN, REQ_START_WRITE, 0, 0, 0)
    for i in range(0, len(image), 1024):
        dev.write(1, image[i:i + 1024], 2000)
    got_crc = struct.unpack("<I", bytes(dev.ctrl_transfer(VENDOR_IN, REQ_CRC_APP, 0, 0, 4)))[0]
    print(f"device crc {got_crc:#08x}")
    if got_crc != want_crc:
        raise SystemExit("CRC MISMATCH: staying in the bootloader")
    print("resetting into the application")
    try:
        dev.ctrl_transfer(VENDOR_IN, REQ_RESET, 0, 0, 0)
    except usb.core.USBError:
        pass
    deadline = time.time() + 10
    while time.time() < deadline:
        time.sleep(0.25)
        app = find(APP_PID)
        if app:
            time.sleep(0.25)
            print(f"running: {app_info(app)}")
            return
    raise SystemExit("application did not enumerate after reset")


def main(argv):
    if len(argv) != 2:
        raise SystemExit(__doc__)
    cmd = argv[1]
    if cmd == "info":
        app, boot = find(APP_PID), find(BOOT_PID)
        if app:
            print("app:", app_info(app))
        if boot:
            print("bootloader:", boot_info(boot))
        if not (app or boot):
            raise SystemExit("no CEE found")
    elif cmd == "enter":
        print("bootloader:", boot_info(enter_bootloader()))
    elif cmd == "crc":
        dev = find(BOOT_PID) or enter_bootloader()
        app = struct.unpack("<I", bytes(dev.ctrl_transfer(VENDOR_IN, REQ_CRC_APP, 0, 0, 4)))[0]
        boot = struct.unpack("<I", bytes(dev.ctrl_transfer(VENDOR_IN, REQ_CRC_BOOT, 0, 0, 4)))[0]
        print(f"app crc {app:#08x}  boot crc {boot:#08x}")
    elif cmd == "reset":
        dev = find(BOOT_PID)
        if not dev:
            raise SystemExit("not in bootloader mode")
        try:
            dev.ctrl_transfer(VENDOR_IN, REQ_RESET, 0, 0, 0)
        except usb.core.USBError:
            pass
    else:
        flash(cmd)


if __name__ == "__main__":
    main(sys.argv)
