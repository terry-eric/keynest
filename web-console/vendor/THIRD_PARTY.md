# Web flasher

`esptool-js-0.7.0.js` is the unmodified browser ESM bundle from Espressif's `esptool-js@0.7.0` npm package, licensed under Apache-2.0. The package bundles its runtime dependencies and flash stubs; the console loads it from its own origin.

- Source and API: https://github.com/espressif/esptool-js
- Package: https://registry.npmjs.org/esptool-js/-/esptool-js-0.7.0.tgz
- npm integrity: `sha512-9wHuW/s9t4Vs6HKcr3pra3gbRVWwaN0eabMWodWH4KEJHEYZxgmWwZ3s0F4xcWVCZOc/L98bGZ4uWoZvR8KBKA==`
- License: [esptool-js.LICENSE.txt](esptool-js.LICENSE.txt)

Firmware identification uses ESP-IDF's application image descriptor (`esp_app_desc_t` at image offset 32), with the version at 48 and project name at 80. See https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/app_image_format.html .

The board-specific reset clears only `RTC_CNTL_OPTION1_REG.FORCE_DOWNLOAD_BOOT` (address `0x6000812c`, mask 1), following Espressif's Python ESP32-S3 `hard_reset`, before the DTR/RTS reset sequence. The register is also used by this board's `device_control.c` to enter ROM. Source: https://github.com/espressif/esptool/blob/v4.9.0/esptool/targets/esp32s3.py .

## pyserial 3.5

`pyserial-3.5.zip` holds the unchanged Python files of [pyserial 3.5](https://pypi.org/project/pyserial/3.5/), BSD-3-Clause; the licence is inside. `tools/build-web-console.py` puts them into `usage-feed.pyz`.
