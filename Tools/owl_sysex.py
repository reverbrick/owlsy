#!/usr/bin/env python3
"""Package an OpenWare firmware .bin as an OWL SysEx (.syx) file.

Drop-in replacement for `FirmwareSender -in X.bin -flash `crc32 X.bin` -save X.syx`
(pingdynasty/FirmwareSender, Source/FirmwareSender.cpp, sendPart()).

Message layout (each framed F0 ... F7):
  1. 7D <dev> 10 <enc(0)> <enc(size)>                       first package
  2. 7D <dev> 10 <enc(n)> <7-bit data, 210 bytes per block>  data packages
  3. 7D <dev> 10 <enc(n)> <enc(crc32(bin))>                  checksum package
  4. 7D <dev> 13 <enc(crc32(bin))>                           FLASH command
enc() = big-endian uint32 -> 5 bytes using sysex.c data_to_sysex().
"""
import argparse
import sys
import zlib

MANUFACTURER = 0x7D
OMNI_DEVICE = 0x52
FIRMWARE_UPLOAD = 0x10
FIRMWARE_FLASH = 0x13
BLOCK_SIZE = 248 - 8                 # FirmwareSender DEFAULT_BLOCK_SIZE (sysex bytes)
BIN_BLOCK = BLOCK_SIZE * 7 // 8      # 210 binary bytes per package


def data_to_sysex(data: bytes) -> bytes:
    """Port of Source/sysex.c data_to_sysex()."""
    out = bytearray()
    for i in range(0, len(data), 7):
        chunk = data[i:i + 7]
        msbs = 0
        for j, b in enumerate(chunk):
            msbs |= (b >> 7) << j
        out.append(msbs)
        out.extend(b & 0x7F for b in chunk)
    return bytes(out)


def enc_int(v: int) -> bytes:
    e = data_to_sysex(v.to_bytes(4, "big"))
    assert len(e) == 5
    return e


def package(fw: bytes, device: int = OMNI_DEVICE, flash: bool = True) -> bytes:
    crc = zlib.crc32(fw) & 0xFFFFFFFF   # same polynomial/init/xorout as Source/crc32.c
    hdr = bytes([MANUFACTURER, device, FIRMWARE_UPLOAD])
    msgs = [hdr + enc_int(0) + enc_int(len(fw))]
    idx = 1
    for i in range(0, len(fw), BIN_BLOCK):
        msgs.append(hdr + enc_int(idx) + data_to_sysex(fw[i:i + BIN_BLOCK]))
        idx += 1
    msgs.append(hdr + enc_int(idx) + enc_int(crc))
    if flash:
        msgs.append(bytes([MANUFACTURER, device, FIRMWARE_FLASH]) + enc_int(crc))
    for m in msgs:
        assert all(b < 0x80 for b in m) and len(m) <= 255
    return b"".join(b"\xF0" + m + b"\xF7" for m in msgs), crc, len(msgs)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("-in", dest="inp", required=True)
    ap.add_argument("-save", required=True)
    ap.add_argument("-noflash", action="store_true", help="omit FLASH command")
    a = ap.parse_args()
    fw = open(a.inp, "rb").read()
    syx, crc, n = package(fw, flash=not a.noflash)
    open(a.save, "wb").write(syx)
    print(f"{a.inp}: {len(fw)} bytes, crc32 0x{crc:08x}, {n} messages, {len(syx)} bytes -> {a.save}")


if __name__ == "__main__":
    sys.exit(main())
