# KeyNest R4 v8 · 8 MB · v19

本目錄適用於 ESP32-S3-WROOM-1-N8R2。原版 PCB2 請改用 [4 MB 專案](../firmware/keyboard/)。

## 建置與測試

安裝 PlatformIO Core 後，在儲存庫根目錄執行下列指令。建置不會寫入裝置。

```sh
pio run -d r4/firmware/keyboard
python r4/tools/test-key-sound.py
python r4/tools/test-screen.py
python r4/tools/test-sd-recovery.py
```

建置結果位於 `r4/firmware/keyboard/.pio/build/pcb2_s3/`，映像的專案名稱應為 `keynest_r4_v8`。兩版的 PlatformIO 環境名稱相同，請用目錄和容量辨識板型。主機音效測試需要 C 編譯器，可以用 `--compiler` 指定。

## 升級

已使用的板子請從 [KeyNest 網頁升級](https://demo.terry878.org/keynest/?update=auto)，保留設定及音檔。若裝置身分或分割表不相容，請停止並核對板型。v19 已在一塊 R4 實板確認保留資料升級、開機、SD 偵測與螢幕通訊，螢幕實際畫面、SD 拔插與寫入、喇叭和麥克風仍待驗證。R4 使用 CN4 串口螢幕，麥克風需確認 U10 已安裝。

[空板離線包](../web-console/releases/keynest-r4-v8-v19.zip) 內有對應映像和首次燒錄工具。此處的 `manifest.json` 對應發布包，重新編譯會改變雜湊值。根目錄中的首次燒錄腳本需搭配相同版本離線包內的三個 .bin 檔，請在解壓後的目錄執行。單純編譯或測試混音無需離線包。

## 螢幕與 SD（v19）

三組情境各自保存一種 CN4 畫面：按鍵提示、會議狀態、彈奏混音或桌面留言牌，並可調整主題色、螢幕亮度與要顯示的資訊。在控制台的「螢幕」頁設定，儲存後立即生效。螢幕文字限 ASCII，字型與大小由螢幕內的字庫 0 決定。會議狀態顯示電腦對 KeyNest 麥克風的使用狀態，不會讀取通訊軟體內的靜音。

開機時會偵測主板上的 microSD，最多試三次。閒置時每三秒確認卡片仍有回應，拔除後改為未掛載並重試一次；之後插回卡片，請在控制台按「重新偵測 SD」。v18 只在按下該按鈕時偵測，掛載後拔插須重新開機。螢幕模組自己的 SD 卡槽由螢幕使用，鍵盤無法讀寫。

## 音效

四鍵可各自跟隨預設音色、使用內建音效或上傳最長兩秒的音檔。三組情境各自儲存混音參數，音檔跨情境共用。合奏自動平衡音量，USB 播放獨立混入。詳見 [控制台說明](../web-console/README.md)。

鋼琴取樣來自 Alexander Holm 的 [Salamander Grand Piano](https://github.com/Tonejs/audio/tree/master/salamander)，依 [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) 使用。取樣已剪輯、移調、濾波、調整音量、轉單聲道、重採樣並淡出。
