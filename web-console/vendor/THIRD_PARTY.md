# Web flasher

`esptool-js-0.7.0.js` is the unmodified browser ESM bundle from Espressif's `esptool-js@0.7.0` npm package, licensed under Apache-2.0. The package bundles its runtime dependencies and flash stubs; the console loads it from its own origin.

- Source and API: https://github.com/espressif/esptool-js
- Package: https://registry.npmjs.org/esptool-js/-/esptool-js-0.7.0.tgz
- npm integrity: `sha512-9wHuW/s9t4Vs6HKcr3pra3gbRVWwaN0eabMWodWH4KEJHEYZxgmWwZ3s0F4xcWVCZOc/L98bGZ4uWoZvR8KBKA==`
- License: [esptool-js.LICENSE.txt](esptool-js.LICENSE.txt)

Firmware identification uses ESP-IDF's application image descriptor (`esp_app_desc_t` at image offset 32), with the version at 48 and project name at 80. See https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/app_image_format.html .
