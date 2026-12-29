# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build a macOS display profile that adds a 3840x1080@60 mode to the monitor connected right now.

Reads the monitor's own EDID from this Mac, so nothing is hard-coded. The output contains your
monitor's EDID (including its serial number): keep it local, don't commit it.
"""
import os, platform, plistlib, re, subprocess, sys

W, H, HBLANK, VBLANK, HFRONT, HSYNC, VFRONT, VSYNC = 3840, 1080, 160, 31, 48, 32, 3, 10
CLOCK = round((W + HBLANK) * (H + VBLANK) * 60 / 10000)  # 266.64 MHz, in 10 kHz units


def wide_timing(size_bytes):
    return bytes([
        CLOCK & 255, CLOCK >> 8,
        W & 255, HBLANK & 255, (W >> 8) << 4 | HBLANK >> 8,
        H & 255, VBLANK & 255, (H >> 8) << 4 | VBLANK >> 8,
        HFRONT & 255, HSYNC & 255, (VFRONT & 15) << 4 | (VSYNC & 15),
        (HFRONT >> 8) << 6 | (HSYNC >> 8) << 4 | (VFRONT >> 4) << 2 | VSYNC >> 4,
        *size_bytes, 0, 0, 0x1A])


def patch(edid):
    e = bytearray(edid)
    if len(e) < 128 or e[:8] != bytes.fromhex("00ffffffffffff00") or sum(e[:128]) % 256:
        sys.exit("That doesn't look like a valid EDID.")
    # Keep slot 1 (the default mode). Replace a spare timing first, then an unused or serial-text slot.
    slots = [72, 90, 108]
    spare = [o for o in slots if e[o] or e[o + 1]]
    spare += [o for kind in (0x10, 0xFE, 0xFF) for o in slots if not e[o] and not e[o + 1] and e[o + 3] == kind]
    if not spare:
        sys.exit("No free timing slot in this monitor's EDID.")
    o = spare[0]
    e[o:o + 18] = wide_timing(e[54 + 12:54 + 15])
    e[127] = -sum(e[:127]) & 255
    return bytes(e)


def connected_edids(folder):
    if platform.machine() == "arm64":  # the edid tool has just saved it here
        with open(f"{folder}/original.edid", "rb") as f:
            return {f.read()}
    out = subprocess.run(["/usr/sbin/ioreg", "-lw0", "-r", "-c", "AppleDisplay"], capture_output=True, text=True).stdout
    return {bytes.fromhex(x) for x in re.findall(r'"IODisplayEDID" = <([0-9a-f]+)>', out)}


def main(folder):
    edids = connected_edids(folder)
    if len(edids) != 1:
        sys.exit(f"Expected exactly one external display, found {len(edids)}. "
                 "Connect both monitors to the dock (macOS shows them as one) and nothing else.")
    edid = edids.pop()
    vendor, product = int.from_bytes(edid[8:10], "big"), int.from_bytes(edid[10:12], "little")
    with open(f"{folder}/profile.plist", "wb") as f:
        os.fchmod(f.fileno(), 0o600)  # it holds a serial number, so keep it to this user
        plistlib.dump({"DisplayVendorID": vendor, "DisplayProductID": product, "IODisplayEDID": patch(edid)}, f)
    with open(f"{folder}/wide.edid", "wb") as f:  # the same data in raw form, for Apple silicon
        os.fchmod(f.fileno(), 0o600)
        f.write(patch(edid))
    with open(f"{folder}/monitor", "w") as f:
        f.write(f"{vendor:x} {product:x}\n")
    print(f"Profile made for display {vendor:x}/{product:x}")


if __name__ == "__main__":
    main(sys.argv[1])
