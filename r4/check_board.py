"""Read runtime status over KeyNest USB CDC. Does not generate keyboard events."""
import argparse
import time
from keypad_usb import UsbDevice

def check(device, keys=False, mount=False):
    s = device.rpc("/api/state")
    fw = s.get("firmware", {})
    if fw.get("board") != "keynest-r4-v8-n8r2" or fw.get("project") != "keynest_r4_v8":
        raise SystemExit("Unexpected firmware. No command sent after identification.")
    print("USB Audio:", s.get("usb_audio", "not supported"))
    print("Profile (0=daily, 1=meeting, 2=media):", fw.get("profile"))
    print("KeyNest R4 v8", fw["version"], "USB mounted:", s["usb_connected"])
    print("PSRAM heap bytes:", s["psram_bytes"], "Flash recording ready:", s["recording"]["flash_ready"])
    print("Audio pipeline:", s["audio_ready"], "Mic design:", s["mic_model"])
    print("CN4 page 0 reply:", fw["cn4_page0"], "Wi-Fi AP:", fw["wifi_ap"])
    if mount and not s["recording"]["sd_ready"] and not s["recording"]["mounting"]:
        device.rpc("/api/sd", {})
        for _ in range(40):
            time.sleep(.15)
            s = device.rpc("/api/state")
            if not s["recording"]["mounting"]:
                break
    print("SD mounted:", s["recording"]["sd_ready"], "Mounting:", s["recording"]["mounting"])
    if keys:
        print("Press and release keys 1 to 4 individually. Hold each for 0.5 s. HID stays active.")
        deadline = time.monotonic()+30
        seen = pending = 0
        while time.monotonic()<deadline:
            mask = device.rpc("/api/state")["keys"]
            if mask in (1,2,4,8):
                pending = mask
            elif mask:
                pending = 0
            elif pending:
                seen |= pending
                print("Pressed and released:",pending.bit_length())
                pending = 0
                if seen==15:
                    print("PASS: all four GPIO key states. Check host HID separately.")
                    return
            time.sleep(.08)
        raise SystemExit("Missing GPIO events for: "+str([i+1 for i in range(4) if not seen & (1<<i)]))

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--keys", action="store_true")
    parser.add_argument("--mount-sd", action="store_true")
    args = parser.parse_args()
    dev = UsbDevice()
    try:
        check(dev, args.keys, args.mount_sd)
    finally:
        dev.close()

if __name__ == "__main__":
    main()
