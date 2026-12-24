"""KeyNest R4 USB-only v8. Offline check by default. Requires esptool 4.9.0 for --port."""
from pathlib import Path
from types import SimpleNamespace
import argparse
import hashlib
import io
import json

ROOT = Path(__file__).resolve().parent
LAYOUT = ((0, "bootloader.bin", 0x8000), (0x8000, "partitions.bin", 4096),
          (0x10000, "firmware.bin", 0x200000))
SIZE = 8 * 1024 * 1024

def require(ok, reason):
    if not ok:
        raise SystemExit(reason)

def images():
    manifest = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
    out = []
    for offset, name, limit in LAYOUT:
        data = (ROOT / name).read_bytes()
        meta = manifest["files"][name]
        require(0 < len(data) <= limit and meta["offset"] == hex(offset)
                and meta["bytes"] == len(data) and hashlib.sha256(data).hexdigest() == meta["sha256"],
                "Image size, offset or checksum mismatch: " + name)
        if offset != 0x8000:
            require(data[0] == 0xe9 and data[12:14] == b"\x09\x00" and data[3] >> 4 == 3,
                    "Not an ESP32-S3 8MB image")
        stream = io.BytesIO(data)
        stream.name = name
        out.append((offset, stream))
    app = out[-1][1].getvalue()
    require(app[48:80].split(b"\0")[0] == b"keynest-v20" and
            app[80:112].split(b"\0")[0] == b"keynest_r4_v8", "Wrong app project/version")
    print("KeyNest R4 v8 / N8R2 / v20: package OK")
    return out

def program(stub, cmds, files, write):
    require(cmds.detect_flash_size(stub) == "8MB", "Expected 8MB flash. Stopping.")
    stub.flash_set_parameters(SIZE)
    # Compare against erased flash without saving any device contents on the PC.
    blank = hashlib.md5(b"\xff" * SIZE).hexdigest()
    require(stub.flash_md5sum(0, SIZE) == blank, "Flash is not blank. No erase or update attempted.")
    print("Blank ESP32-S3 8MB confirmed. Board layout cannot be identified from USB.")
    if not write:
        return
    cmds.write_flash(stub, SimpleNamespace(addr_filename=files, chip="esp32s3", flash_mode="keep",
        flash_size="keep", flash_freq="keep", no_stub=False, force=False, erase_all=False,
        encrypt=False, encrypt_files=None, compress=True, no_compress=False, verify=False,
        ignore_flash_encryption_efuse_setting=False))
    for address, stream in files:
        expected = stream.getvalue()
        require(stub.read_flash(address, len(expected)) == expected, "Readback failed: " + stream.name)
        print("Verified", stream.name)
    print("Done. Release BOOT and press RESET.")

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", help="ROM USB port, e.g. COM7")
    parser.add_argument("--write-r4-v8", action="store_true", help="Write only to a blank R4 v8 N8R2")
    args = parser.parse_args()
    files = images()
    if not args.port:
        require(not args.write_r4_v8, "Specify the ROM port.")
        return
    import esptool
    from esptool import cmds
    from serial.tools import list_ports
    require(esptool.__version__ == "4.9.0", "Install esptool==4.9.0")
    matches = [p for p in list_ports.comports() if p.device.lower() == args.port.lower()
               and (p.vid, p.pid) == (0x303a, 0x1001)]
    require(len(matches) == 1, "Select the S3 ROM USB port. Hold BOOT, tap RESET, release BOOT.")
    with cmds.detect_chip(port=matches[0].device, connect_mode="no_reset") as rom:
        require(rom.CHIP_NAME == "ESP32-S3" and not rom.secure_download_mode
                and not rom.stub_is_disabled, "Expected standard ESP32-S3 ROM")
        stub = rom if rom.IS_STUB else rom.run_stub()
        program(stub, cmds, files, args.write_r4_v8)

if __name__ == "__main__":
    main()
