# 長照送藥托盤機器人 — 程式總覽

三個子系統各用一塊 ESP32-S3，彼此用 UART 溝通。每個資料夾都可以單獨上傳、單獨測試，各自的 README 有接線、Grafcet 和調整方式。

| 資料夾 | 子系統 | 負責的事 |
| --- | --- | --- |
| `A1_Navigation/` | A1 自主移動與避障 | 照路線開到床邊、避障、回護理站 |
| `A2_TrayVision/` | A2 托盤視覺確認 | 拍藥盤、三格各數幾顆藥丸 |
| `A3_TaskManager/` | A3 任務管理與互動（主控） | 觸控 LCD、指揮 A1／A2、判斷有沒有拿對藥、通報 |

開發板一律選 **ESP32S3 Dev Module**，esp32 套件 **2.0.14**。

## 三塊板子怎麼接

```
            A3（主控 + 觸控 LCD）
   Serial1  TX18 ──────▶ RX18  A1（車子）
            RX17 ◀────── TX21
   Serial2  TX7  ──────▶ RX18  A2（相機）
            RX6  ◀────── TX21
            GND ─────── GND ─────── GND   （三塊一定要共地）
```

## 腳位總表（★ 待確認，以實際接線為準）

| 板子 | 用途 | 腳位 |
| --- | --- | --- |
| A1 | L298N 左輪 ENA / IN1 / IN2 | 4 / 5 / 6 |
| A1 | L298N 右輪 IN3 / IN4 / ENB | 7 / 15 / 16 |
| A1 | 測速模組左 / 右 | 1 / 2 |
| A1 | I2C（MPU9255、VL53L0X）SDA / SCL | 8 / 9 |
| A1 | 接 A3 RX / TX | 18 / 21 |
| A2 | OV7725 相機 | 4～17（同第 12 週，整塊板子給相機用） |
| A2 | 接 A3 RX / TX | 18 / 21 |
| A3 | 觸控 LCD | CS 10、MOSI 11、SCLK 12、MISO 13、DC 9、RST 8、T_CS 16 |
| A3 | 接 A1 RX / TX | 17 / 18 |
| A3 | 接 A2 RX / TX | 6 / 7 |
| A3 | 蜂鳴器 / 綠燈 / 紅燈 | 15 / 1 / 2 |

避開 GPIO 0、3、45、46（開機設定腳）和 19、20（USB）。

## 通訊協定

115200 baud，一行一筆，欄位用逗號分隔；`#` 開頭的行是除錯訊息，收到的一方直接忽略。

| 方向 | 訊息 | 意思 |
| --- | --- | --- |
| A3 → A1 | `GO,<床號>` | 去第幾床（1～3） |
| A3 → A1 | `BACK` | 沿原路回護理站 |
| A3 → A1 | `STOP` | 立刻停車 |
| A1 → A3 | `ARRIVED,<床號>` | 到床邊了 |
| A1 → A3 | `HOME` | 回到護理站 |
| A1 → A3 | `BLOCKED` / `RESUMED` | 前方有障礙物停下 / 淨空繼續走 |
| A1 → A3 | `ERR,<原因>` | `BAD_BED` 床號錯、`NO_ROUTE` 沒有去程紀錄可回、`STOPPED` 被 STOP、`TIMEOUT` 某段走太久 |
| A3 → A2 | `BASE` | 出發前拍一張，當基準 |
| A3 → A2 | `CHECK` | 簽收後再拍一張 |
| A2 → A3 | `BASE,n1,n2,n3` / `CHECK,n1,n2,n3` | 三格各幾顆 |
| A2 → A3 | `ERR,<原因>` | `NO_FRAME` 拍不到、`CAMERA` 相機初始化失敗 |
| A3 → A1、A2 | `PING` | 每秒一次心跳 |
| A1、A2 → A3 | `PONG` | 心跳回覆；3 秒沒回覆就算離線 |

A2 只負責數顆數，**有沒有拿對藥由 A3 判斷**。

## 一趟送藥的流程

1. 護理師把藥放進托盤三格，按 **LOADED** → A3 送 `BASE`，A2 回 `BASE,2,3,1`
2. 護理師按 **Bed 2** → A3 送 `GO,2`，A1 照路線開過去（有障礙物會 `BLOCKED` → `RESUMED`）
3. A1 回 `ARRIVED,2` → LCD 請長者從第 2 格取藥，蜂鳴器提醒
4. 長者取藥後按 **TAKEN** → A3 送 `CHECK`，A2 回 `CHECK,2,0,1`
5. A3 判斷：第 2 格變 0、別格沒少 → Thank you，送 `BACK`
6. A1 回 `HOME` → A3 記錄「第 2 床 OK」，回到待命

藥沒拿、拿錯格、長者沒回應、任何一塊板子出錯或斷線，A3 都會進入通報畫面（紅畫面、紅燈、蜂鳴器），照顧者按 **HANDLED** 後結束。

## 整合步驟建議

1. **各自測**：三個模組的 `LINKS_ON_USB`／`A3_LINK_UART` 都先保持測試模式，用 Serial Monitor 打指令（各 README 有範例）。
2. **A3 + A2**：A2 改 `A3_LINK_UART 1`、A3 改 `LINKS_ON_USB 0`，接 TX/RX/GND。A1 還沒接時，A3 狀態列的 A1 會是紅燈，按 Bed 後會通報 A1 OFFLINE，這是正常的。
3. **A3 + A1**：A1 改 `A3_LINK_UART 1`，接上後跑完整流程。
4. **實地調路線**：依 Demo 場地量距離，改 A1 的 `ROUTE_BED1`～`ROUTE_BED3`。

## 電腦上的測試

每個模組的 `test/` 資料夾都有模擬程式，不用硬體就能驗證流程（需要 g++）：

```bash
cd A1_Navigation/test  && g++ -std=c++17 -I. -o nav_sim nav_sim.cpp && ./nav_sim
cd A2_TrayVision/test  && g++ -std=c++17 -I. -o test_vision test_vision.cpp && ./test_vision
cd A2_TrayVision/test  && g++ -std=c++17 -I. -o grafcet_sim grafcet_sim.cpp && ./grafcet_sim
cd A3_TaskManager/test && g++ -std=c++17 -I. -o task_sim task_sim.cpp && ./task_sim
```

**注意**：這些模擬只驗證流程邏輯，程式還沒用 Arduino IDE 實際編譯過；第一次上傳時如果有編譯錯誤，把錯誤訊息貼上來就可以修。
