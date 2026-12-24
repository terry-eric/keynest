# KeyNest R4 v8 · 8 MB · v18

本目錄適用於 ESP32-S3-WROOM-1-N8R2。原版 PCB2 請改用 [4 MB 專案](../firmware/keyboard/)。

## 建置與測試

安裝 PlatformIO Core 後，在儲存庫根目錄執行下列指令。建置不會寫入裝置。

```sh
pio run -d r4/firmware/keyboard
python r4/tools/test-key-sound.py
```

建置結果位於 `r4/firmware/keyboard/.pio/build/pcb2_s3/`，映像的專案名稱應為 `keynest_r4_v8`。兩版的 PlatformIO 環境名稱相同，請用目錄和容量辨識板型。主機音效測試需要 C 編譯器，可以用 `--compiler` 指定。

## 升級

已使用的板子請從 [KeyNest 網頁升級](https://demo.terry878.org/keynest/?update=auto)，保留設定及音檔。若裝置身分或分割表不相容，請停止並核對板型。此版尚待實板驗證。R4 使用 CN4 串口螢幕，麥克風需確認 U10 已安裝。

[空板離線包](../web-console/releases/keynest-r4-v8-v18.zip) 內有對應映像和首次燒錄工具。此處的 `manifest.json` 對應發布包，重新編譯會改變雜湊值。根目錄中的首次燒錄腳本需搭配相同版本離線包內的三個 .bin 檔，請在解壓後的目錄執行。單純編譯或測試混音無需離線包。

## 音效

四鍵可各自跟隨預設音色、使用內建音效或上傳最長兩秒的音檔。三組情境各自儲存混音參數，音檔跨情境共用。合奏自動平衡音量，USB 播放獨立混入。詳見 [控制台說明](../web-console/README.md)。

鋼琴取樣來自 Alexander Holm 的 [Salamander Grand Piano](https://github.com/Tonejs/audio/tree/master/salamander)，依 [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) 使用。取樣已剪輯、移調、濾波、調整音量、轉單聲道、重採樣並淡出。
