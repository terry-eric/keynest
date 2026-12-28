# KeyNest 網頁 USB 控制台

控制台以「連接鍵盤 → 設定按鍵 → 儲存變更」為主要流程，分成按鍵、動作總表、燈光音效、音訊與錄音四頁。未連線時只顯示簡潔的連接卡片，隱藏尚不可用的鍵盤與編輯器；連線後縮成狀態列，顯示 USB 與文字／巨集是否可用。左側 2×2 鍵帽選擇要編輯的鍵，右側直接選快捷鍵、多鍵組合、輸入文字或連續動作。主要操作只有「儲存到鍵盤」，暫時套用收在更多裝置選項；儲存期間暫停編輯，完成後恢復操作。

維持 `firmware/keyboard/main/web/app.js` 的音效、錄音與普通快捷鍵行為，建置時重用其功能面板與 control IDs；新的 `studio.js` 負責分頁、快捷鍵擷取與巨集編輯。v8 加入獨立 NVS 巨集保存和實體鍵事件，不改分割區、原設定 blob、Flash 錄音或按鍵音儲存區。

R4 自 v19 起多一個「螢幕」頁，三組情境各自選擇按鍵提示、會議狀態、彈奏混音或桌面留言牌，並預覽和韌體相同的繪圖結果。只在連接回報 `firmware.screen` 的板子時可以儲存。原版 PCB2 沒有螢幕，維持 v18。兩種板型的最新版本分別記在 `quick-flash.js` 的 `latest`，須與發布映像一致。

「節目庫」頁只在連接回報 `firmware.show` 的 R4（v20 起）或展示模式時出現。`show-engine.js` 與韌體 `show.c` 使用相同的整數運算，修改時兩邊須一起改，並以 `python r4/tools/test-show.py` 逐張比對。上傳的檔案在瀏覽器轉成分格動畫，再以 1024 位元組分塊經 USB 存入鍵盤；中斷後重新連接可以直接重傳。`node tools/test-show.cjs` 單獨檢查網頁的部分。頁面左邊是預覽，右邊分成「節日、節目、設定」三個分頁；修改會自動儲存，鍵盤正忙時幾秒後再試。

「螢幕」頁的「AI 用量」只在連接回報 `firmware.usage` 的 R4（v25 起）或展示模式時出現。預覽使用範例數字，實際用量由 `r4/tools/usage-feed.py` 直接傳給鍵盤，不經過網站。這裡可以選擇 Codex、Claude 或並排，並複製一段給 Codex 或 Claude Code 的設定提示詞。提示詞會下載同一個網站上的 `usage-feed.pyz`，由 `build-web-console.py` 用 `usage-feed.py` 和 `vendor/pyserial-3.5.zip` 打包。

R4 v24 起，每個節日可以選「預設」或「我的影片」，影片在節日那一列直接上傳。按鍵設定與動作總表多了「鍵盤控制」，可調整鍵盤音量、按鍵燈光與麥克風增益，需要連接回報 `macros.adjust` 的板子才能儲存。

v18 支援四鍵自動混音，在燈光與音效分別選音色、上傳、調音及試聽，保存到裝置後依情境記憶參數。

v17 以原聲鋼琴取樣取代和弦。更新視窗可播放由韌體混音程式產生的八秒試聽檔。取樣為 Alexander Holm 的 [Salamander Grand Piano](https://github.com/Tonejs/audio/tree/master/salamander)，[CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)，經剪輯、移調、濾波、重採樣與混音。

v16 在板上自動平衡兩到四鍵的內建與自訂音效。USB 音樂於平衡後另行混入，再由共用限幅器限制最大值。無須使用者調整音量或開啟網站。

原版 PCB2 4 MB 和 R4 v8 8 MB 自 v15 起透過 USB Audio Class 1.0 提供 48 kHz／16 bit 收音與播放。安裝後在系統音效設定選 KeyNest Audio，網站只在設定與診斷時需要。音訊與錄音頁顯示板上回報的啟用、靜音、封包及中斷計數。測試音從電腦預設裝置播放。原版使用 ZTS6672，R4 確認實裝 U10 後仍需以真人錄音與實際播放驗收。網頁燒錄維持原分割表，選「只覆蓋韌體」可保留相容板的設定與音檔。

首頁「連接 KeyNest」會依 USB 模式開啟設定或燒錄視窗。單純連接不會寫入。右上角「韌體更新」和兩款板子共用的燒錄網址都開同一個視窗，手動救援預設收合。網址為 `/keynest/?update=auto`。按下「一鍵燒錄」才啟動。已連接或選取的相容 KeyNest 會先回報板型與狀態，網站核對映像、檢查是否有未儲存設定或進行中的操作，再送一次下載模式指令。瀏覽器已授權且能唯一辨識新出現的下載埠時自動接續。首次使用或重新枚舉後，可能要另選 USB JTAG/serial。一般更新不需操作 BOOT。

一鍵流程不做全片清除。4 MB 現有相容鍵盤只寫應用程式，R4 使用保留資料模式。兩者都會核對保留區。全空白板在同一視窗依容量提示核對板型，確認才安裝。容量本身不能辨識硬體。原版與 R4 舊連結仍限定各自板型。對無法辨識的資料不自動覆寫。故障、無法進入下載模式或未提供控制協定時保留手動救援。模擬測試用 Chrome 與 playwright-core，建置後從專案根目錄執行 `node tools/test-quick-flash.cjs "" pcb`，情境可換成 r4、auto8、connected、auth、cancel、blank4、blank8、blankAuto、blankLive8、blankCancel、home、blankHome、wrong、dirty、protected、newer、other、current8、newer8。這些測試不操作實體 USB。

兩種板型的網頁燒錄皆使用 rom-connect.js，僅處理所選 303A／1001。先不重置進行同步，未收到有效回覆時釋放連接埠並對同一埠執行一次 esptool-js USB JTAG 重置。同步回覆等待上限改為 350 ms。確認晶片後不再自動重試寫入。KN-OPEN／KN-BUSY 先釋放序列埠。KN-SYNC／KN-PARTIAL 先拔線，按住 BOOT 插回 USB，等兩秒再放開，重新選擇插入後出現的裝置。KN-LINK／KN-RESET 請重新進入下載模式。以 node tools/test-rom-connect.cjs 模擬正常、慢速、重試、無回覆、部分回覆及連接埠被占用。

唯一正式網址：[KeyNest 控制台](https://demo.terry878.org/keynest/)。GitHub 專案網站連結與原 [GitHub Pages](https://terry-eric.github.io/keynest/) 均導向此網址。Cloudflare Worker 只接收 `/keynest*` 與 `/KeyNest*` 前綴；`/KeyNest`、`/KeyNest/*` 以 308 轉至小寫正式網址，避免品牌大小寫落到作品首頁。已移除 `/pcb2`、`/pcb2/*` 舊路由及資源；同網域 `/roomly`、`/trip` 維持原服務。

使用電腦版 Chrome 或 Edge，以 USB 資料線連接已燒錄支援 PCB2 RPC 的板子。第一次按「連接鍵盤」，授權執行中 VID 303A，PID 4005（既有版本）或 4015（兩版 v15）的裝置。之後可手動選擇已授權裝置，或自動連接唯一的已授權裝置；多個候選不會任意選擇。ROM PID 1001 不用於控制。正式控制台只有 Web Serial 直連，不提供本機工具／另一個控制台的切換入口，也不載入 companion.js。

網頁先用 `/api/state` 核對 PCB2 協定，再提供按鍵、RGB、音效、即時麥克風、三種錄音及 WAV 下載。首次授權需要使用者操作，頁面不能繞過瀏覽器權限。若 USB 埠被 Python 預覽工具／Serial Monitor 占用，先釋放埠。此網頁的 `/api/*` 呼叫在瀏覽器轉成 USB RPC，不送往 Cloudflare；音檔在瀏覽器解碼與下載。

普通快捷鍵支援直接按下擷取，並增加符號／數字鍵盤選項。多鍵組合與巨集中的每個按鍵步驟亦可直接擷取，最多 16 鍵，支援移除、清除與取消。v10 的多鍵、文字與多步巨集直接由板子執行；舊版韌體會提示更新，原有巨集不會刪除。

介面依 frontend-design 與官方 gsap-core skill 整理。GSAP 3.15.0 隨控制台提供，用於進場、分頁滑入、鍵帽彈跳、設定區切換、展開內容、巨集步驟及擷取回饋。儲存中顯示轉圈，只有成功回應才顯示綠色完成回饋；RGB 彩虹／呼吸預覽跟隨選取的燈效。右上角「動畫開啟／關閉」立即生效並記住偏好；未手動選擇時遵循系統 reduced-motion，明確開啟時使用完整動畫。切換偏好與離開頁面會清理 GSAP context，快速連點不等待動畫完成。來源、雜湊與授權連結在 `vendor/README.txt`，不需執行時存取 CDN。

麥克風人聲問題、SD 不穩定及 USB 音效 CRC 根因仍未解決，見 `firmware/keyboard/VALIDATION.md`。Web Serial 主機測試不代表特定實板或瀏覽器授權已通過。

v9 音效頁可選第 1～4 顆鍵，各自上傳／裁切最多 2 秒音檔，先試聽再存到 Flash 或 SD，並可恢復共用音效。瀏覽器及 SD 錄音上限為 10 分鐘；Flash 短錄音仍為 2.048 秒。介面以裝置實際回報上限顯示，舊版韌體不會被誤標為 10 分鐘。

## KeyNest：單鍵、動作總表與更多按法

公開網站已改名 KeyNest，GitHub repository 為 `terry-eric/keynest`，正式網址為 <https://demo.terry878.org/keynest/>，原 Pages 網址轉到同一處。Cloudflare `/pcb2/` 舊入口已移除；舊的 GitHub Pages 專案網址不會隨 repository 改名自動轉址。

- **單鍵**：可選 A、Enter 或獨立的左右 Ctrl／Shift／Alt／Win。未啟用特殊按法時，按下維持、放開釋放；例如第 1 鍵 Ctrl、第 2 鍵 A，可合成 Ctrl+A。
- **動作總表**：28 個單鍵、快捷鍵、連續動作範例、Windows 程式與媒體動作。可以搜尋／分類，選第幾顆與短按／長按／雙擊，連續安排多顆，最後一次儲存；離線也能瀏覽。
- **連續動作範例**：全選並複製、貼上並送出（Enter 可能送出訊息）、常用英文回覆。每一步可編輯。
- **開啟應用程式**：Windows 的記事本、小算盤、檔案總管，或英文 `.exe` 絕對路徑；空格自動加引號。使用 Win+R → 等待 → 選取舊內容 → 輸入路徑 → Enter，需要美式英文輸入，沒有背景程式。網站儲存不會啟動程式，須按實體鍵。
- **v11 特殊按法**：每鍵可另設長按及連按兩下，長按 300–2000ms（預設 600），雙擊間隔 150–600ms（預設 300）。短按放開後執行；啟用雙擊時再等判定間隔。長按只執行一次，不會同時送出短按或雙擊。啟用後這顆鍵改為點按動作，不再當按住的修飾鍵；需要分開 Ctrl+A 時保持特殊按法關閉。

長按／雙擊可選總表動作、自訂按鍵組合與文字，或複製上方已編輯的多步巨集／自訂程式路徑。三種按法合計仍須在每鍵 1200 UTF-8 bytes 內。舊 v10 板子仍可用一般單鍵／巨集，但網站會阻止把特殊按法儲存到不支援的韌體。

## 建置與部署

正式建置預設維持 PCB2 v18、R4 v21 韌體通道；最新控制台可獨立更新。R4 v24 尚未完成實板驗收，僅在 GitHub 原始碼保留，需明確使用 `--r4-candidate` 建置至隔離目錄作為候選，不得直接上傳至正式站。正式建置檢查 v21 映像雜湊、下載連結、更新版本與較新版防降版。

```powershell
python tools/build-web-console.py
node tools/test-web-serial.cjs
node tools/test-keypad-web.cjs
node tools/test-custom-sound-web.cjs
node tools/test-studio.cjs
node tools/test-screen.cjs
node tools/test-actions.cjs
node tools/test-connection-view.cjs
python tools/test-web-console-build.py
python tools/test-macro-store.py
python tools/test-usb-macro.py
npx wrangler@4.151.0 deploy
```

`dist-web/` 是可再生成的唯一部署目錄，沒有備份、錄音、MCU 識別碼或 Cloudflare 憑證。`wrangler.jsonc` 使用既有 Cloudflare OAuth／環境設定，請勿把登入憑證放入 repository。另可將 `dist-web` 上傳到其他靜態 HTTPS 主機。

建置會把 `web-console/_redirects` 複製到部署根目錄，讓 `/KeyNest`、`/KeyNest/` 與其資源路徑轉至 `/keynest/`。大小寫入口也必須出現在 Worker routes；只有靜態轉址規則無法攔截原本由作品網站處理的請求。

路由使用結尾 `*`，讓沒有尾端斜線但帶查詢參數的 `/keynest?demo=1`、`/KeyNest?demo=1` 也能匹配；轉址保留參數。原因見 [Cloudflare 路由匹配規則](https://developers.cloudflare.com/workers/configuration/routing/routes/#matching-behavior)。不存在的 KeyNest 資源回傳 404。

本機測試：`python -m http.server 8032 --bind 127.0.0.1 --directory dist-web`，開啟 `http://127.0.0.1:8032/keynest/`。`?demo=1` 才會顯示合成資料，展示模式不會連接 USB。

`test-macro-store.py` 使用已下載的 ESP-IDF cJSON 和 `.tools/tcc` 的 Windows host compiler。C 邏輯以實際來源編譯，替代 NVS、時鐘與鎖；其他平台可沿用同一測試 C 檔搭配自己的 host compiler。

## v10 免背景工具的文字與巨集

使用公開 HTTPS 網站、桌面版 Chrome／Edge 和 USB 資料線。首次授權 USB 後，網站讀取及保存設定；動作在板子執行，無需 Python、localhost 或常駐輸入工具。瀏覽器仍負責必要的 USB 通訊、畫面及音訊檔案處理，並不是雲端伺服器直接存取電腦的 USB。

原有 `{name,steps}` program 完全保留，新增選填 `text_mode`：`ascii`（預設）、`linux`、`macos`，同樣計入 1200-byte 限制。英文依美式鍵盤配置輸出，需切到對應英文／Unicode 輸入來源。ASCII 字母會參考主機 Caps Lock LED。Linux Unicode 模式送出 Ctrl+Shift+U／十六進位碼／Enter，需目標輸入環境支援；macOS 需先新增並切換 Unicode Hex Input，目前只接受 U+FFFF 以內字元。整段巨集執行前先檢查，未選模式的中文、macOS 模式的 emoji 會整段拒絕，避免執行前半段後才失敗。介面在儲存時也提示這些限制，原有中文內容仍可讀取。

Windows 未提供在所有軟體通用的免工具中文字串輸入方法；本版不以 Alt+X 或需要登錄檔變更的按法假裝通用支援。參考：[Unicode 官方 FAQ](https://www.unicode.org/faq/font_keyboard.html)、[Ubuntu 字元輸入](https://help.ubuntu.com/stable/ubuntu-help/tips-specialchars.html.en)、[Microsoft HexToUnicode IME](https://learn.microsoft.com/en-us/windows/win32/intl/hextounicode-ime)。Linux／macOS 系統輸入模式目前只有主機邏輯測試，尚未三平台實測。

HID 使用 report 1：8 個修飾鍵與 224-bit NKRO bitmap；report 2：6 個媒體鍵位元，同時組合最多 16 鍵不再截為 6 鍵。改為 report protocol，沒有 BIOS／UEFI boot-keyboard 相容承諾。步驟按下與放開各至少 30ms，只有 TinyUSB 接受 keyboard／consumer report 後才開始計時。按住實體鍵不重複觸發；每次執行使用獨立 program snapshot。一次執行一個巨集，忙碌時其他巨集按下會略過並計數，不排隊；普通實體按鍵中止當前巨集，避免修飾鍵混入文字。USB 斷線／暫停、2 秒無法提交 HID 或執行超過 180 秒時取消，不在重連後補送。

`/api/state.macros` 保留 version 1 與 enabled，新增 `execution:"device"`、busy、completed、failed、dropped、last_key、result。舊 host／ack lease API 回覆 invalid state，event API 無事件，避免舊背景程式重複輸入。網頁 `/api/trigger` 仍然只測試 LED／音效，不能遠端觸發電腦輸入。NVS namespace、設定 blob、Flash 錄音、每鍵音效與 v9 分割表不變；從 v9 只更新 0x10000 app。

## GitHub Pages 轉址

`.github/workflows/pages.yml` 在 main 的介面或部署來源更新時，自動檢查並發布轉址頁，也能在 Actions 手動執行。原 `https://terry-eric.github.io/keynest/` 透過 HTML refresh 與明確的連結轉到 `https://demo.terry878.org/keynest/`，不再另外提供一個 USB 控制台。GitHub repository 的網站連結也使用 Cloudflare 網址。

`python tools/build-web-console.py` 預設只產生 Cloudflare 的 `dist-web/keynest/`，並移除舊的已知 `/pcb2/` 產物與標頭；若舊目錄包含非建置檔案或指向輸出目錄外則拒絕清理。`.assetsignore` 另排除 `pcb2/`，避免舊資源被誤上傳。

GitHub Actions 使用 `python tools/build-web-console.py --out .tools/github-pages --pages-redirect`，只上傳 `.tools/github-pages/keynest/index.html`。轉址輸出須和 Cloudflare 輸出分開；不包含韌體、錄音或 USB JavaScript，也不為整個 `demo.terry878.org` 設定 Pages CNAME。Cloudflare 的控制資料仍直接經瀏覽器 USB 傳送。
