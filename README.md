# tiny_car

ESP32-S3 雙馬達遙控車 firmware，透過 L298N 驅動兩顆直流馬達，由 host（PC）控制每顆馬達的轉速與方向。

基於 ESP-IDF v5.4（使用 workspace 根目錄的 esp-idf）。

控制通道（兩者並存，指令協定相同）：

1. **USB console**：原生 USB（USB Serial/JTAG）文字指令，除錯/接線測試用
2. **WiFi UDP**：車子自己開 SoftAP，host script 讀遊戲手把（Joy-Con / DualSense 等）後透過 UDP 送指令，車子可完全靠電池獨立運作

## 硬體架構

```
                        WiFi (UDP)
手把 ──BT/USB──► Host ──────────► ESP32-S3 ──PWM(ENA/ENB)──► L298N ──► Motor A (左)
                        │                  └──GPIO(IN1..IN4)─┘      ──► Motor B (右)
                        └── USB console（除錯用，可選）
```

- 速度：LEDC PWM，5 kHz、10-bit 解析度，輸出到 L298N 的 ENA / ENB
- 方向：GPIO 控制 L298N 的 IN1/IN2（馬達 A）、IN3/IN4（馬達 B）
- Host console：走原生 USB（USB Serial/JTAG），不接任何 UART 腳位即可下指令
- L298N 的 12V/5V/GND 請依馬達規格接線，ESP32-S3 與 L298N 必須共地

### 預設腳位

| 功能           | GPIO |
|----------------|------|
| ENA (馬達 A PWM) | 4    |
| IN1            | 5    |
| IN2            | 6    |
| ENB (馬達 B PWM) | 7    |
| IN3            | 8    |
| IN4            | 9    |

腳位定義在 `main/main.c` 上方的 `#define`，可依實際接線修改（可用範圍：GPIO0–9、21、44；請避開 strapping pins GPIO0/3，GPIO44 預設是 UART0 RXD）。GPIO21 與 GPIO44 目前保留未用。

## 指令協定

打開 USB 串口（`idf.py flash monitor`），或透過 WiFi UDP 送到 `192.168.4.1:3333`，格式相同——純文字一行一個指令：

| 指令 | 說明 |
|------|------|
| `M <0\|1> <speed>` | 設定單顆馬達（0=左/A，1=右/B），speed 為 -100..100 |
| `D <left> <right>` | 同時設定左右馬達速度 |
| `STOP` | 兩顆馬達停止 |
| `STATUS` | 回報目前速度 |
| `HELP` | 顯示說明 |

- 正值 = 前進，負值 = 後退，0 = 停止
- 每個指令會回應 `OK ...` 或 `ERR ...`

範例（前進 → 原地右轉 → 停止）：

```
D 60 60
D -50 50
STOP
```

任何會送純文字的工具都可當 host（`idf.py monitor`、`screen`、`minicom`、Python `pyserial` 等）。

## 無線控制（手把 → WiFi）

車子開機後會建立自己的 WiFi 熱點，host 連上後由 `host/tiny_car_control.py` 把手把的搖桿狀態轉成指令送過去：

- AP SSID：`tiny_car`，密碼：`tinycar123`（改 `main/main.c` 上方的 `CAR_WIFI_SSID` / `CAR_WIFI_PASS`）
- 車子的 IP 固定是 `192.168.4.1`，UDP port `3333`
- **安全機制**：最後一個網路指令超過 500 ms 沒更新就自動停車（斷線、script 掛掉都不會暴衝）；USB console 下的指令不受 watchdog 影響

```bash
# host 端（Mac/PC）
pip3 install pygame
python3 host/tiny_car_control.py
```

預設操控（可在 script 上方的常數調整）：

| 手把輸入 | 動作 |
|------|------|
| 左搖桿前後 | 油門（前進/後退） |
| 左搖桿左右 | 轉向（左右輪差速） |
| × / L1 / R1 | 煞車（STOP） |

不同手把的搖桿軸與按鍵編號可能不同，script 啟動時會印出偵測到的手把名稱與軸/按鍵數量，對應不到就改 `AXIS_*` / `BRAKE_BUTTONS`。

## 建置與燒錄

```bash
# 在 workspace 根目錄載入 esp-idf 環境
. /Users/toastcheng/dev/esp-idf/export.sh

cd tiny_car
idf.py set-target esp32s3   # 第一次建置才需要（sdkconfig.defaults 已預設）
idf.py build
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

## 專案結構

```
tiny_car/
├── CMakeLists.txt
├── sdkconfig.defaults      # 預設 target = esp32s3、console 走 USB Serial/JTAG
├── main/
│   ├── CMakeLists.txt
│   ├── main.c              # app_main、指令解析、console/UDP task、WiFi AP、watchdog
│   ├── motor.c             # L298N 馬達驅動（LEDC PWM + GPIO 方向）
│   └── motor.h
├── host/
│   └── tiny_car_control.py # host 端：手把搖桿 → UDP 指令
└── README.md
```
