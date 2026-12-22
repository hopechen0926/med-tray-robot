# A3 任務管理與互動模組（主控）

長照送藥托盤機器人的 A3 子系統：整個送藥任務的主控。用觸控 LCD 和護理師、長者互動，指揮 A1 移動、請 A2 數藥丸，比對前後顆數判斷長者有沒有拿對藥，有異常就響鈴、亮紅燈、通報照顧者。程式依 MIAT 高階合成架構撰寫（`grafcet0()` 是 Controller，`action0()` 是 Datapath，`commTask()` 是並行的通訊分支）。

## 檔案

| 檔案 | 內容 |
| --- | --- |
| `A3_TaskManager.ino` | Grafcet0 主控制器、各步驟動作、A1／A2 通訊與心跳、取藥判斷 |
| `A3State.h` | **設定**（連線方式、腳位、床位名稱、逾時秒數）與共用變數 |
| `UI.h` | 觸控 LCD 各步驟的畫面與按鈕、蜂鳴器、LED |
| `test/` | 電腦上的流程模擬（假的 A1、A2 照協定回覆），Arduino IDE 不會編譯這個資料夾 |

函式庫：**TFT_eSPI**，用第 7 週設定好的 `User_Setup.h`，並確認裡面有 `#define TOUCH_CS 16`。開發板選 **ESP32S3 Dev Module**，esp32 套件 **2.0.14**。

## 接線（★ 待確認，以實際接線為準）

| 元件 | ESP32-S3 |
| --- | --- |
| 觸控 LCD | 同第 7 週：CS 10、MOSI 11、SCLK 12、MISO 13、DC 9、RST 8、T_CS 16 |
| 接 A1（Serial1） | RX 17 ← A1 的 TX 21；TX 18 → A1 的 RX 18 |
| 接 A2（Serial2） | RX 6 ← A2 的 TX 21；TX 7 → A2 的 RX 18 |
| 無源蜂鳴器 | 15 |
| 綠燈、紅燈（串 220 Ω） | 1、2 |

三塊板子的 **GND 要接在一起**，TX 接對方的 RX。

## Grafcet0

| 步驟 | 動作 | 轉移條件 → 下一步 |
| --- | --- | --- |
| X0 初始化 | LCD、觸控校正、LED | initDone → X1 |
| X1 待命裝藥 | 記錄上一趟結果；顯示「裝好藥按 LOADED」 | 按 LOADED → X2 |
| X2 記錄基準 | 送 `BASE` 給 A2 | 收到 `BASE,n1,n2,n3` → X3；A2 錯誤、5 秒沒回、離線 → X7 |
| X3 選擇床位 | 顯示三格顆數；空的格子按鈕變灰 | 按 Bed 1～3 → X4；按 RECOUNT → X2 |
| X4 移動中 | 送 `GO,n` 給 A1；受阻時顯示 | 收到 `ARRIVED` → X5；A1 錯誤或離線 → X7 |
| X5 等待簽收 | 嗶一聲，顯示「請從第 n 格取藥」，每 10 秒再嗶 | 按 TAKEN → X6；120 秒沒按 → X7 |
| X6 拍照驗證 | 送 `CHECK` 給 A2，比對基準 | 正確 → X8；藥還在且提醒未滿 2 次 → X5；提醒 2 次後還在、拿錯格、A2 沒回 → X7 |
| X7 通報異常 | 紅畫面、紅燈、每 3 秒響、通知照顧者 | 按 HANDLED：車子還在床邊 → X8；車子停在半路或已在護理站 → X1 |
| X8 返回 | 送 `BACK` 給 A1 | 收到 `HOME` → X1；A1 錯誤或離線 → X7 |

**取藥判斷**（第 k 床對應第 k 格）：

- 別的格子顆數變少 → **WRONG SLOT**（拿錯格）
- 第 k 格變成 0，別格沒少 → **OK**
- 第 k 格還有藥 → 再提醒；提醒 2 次後還在 → **PILLS NOT TAKEN**

**心跳**：每秒送 `PING` 給 A1、A2，3 秒沒收到任何回覆就算離線，狀態列的 A1／A2 燈變紅。

**半路出錯**：A1 在去程回報錯誤（例如 `ERR,TIMEOUT`）或回程失敗時，車子停在半路、沒辦法自己回來，畫面會提示「Bring the robot back by hand」，按 HANDLED 後直接回待命。

## 還沒接 A1、A2 時怎麼測

`A3State.h` 的 `LINK_MODE` 設 `1`（A1、A2 都用 USB 假裝）。A3 送給 A1、A2 的指令會印在 Serial Monitor（例如 `>A1 GO,2`），你在 Serial Monitor（115200，換行選 NL）輸入 A1、A2 的回覆：

```
（按 LOADED）        → 看到 >A2 BASE
A2:BASE,2,3,1        → 畫面顯示三格顆數
（按 Bed 2）          → 看到 >A1 GO,2
A1:BLOCKED           → 畫面顯示受阻
A1:RESUMED
A1:ARRIVED,2         → 畫面請長者取藥
（按 TAKEN）          → 看到 >A2 CHECK
A2:CHECK,2,0,1       → Thank you，看到 >A1 BACK
A1:HOME              → 回到待命
```

改成 `A2:CHECK,2,3,1` 可測「藥沒拿」，`A2:CHECK,2,0,0` 可測「拿錯格」。

**第一次上傳**：`TOUCH_CAL` 全部是 0 時，開機會要你依序點四個角做觸控校正，Serial Monitor 會印出一行 `TOUCH_CAL = {…};`，把它貼回 `A3State.h`，以後就不用再校正。

## 要調的地方（都在 `A3State.h`）

| 項目 | 變數 |
| --- | --- |
| 床位顯示名稱 | `BED_NAME` |
| 多久沒簽收就通報 | `SIGN_TIMEOUT_MS`（預設 120 秒，Demo 時可改短） |
| 提醒幾次才通報 | `MAX_REMINDERS` |
| 連線方式 | `LINK_MODE`：1 = A1、A2 都用 USB 假裝；2 = A2 真的接上、A1 用 USB 假裝；3 = A1 真的接上、A2 用 USB 假裝；0 = 三塊整合（Demo 用 0）。開機時 Serial Monitor 會印出目前的 `LINK_MODE`，燒錄後先確認 |
| 推播到手機 | 在 `A3_TaskManager.ino` 的 `notifyCaregiver()` 加上 WiFi 通知（目前只印在 Serial） |

LCD 內建字型不支援中文，所以畫面用英文。

## 電腦模擬

```bash
cd test
g++ -std=c++17 -I. -o task_sim task_sim.cpp && ./task_sim
```

測試 10 個情境：正常送藥、藥沒拿（提醒兩次後通報）、拿錯格、120 秒沒回應、途中受阻、A1 途中出錯、RECOUNT、A2 斷線、A2 沒回 CHECK、回程失敗。
