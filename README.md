# tiny_car

ESP32-S3 雙馬達遙控車 firmware，透過 L298N 驅動兩顆直流馬達，由 host（PC）經串口下指令控制每顆馬達的轉速與方向。

基於 ESP-IDF v5.4（使用 workspace 根目錄的 esp-idf）。

## 硬體架構

```
        UART (USB)
Host ◄────────────► ESP32-S3 ──PWM(ENA/ENB)──► L298N ──► Motor A (左)
                            └──GPIO(IN1..IN4)─┘      ──► Motor B (右)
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

燒錄後打開串口（`idf.py flash monitor`），以純文字一行一個指令：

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
├── sdkconfig.defaults      # 預設 target = esp32s3
├── main/
│   ├── CMakeLists.txt
│   ├── main.c              # app_main、指令解析、console task
│   ├── motor.c             # L298N 馬達驅動（LEDC PWM + GPIO 方向）
│   └── motor.h
└── README.md
```
