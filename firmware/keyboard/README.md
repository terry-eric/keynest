# PCB2 四鍵鍵盤：ESP-IDF 韌體與 Web App

## v18 · 四鍵混音

2026-12-23 · PCB2 4 MB，應用程式 1,621,744 bytes。四鍵預設自動混音，可分別選預設、靜音、鋼琴、輕點、泡泡、復古或自訂音檔（每鍵最多 2 秒）。各鍵可調音量 0–100%、音高 ±12 半音、延音自然或 12–1200 ms、殘響 0–100%。鋼琴和音檔以變速移調，尾音不超過取樣長度。內建短音效的延音調整播放長度。情境獨立保存混音參數，四鍵音檔跨情境共用。[網頁更新與試聽](https://demo.terry878.org/keynest/?update=auto)

Salamander Grand Piano by Alexander Holm, via [Tone.js](https://github.com/Tonejs/audio/tree/master/salamander) · [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)。C4、D♯4、F♯4、C5 的取樣經剪輯、移調、濾波、音量調整、單聲道重採樣及淡出。

## v17 · 原聲鋼琴

2026-12-23 · PCB2 4 MB，應用程式 1,614,416 bytes。原本的和弦選項已改為原聲鋼琴，原有和弦設定自動套用。四鍵依序為 C4、E4、G4、C5，放開會收音，長按最長 2.6 秒。保留多鍵混音、USB 音訊和自訂音效。[網頁更新與試聽](https://demo.terry878.org/keynest/?update=auto)

Salamander Grand Piano by Alexander Holm, via [Tone.js](https://github.com/Tonejs/audio/tree/master/salamander) · [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)。C4、D♯4、F♯4、C5 的取樣經剪輯、移調、濾波、音量調整、單聲道重採樣及淡出。

## v16 · 自動混音

2026-12-23 · PCB2 4 MB，應用程式 1,114,144 bytes。[更新 v16](https://demo.terry878.org/keynest/?update=auto)。內建及自訂音效同時起音時自動平衡，不需要設定。單鍵音量維持原值，USB 音樂在按鍵音量平衡之後加入，最終限幅保留。

## v15 · USB Audio

原版 PCB2 4 MB 請用 [4 MB 網頁更新](https://demo.terry878.org/keynest/?update=pcb2)，只更新應用程式。新版 R4 8 MB 另有[專用安裝頁](https://demo.terry878.org/keynest/r4)。兩者分割表相同，板型及韌體不可互換。

v15 的 USB 裝置為 KeyNest Audio，控制埠 PID 4015。更新後可能需要重新選取鍵盤。電腦音效的輸入、輸出各選 KeyNest，網站可關閉。原版使用 ZTS6672 左聲道，兩聲道音樂混合至一顆喇叭。使用原有音量與增益，請先調低播放音量。「音訊與錄音」可看 USB 啟用、靜音、封包、中斷與測試音，判定實際收音請錄音回放。靜音僅作用於該 USB 音訊通道。原本設定在日常，會議及影音可在網頁 USB 控制台切換，保留原版 Wi-Fi AP。原版不驅動 R4 的 CN4，也未變更 BOOT 功能。

這個應用使用專案的 `pcb2_board` component，整合 USB HID 鍵盤、四顆 RGB LED、自訂按鍵音、麥克風音量與 WAV 錄音。Web App 直接放在韌體中，由 ESP32-S3 提供；連到裝置 Wi-Fi 即可操作，無需網際網路或 SD 卡。

v10 改為單一[雲端控制台](https://demo.terry878.org/keynest/)透過 USB 設定板子，不需安裝或啟動本機背景工具。快捷鍵、最多 16 鍵的組合、媒體鍵、英文文字和 16 步巨集由 ESP32-S3 自行執行，設定保存後可關閉網站。中文依系統輸入方式提供 Linux／macOS 選項；Windows 尚無適用所有軟體的免工具中文模式，詳見下方限制。每鍵音效、平滑混音與 10 分鐘錄音沿用 v9。

目前已完成 ESP-IDF 5.5.0 交叉編譯與軟體驗證。2026-10-13 USB 診斷版已燒錄並核對，實測網頁控制、左右 slot 切換、即時 PCM 波形與免 SD 的 WAV 串流；人聲收音品質尚未通過。實機結果見 [VALIDATION.md](VALIDATION.md)。接腳沿用 2026-09-19 EasyEDA 保存快照，詳細對照見 [board library](../README.md)。

**實際麥克風為 ZTS6672**（使用者於 2026-10-13 確認）。規格書的 CONFIG-open／SELECT-low 表格寫右聲道，但本板右 slot 實測全零；目前預設讀有資料的左 slot，收音品質仍待確認。`menuconfig → PCB2 board` 可選型號及開機聲道，網頁「收音聲道診斷」可在停止錄音後暫時切換，重啟恢復預設。`/api/state` 的 `mic_model` 是建置標示，`mic_slot` 是目前選擇；`mic_slots` 是最近 DMA block 的雙聲道原始統計。

## v12：網頁燒錄、KeyNest 名稱與更新提示

正式控制台右上方的「韌體更新」會顯示目前／最新版本，連線後有新版時也會提示；開啟中的頁面每 10 分鐘、回到頁面時重新檢查。新版 USB 裝置名稱為 `KeyNest`。`/api/state.firmware` 包含 name、board (`keynest-pcb2-s3`)、project (`pcb2_keypad`)、target 及 version；原本的 `device: "PCB2 Keypad"` 保留給舊控制台相容。版本取自 CMake 的 `PROJECT_VER`，v12 發布時為 `keynest-v12`。

更新流程：連接 KeyNest → 開啟「韌體更新」→ 切換更新模式 → 選擇 ESP32-S3 更新裝置 → 網頁辨識成功後按「開始燒錄」。唯一且已授權的更新裝置可直接辨識；尚未授權或有多個候選時才顯示選擇視窗。更新模式是晶片 ROM，裝置選擇器可能顯示 ESP32-S3／USB JTAG/serial；不能只靠這個名稱判定是 KeyNest。網頁還會核對晶片、4 MB Flash、既有分割表 SHA-256 及板上 app descriptor 的專案名稱，通過才開放寫入。無法自動切換時可按住 BOOT、按 RESET、放開 BOOT，再選擇更新裝置。

網站從同一來源下載固定的正式映像與 `firmware-release.json`，先核對長度、SHA-256、晶片／專案／版本。使用 Espressif `esptool-js@0.7.0`，只寫 app `0x10000`，不全片 erase、不改 bootloader／分割表。寫入後獨立核對 app MD5，並比較更新前後的 `0x0–0xffff` 與 `0x210000–0x38ffff` 校驗值，確認設定和音檔區保持一致。最後重啟並關閉 USB，日常控制不會自動搶回埠；必要時放開 BOOT，只按 RESET，再按「連接鍵盤」。取消或失敗也會關閉更新連線；辨識後閒置兩分鐘會自行釋放。

舊版未回報版本時會明示「舊版未回報版本」，不假稱已知道版本號。低於 v9 的不同分割表及無法辨識的裝置，網頁拒絕寫入，需使用專案工具遷移。此流程不含任意 `.bin` 檔、其他板型、全片格式化或首次空白板安裝。

發佈新版需一起更新 `PROJECT_VER`、重新建置及執行 `tools/update-keyboard-manifest.py --version keynest-vNN`。`tools/build-web-console.py` 核對 manifest 和映像後，產生版本清單及公開 app；清單使用 `no-store`，避免舊快取隱藏更新。檢查使用 `node tools/test-firmware-update.cjs`、Web Serial／連線／studio 測試及 `python tools/test-web-console-build.py`。網站仍只發佈 `/keynest/`，GitHub Pages 轉到相同正式網址。

## v11：短按、長按與雙擊

v11 保留 v10 的板上執行及所有分割區，新增 `/api/state.macros.gestures:1` 能力宣告；macro API 的 version 仍為 1。原有 `{name,steps,text_mode?}` 可直接讀取，不用搬移 NVS。需特殊按法的 program 可增加：

```json
{"name":"複製","steps":[{"type":"hid","code":6,"modifiers":1}],"gestures":{"hold_ms":600,"double_ms":300,"hold":{"name":"全選","steps":[{"type":"keys","keys":["CTRL","A"]}]},"double":{"name":"貼上","steps":[{"type":"keys","keys":["CTRL","V"]}]}}}
```

`hold`／`double` 為獨立 program 或 null；至少一個非 null，子動作不可再有 gestures。每個動作最多 16 步，整份含三種按法共用 1200 bytes。新增內部 `hid` 步驟（code=0 或 4–115，modifiers=0–255），保留完整左右修飾鍵及數字鍵盤，不需把 HID usage 轉成文字名稱。

`key_gestures.c` 使用去抖後的實體按鍵與單調時鐘：沒有特殊按法時沿用按下緣；長按到門檻觸發一次，放開不補短按；有雙擊時第一個短按等間隔結束再執行，第二次按下在間隔內且放開便執行雙擊。第二下改為長按時，只執行長按。長按門檻 300–2000ms，雙擊間隔 150–600ms。每鍵獨立計時；一次仍只執行一個巨集，忙碌略過、不排隊。

設定更新、USB 斷線／暫停與一般實體輸入會清除等待中的判定；重新連線時已按住的鍵需先放開再按，避免補送過期動作。執行中的 program 維持獨立 snapshot；更新 NVS 不會改動已開始的步驟。一般 raw 單鍵／快捷鍵在未啟用特殊按法時維持即時按下與放開；啟用時明確轉為點按輸出。

新版只需更新 0x10000 app，保留 NVS、音訊、bootloader 與 v9 分割表。v11 的產物、軟體與實板證據分開記在 VALIDATION.md，不沿用 v10 的實測結果。

## 編譯、燒錄與開啟

從專案根目錄執行：

```powershell
.\tools\build.ps1 -Keyboard
```

helper 使用 PlatformIO 作為 ESP-IDF 的建置工具，將含空白的 Windows 專案路徑暫存到無空白路徑。這是原生 ESP-IDF C 程式，沒有 Arduino 相依。成功後輸出到 `firmware/artifacts/keyboard/`。

準備好連接 PCB 後，自行指定實際燒錄埠：

```powershell
.\tools\build.ps1 -Keyboard -Upload -Port COMx
```

新版已實測網頁「進入下載模式」及 1200 baud USB touch。先停止錄音／下載並關閉占用串列埠的預覽工具，可用：

```powershell
python tools/usb-bootloader.py --port COMx --expected-mac YOUR_BOARD_MAC
```

將 `COMx` 替換成執行中韌體的 CDC 埠，`YOUR_BOARD_MAC` 為該板 USB serial number（12 位十六進位，可含冒號）。工具先核對 VID／PID 及識別碼，完成後印出同一塊板的 ROM 下載埠。以這個下載埠執行上面的 `build.ps1 -Upload -Port`；工具不會燒錄其他板子。若選網頁按鈕，切換後也須先關閉預覽工具。

此版支援 Arduino 式 1200 baud 觸發，但不是 Arduino 韌體。若原本韌體尚未支援切換，或無法自動進入下載模式，按住 BOOT、按一下 RESET，再放開 BOOT，選擇新出現的下載埠。燒錄後 USB 會切換成 **HID 鍵盤 + CDC 串列埠**，Windows 的 COM 編號可能改變。GPIO44 用於 SD MISO；韌體沒有啟用 UART0 console，執行日誌走 TinyUSB CDC。

1. 以支援資料傳輸的 USB 線連接 ESP32-S3 的原生 USB。
2. 連接 Wi-Fi `PCB2-Keypad-XXXX`，預設密碼為 `pcb2play`。
3. 瀏覽器開啟 `http://192.168.4.1`。手機若提示此 Wi-Fi 沒有網際網路，選擇保持連線。
4. 設定按鍵、燈光或音效，按「套用變更」。按「保存到裝置」才會寫入 NVS，重開機後保留。
5. 在「錄音與保存」選擇目的地，按開始／停止，再下載 WAV。

Wi-Fi 名稱、密碼與錄音時間上限可在 `menuconfig → PCB2 Keypad` 修改。預設為 WPA2 AP、頻道 6，最多四個 Wi-Fi 用戶端。沒有 captive portal，請直接輸入上述 IP。

### USB 控制：電腦保持原本 Wi-Fi

燒錄此版韌體後，使用資料線連接 PCB，再執行：

```powershell
python -m pip install pyserial
python tools/preview-keypad.py --usb --idle-timeout 3600
```

開啟 `http://127.0.0.1:8028`，即可調整鍵盤、燈光、音效、1–16× 麥克風增益與錄音目的地，並查看即時音量和波形。工具自動找出 VID `303A`／PID `4005` 的 USB CDC 埠；有多個相同裝置時可加 `--usb-port COMx` 指定。USB 模式不呼叫 Wi-Fi 管理命令，也不重置板子。

USB 與 HID 鍵盤共存。監測讀取最新 PCM 視窗，不占用錄音 session；可以同時錄到瀏覽器、內建 Flash 或 SD。選「瀏覽器」時音訊只在工具與瀏覽器 RAM 中傳送，完成後由瀏覽器下載 WAV。Flash／SD 下載也走 USB；工具不另存音訊。關閉工具會釋放 COM 埠，沒有工具時仍可使用板子 Wi-Fi。

舊韌體只輸出診斷日誌，不能經 USB 控制或取得波形；工具會顯示離線，需先更新韌體。

### 使用既有 ESP-IDF 環境

保留 `firmware/keyboard` 與 `firmware/components/pcb2_board` 的相對位置。Windows 請先將整個 `firmware` 複製到沒有空白的路徑，再進入其中的 `keyboard`：

```powershell
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

Component Manager 會依 manifest 與 lock file 取得官方相依。本次實際驗證的是 PlatformIO 執行的 ESP-IDF 5.5.0 建置，沒有另行執行原生 `idf.py` CLI。

## 功能

| 功能 | 行為 |
|---|---|
| USB 鍵盤 | 四鍵預設 F13–F16；每顆可設定字母、數字、功能鍵、方向鍵、常用控制鍵及 Ctrl／Shift／Alt／Win |
| 同時按鍵 | 可同時按住四鍵；重複 HID usage 合併，修飾鍵合併；放開後送出 release |
| LED | 關閉、常亮、呼吸、彩虹、按鍵漣漪、麥克風音量律動；主色、亮度與動畫速度可調 |
| 喇叭 | Click、Chime、Retro、Bubble 四種合成音效、自訂音效及靜音；最多混合四個聲部 |
| 麥克風 | 即時音量、PCM 波形、直流偏移與削波診斷、歷史曲線及 1–16× 數位增益；dBFS 不是校準的環境 dB SPL |
| 設定保存 | 只在按下保存時寫入 NVS；錄音或裝置錄音下載期間不寫設定 |

預設喇叭音量 10%、LED 亮度 64/255。網頁中的預覽鍵與「測試音效」會觸發 LED／喇叭；**USB 鍵盤輸入由實體按鍵產生**。

### 即時麥克風監測

在麥克風面板按「開始即時監測」，可看到最近最多 64 ms 的 PCM 波形、去除該視窗平均值後的 RMS 音量與峰值，以及原始 RMS 和直流偏移。每次請求結束後約 100 ms 再取得下一個視窗；實際更新率受 Wi-Fi 延遲影響，這些視窗不是完整、連續的錄音。超過 1 秒沒有新資料時會清空波形與音量，不顯示舊樣本。

波形預設自動放大，倍率顯示在下方；取消勾選可看完整 PCM 範圍。移除偏移與放大只影響監測顯示，原始音訊、錄音、增益與 LED 音量律動不變。

新增韌體使用固定 2 KiB RAM 保存最新樣本，`GET /api/microphone` 不消耗錄音串流；多個頁面可各自查看，可同時錄到任何目的地。停止監測只停止網頁請求，不寫入 SD、Flash 或 NVS。

### 未更新韌體時的本機相容預覽

先將電腦連到 PCB Wi-Fi，再從專案根目錄執行：

```powershell
python tools/preview-keypad.py
```

開啟 `http://127.0.0.1:8028`，按「開始即時監測」。伺服器僅綁定本機，不使用電腦的麥克風。舊韌體透過 owner ID 保護的「瀏覽器」暫存串流提供真實 PCM；工具不產生 WAV 或寫音訊到磁碟、SD、Flash。串流达到裝置時間上限時重新開始，換段可能短暫中斷。停止監測或頁面在背景約 2 秒後釋放串流。相容預覽期間請先停止監測，再錄音、保存設定或掛載 SD；其他錄音作業正在進行時，工具會拒絕啟動預覽。

Windows 可由工具建立暫存 Wi-Fi 設定並在結束時恢復原本設定檔；請將 SSID 與原本設定檔名稱替換成實際值：

```powershell
python tools/preview-keypad.py --wifi-ssid PCB2-Keypad-XXXX --restore-profile ORIGINAL_PROFILE
```

板子預設密碼為 `pcb2play`，非預設密碼可透過 `--wifi-password` 指定。按網頁「結束預覽」或終端 Ctrl+C 正常結束；全部頁面關閉、連續 10 分鐘沒有請求時亦自動結束。正常結束會移除工具建立的暫存設定。若期間已手動切換網路，保留該手動選擇。直接強制終止程序無法執行清理流程。

映射使用 USB HID usage，實際輸出的字元由電腦鍵盤布局決定。每鍵是一個 usage 加修飾鍵，沒有文字巨集。映射「停用」且取消修飾鍵可完全停用該鍵的 USB 輸入；若保留修飾鍵，仍可作為單獨的 Ctrl 等按鍵使用。

## 可選錄音位置

所有目的地都使用 **16 kHz、單聲道、16-bit PCM WAV**，約 32 KB/秒。麥克風在 48 kHz I²S 下工作，程式平均每三個樣本產生一個錄音樣本。這是簡單的降採樣，不是完整的高品質音訊濾波器。

| 目的地 | 預設上限 | 保存方式 | 無 SD 卡可用 |
|---|---:|---|---|
| 瀏覽器（預設） | 10 分鐘 | USB 或 Wi-Fi 傳送 PCM，在瀏覽器組成 WAV，再下載到手機／電腦 | 是 |
| 內建 Flash | 2.048 秒 | 先錄入 64 KiB RAM；停止後保存裝置最新一段，重開機後可下載 | 是 |
| microSD（選用） | 10 分鐘 | 建立 `REC00001.WAV` 等新檔，不覆蓋既有檔案 | 否 |

瀏覽器與 SD 的上限可由 `CONFIG_PCB2_RECORD_SECONDS` 調成 10–600 秒。Flash 的 RAM 限制固定為 32,768 個樣本，實機已確認 2 MB Quad PSRAM，錄音緩衝優先使用 PSRAM，沒有可用 PSRAM 時回退至內部 RAM。

**EEPROM／NVS 適合按鍵與效果設定；音訊由獨立 Flash partition 保存。** 現有硬體證據沒有額外 EEPROM，因此沒有假設存在未接線的晶片。

### 瀏覽器錄音

錄音期間請保持頁面在前景與 USB／Wi-Fi 連線。裝置的串流緩衝約 512 ms；傳輸中斷或瀏覽器讀取太慢時會停止並回報資料遺失，不提供看似完整的損壞錄音。完成後按「下載本次瀏覽器錄音」。重新整理或關閉網頁會失去尚未下載的瀏覽器錄音。

串流有每次錄音的 owner ID，其他頁面無法拿走該段的 PCM。目的地每次錄音前可選；錄音進行中先停止，才可切換。

### 內建 Flash

4 MB Flash 中保留 `recording` partition，位置 `0x210000`、大小 `0x40000`。分成兩個 128 KiB slot，交替保存；每段附 CRC32，最後才提交 metadata。保存失敗或在提交前斷電時，可保留先前有效的一段。開機選擇最新的有效 slot，網頁提供 `INTERNAL.WAV` 下載。

錄音期間先用 RAM；停止後才進行 Flash erase／write。保存階段可能短暫影響按鍵、LED 與音訊的即時性，實機時間尚未量測。介面保留到保存完成才允許下一段錄音。這裡提供最新錄音下載，沒有多段檔案管理介面。

### microSD

**一般開機不嘗試掛載 SD；若已保存的自訂音效指向 SD，開機會嘗試載入該音效。** 插入可用卡片後，按「重新偵測 SD」，成功才啟用 microSD 選項。偵測失敗仍可選瀏覽器或 Flash。程式不格式化卡片，並以 exclusive create 避免覆寫。

停止錄音時會更新 WAV header 並 flush／sync。若寫入途中斷電，SD 上可能留下未完成檔案；SD 沒有 Flash backend 的雙 slot 提交保護。

## 自訂按鍵音

可在網頁上傳瀏覽器可解碼的 WAV／MP3 等音檔（來源檔最多 20 MB），或使用最新的瀏覽器／Flash／SD 錄音。音檔在瀏覽器本機解碼，選起點與最多 2 秒的片段，再轉為 16 kHz mono PCM16；可選去除直流偏移後正規化。先選第 1～4 顆鍵，可分別保存片段；共用音效供未另設聲音的鍵使用。選檔與裁切後可先在電腦試聽，保存時自動選用自訂音效。每顆鍵也能恢復使用共用音效。

Flash 自訂音效使用 `key_sound` partition：起點仍為 `0x250000`，v9 大小改為 `0x140000`，結束於 `0x390000`。前 `0x40000` 保留 v7／v8 的共用音效，後方四組各有兩個 `0x20000` slot，逐鍵 CRC／最後提交 metadata；原 NVS、factory app、recording partition 位址不變。首次更新 v9 必須備份並確認擴充空間未使用，同時更新分割表及 app，不能只寫 app。音效緩衝以 2 KiB 分段配置，優先使用 PSRAM。SD 保存以 exclusive create 建立新的 `KEY00001.WAV`，網頁列出根目錄最多 32 個 REC／KEY WAV（最多掃描 256 個目錄項目），可經 USB 下載。

`POST /api/sound/begin` 新增可選 `key`（整數 0～3），省略時沿用共用音效；`POST /api/sound/default` 接受 `{ "key": 0 }` 恢復該鍵共用音效。`custom_sound.per_key` 表示分割區是否支援，`custom_sound.keys[4]` 回報每鍵實際音效、來源及 CRC。舊分割表仍可開機及上傳共用音效，但會拒絕個別鍵上傳。

合成聲與自訂聲均以 32-bit 累加，最後才進入同一音量限制器：上限 28000 PCM16、立即降低增益、約 50 ms 釋放。低音量訊號不變，多鍵結束時不會立刻跳回最大音量。實際喇叭音質仍需聽感確認。

USB 上傳逐區塊核對 CRC，再核對完整音效。相同 owner／內容的 begin、chunk、commit 可安全重送；代理工具最多重送 5 次暫時連線或裝置 CRC 錯誤。不同內容的重複區塊會拒絕。實機曾出現間歇區塊 CRC 錯誤，原因仍待排查；重送沒有取消完整檔案校驗。

目前 SD 使用 400 kHz，8 GB FAT32 卡曾通過錄音讀回，但仍間歇出現 32 MB 容量與掛載失敗，尚未修復。Flash 自訂音效、錄音、重啟恢復及下載已通過實機測試。

## 程式結構

| 檔案 | 職責 |
|---|---|
| `main/app_main.c`、`controller.c` | 初始化、NVS 設定、按鍵輪詢、LED 工作 |
| `main/app_logic.c` | 可在主機測試的 HID 報告、效果、PCM、WAV、CRC 邏輯 |
| `main/usb_keyboard.c` | TinyUSB HID + CDC 描述符與按鍵報告 |
| `main/usb_control.c`、`app_api.h` | USB CDC 命令、監測 PCM 與錄音傳輸；與 HTTP 共用狀態和控制邏輯 |
| `main/audio_worker.c` | I²S 收音、音效混音、音量與降採樣 |
| `main/mic_monitor.c` | 最新 PCM 視窗及不消耗資料的監測讀取 |
| `main/recorder.c` | 錄音狀態、佇列、瀏覽器串流、SD WAV 與下載互斥 |
| `main/flash_store.c` | Flash 最新錄音雙 slot、CRC、提交與恢復 |
| `main/key_sound.c` | 自訂音效分段緩衝、Flash／SD 保存與 WAV 載入 |
| `main/device_control.c` | USB 控制與 1200 baud 下載模式、正常重啟 |
| `main/web_server.c` | Wi-Fi AP、HTTP API 與內嵌網頁 |
| `main/web/` | 完全離線的 HTML／CSS／JavaScript |

按鍵工作每 5 ms 輪詢，board library 以 20 ms 穩定時間去彈跳；LED 約每 25 ms 更新。按鍵與音訊在 core 1，錄音工作在 core 0，檔案操作不放在按鍵 callback 中。

### HTTP API

所有 POST 使用 `Content-Type: application/json`、`X-PCB2-Control: 1`；限制 body 1–1536 bytes，拒絕未知、重複、不完整或超出範圍的設定。服務沒有啟用跨來源 CORS。

| 方法／路徑 | 內容 |
|---|---|
| `GET /api/state` | 設定、按鍵、音量、USB 與錄音狀態 |
| `GET /api/microphone` | 最新最多 1024 個 PCM16 LE 樣本；`X-PCB2-Sample-Rate` 為 16000、`X-PCB2-Frames` 為累計樣本數、`X-PCB2-Age-Ms` 為資料年齡；無新樣本或超過 1 秒回傳 503 |
| `POST /api/config` | 完整設定交易，需包含下面全部九個欄位 |
| `POST /api/save` | `{}`，寫入 NVS |
| `POST /api/trigger` | `{"key":0}`，0–3；測試 LED／音效 |
| `POST /api/record` | `{"action":"start","target":"browser","owner":"0123456789abcdef"}`；target 可為 `browser`、`flash`、`sd` |
| `POST /api/record` | `{"action":"stop"}` |
| `POST /api/sd` | `{}`，要求 SD 掛載 |
| `POST /api/device/restart` | `{"mode":"bootloader"}` 或 `{"mode":"run"}`；忙碌時拒絕 |
| `POST /api/sound/begin`、`chunk`、`commit`、`cancel` | 自訂音效 owner／分段 CRC 上傳；可保存到 Flash 或 SD |
| `GET /api/sd/files` | 根目錄 REC／KEY WAV 清單 |
| `GET /api/audio` | `X-PCB2-Recording` 帶 owner；最多 1024 個 PCM16 樣本；header 回傳狀態、總樣本與遺失數 |
| `GET /api/recording.wav` | 下載裝置最後保存的一段 Flash／SD WAV；須先完成錄音 |

預設完整設定：

```json
{
  "led_mode": 4, "brightness": 64, "speed": 80,
  "volume": 10, "mic_gain": 2, "sound": 2,
  "color": [120, 88, 255],
  "keycodes": [104, 105, 106, 107],
  "modifiers": [0, 0, 0, 0]
}
```

`modifiers` 各 bit 為左 Ctrl／Shift／Alt／GUI、右 Ctrl／Shift／Alt／GUI。Web App 提供左側修飾鍵 checkbox，會保留由 API 設定的右側 bit。

## 本機預覽與驗證

從專案根目錄啟動：

```powershell
python -m http.server 8027 --bind 127.0.0.1 --directory firmware/keyboard/main/web
```

開啟 `http://127.0.0.1:8027/?demo=1`。**展示模式的音量、按鍵、保存和錄音都是模擬資料**，不控制硬體，也不驗證 MCU 的 HTTP handler。沒有 `?demo=1` 時，頁面會向所在主機請求實際 API；單純靜態預覽伺服器會顯示裝置離線。

軟體測試與實機待驗項目見 [VALIDATION.md](VALIDATION.md)，本次建置摘要見 [build.log](build.log)，燒錄檔與雜湊見 [manifest.json](../artifacts/keyboard/manifest.json)。

## 官方相依與參考

- [ESP-IDF 5.5 HTTP Server](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/protocols/esp_http_server.html)
- [ESP-IDF 5.5 Partition API](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/storage/partition.html)
- [ESP-IDF 5.5 NVS](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/storage/nvs_flash.html)
- [官方 TinyUSB HID 範例](https://github.com/espressif/esp-idf/tree/v5.5/examples/peripherals/usb/device/tusb_hid)及 [CDC console 範例](https://github.com/espressif/esp-idf/tree/v5.5/examples/peripherals/usb/device/tusb_console)

固定相依版本：ESP-IDF 5.5.0、`esp_tinyusb` 1.7.6~2、`tinyusb` 0.17.0~2、`led_strip` 3.0.3。

### USB CDC 協定

請求是 `PCB2? ` 後接單行 JSON（`id`、`path`、選用的 `body`），以 LF 結束；最多 1699 bytes，不含 LF。回應是 `PCB2_RPC ` 後接 JSON，含 `id`、`protocol:1`、`status` 和 `data`／`error`。介面使用 DTR=true、RTS=false；不要同時使用串列監看工具占用埠。

狀態與設定命令沿用上述 `/api/` 路徑。麥克風與瀏覽器錄音資料以 Base64 編碼 PCM，附 `bytes`、標準 CRC32 和樣本 metadata；接收端拒絕長度、CRC 或過期資訊不符的音訊。裝置檔案下載使用 `/api/file/begin`、`read`、`end`；2 秒沒有新讀取會釋放下載 session。傳輸出錯不自動重送有副作用的控制命令，以免重複觸發或錄音。

### 麥克風聲道診斷

`POST /api/microphone/channel`：`{"slot":"left"}` 或 `{"slot":"right"}`，HTTP 與 USB 均可用。未知欄位、重複欄位或其他值拒絕；錄音中回覆 409。切換不改 gain、I2S 時鐘、NS4168 輸出或 NVS。`mic_slots` 的 AC dBFS 未乘數位增益，與網頁的 16 kHz／增益後音量不可直接比較。規格書表格與本板訊號不一致，須以實測及腳位檢查判斷，不能只看料號推定。

## v10 免背景工具的文字與巨集

使用公開 HTTPS 網站、桌面版 Chrome／Edge 和 USB 資料線。首次授權 USB 後，網站讀取及保存設定；動作在板子執行，無需 Python、localhost 或常駐輸入工具。瀏覽器仍負責必要的 USB 通訊、畫面及音訊檔案處理，並不是雲端伺服器直接存取電腦的 USB。

原有 `{name,steps}` program 完全保留，新增選填 `text_mode`：`ascii`（預設）、`linux`、`macos`，同樣計入 1200-byte 限制。英文依美式鍵盤配置輸出，需切到對應英文／Unicode 輸入來源。ASCII 字母會參考主機 Caps Lock LED。Linux Unicode 模式送出 Ctrl+Shift+U／十六進位碼／Enter，需目標輸入環境支援；macOS 需先新增並切換 Unicode Hex Input，目前只接受 U+FFFF 以內字元。整段巨集執行前先檢查，未選模式的中文、macOS 模式的 emoji 會整段拒絕，避免執行前半段後才失敗。介面在儲存時也提示這些限制，原有中文內容仍可讀取。

Windows 未提供在所有軟體通用的免工具中文字串輸入方法；本版不以 Alt+X 或需要登錄檔變更的按法假裝通用支援。參考：[Unicode 官方 FAQ](https://www.unicode.org/faq/font_keyboard.html)、[Ubuntu 字元輸入](https://help.ubuntu.com/stable/ubuntu-help/tips-specialchars.html.en)、[Microsoft HexToUnicode IME](https://learn.microsoft.com/en-us/windows/win32/intl/hextounicode-ime)。Linux／macOS 系統輸入模式目前只有主機邏輯測試，尚未三平台實測。

HID 使用 report 1：8 個修飾鍵與 224-bit NKRO bitmap；report 2：6 個媒體鍵位元，同時組合最多 16 鍵不再截為 6 鍵。改為 report protocol，沒有 BIOS／UEFI boot-keyboard 相容承諾。步驟按下與放開各至少 30ms，只有 TinyUSB 接受 keyboard／consumer report 後才開始計時。按住實體鍵不重複觸發；每次執行使用獨立 program snapshot。一次執行一個巨集，忙碌時其他巨集按下會略過並計數，不排隊；普通實體按鍵中止當前巨集，避免修飾鍵混入文字。USB 斷線／暫停、2 秒無法提交 HID 或執行超過 180 秒時取消，不在重連後補送。

`/api/state.macros` 保留 version 1 與 enabled，新增 `execution:"device"`、busy、completed、failed、dropped、last_key、result。舊 host／ack lease API 回覆 invalid state，event API 無事件，避免舊背景程式重複輸入。網頁 `/api/trigger` 仍然只測試 LED／音效，不能遠端觸發電腦輸入。NVS namespace、設定 blob、Flash 錄音、每鍵音效與 v9 分割表不變；從 v9 只更新 0x10000 app。
