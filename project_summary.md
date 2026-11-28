# 🌿 NHÀ KÍNH THÔNG MINH (NHÓM 3) — Tóm tắt thiết kế hệ thống

---

## 📋 Sơ đồ kết nối phần cứng (GPIO Mapping)

| Thiết bị | Chân ESP32 | Ghi chú |
|:---|:---|:---|
| DHT22 (DATA) | `GPIO 4` | Cảm biến nhiệt độ & độ ẩm không khí |
| FC-28 / Biến trở (SIG) | `GPIO 34` | Cảm biến độ ẩm đất (ADC, dùng 3.3V) |
| LCD 1602 (SDA) | `GPIO 21` | I2C Data |
| LCD 1602 (SCL) | `GPIO 22` | I2C Clock |
| Relay Quạt (IN1) | `GPIO 26` | Active-HIGH |
| Relay Bơm (IN2) | `GPIO 27` | Active-HIGH (qua công tắc SW1) |
| Còi chíp Buzzer (+) | `GPIO 19` | Kêu ngắt quãng 300ms/700ms (qua công tắc SW2) |
| LED Đỏ 🔴 | `GPIO 14` | Cảnh báo: Nhiệt độ cao |
| LED Vàng 🟡 | `GPIO 12` | Cảnh báo: Đất khô |
| LED Xanh lá 🟢 | `GPIO 13` | Trạng thái: An toàn |

---

## ⚙️ Logic điều khiển (Auto & Remote Blynk)

```mermaid
graph TD
    A["Đọc cảm biến (2.5s)"] --> M{"Chế độ AUTO (V6 = 1)?"}
    M -->|Có| B{"Nhiệt độ > Ngưỡng V7?"}
    B -->|Có| C["🔴 Bật Quạt + LED Đỏ"]
    B -->|Không| D["Tắt Quạt + Tắt LED Đỏ"]
    C --> E{"Ẩm đất < Ngưỡng V8?"}
    D --> E
    E -->|Có| F["🟡 Bật Bơm + LED Vàng"]
    E -->|Không| G["Kiểm tra Hysteresis tắt Bơm"]
    F --> H["🔔 Còi kêu nếu Nóng hoặc Khô"]
    G --> H
    M -->|Không - MANUAL V6 = 0| R["📱 Giữ trạng thái Quạt (V3) / Bơm (V4) / Còi (V5) từ Blynk"]
```

---

## 📊 Blynk Virtual Pins (Datastreams)

| Virtual Pin | Dữ liệu | Kiểu | Chức năng |
|:---|:---|:---|:---|
| `V0` | Nhiệt độ (°C) | `Double` | Đọc dữ liệu |
| `V1` | Độ ẩm không khí (%) | `Double` | Đọc dữ liệu |
| `V2` | Độ ẩm đất (%) | `Integer` | Đọc dữ liệu |
| `V3` | Quạt (0/1) | `Integer` | Switch điều khiển & đồng bộ trạng thái |
| `V4` | Máy bơm (0/1) | `Integer` | Switch điều khiển & đồng bộ trạng thái |
| `V5` | Còi báo động (0/1) | `Integer` | Switch điều khiển & đồng bộ trạng thái |
| `V6` | Chế độ Tự động (0/1) | `Integer` | Switch: `1` = AUTO, `0` = MANUAL |
| `V7` | Ngưỡng nhiệt độ (°C) | `Double` | Slider chỉnh ngưỡng bật quạt (mặc định 32.0) |
| `V8` | Ngưỡng độ ẩm đất (%) | `Integer` | Slider chỉnh ngưỡng bật bơm (mặc định 40) |
| `V9` | Trạng thái hệ thống | `String` | Label hiển thị trạng thái |

---

## 🖥️ Hiển thị LCD 16x2

**Khi khởi động:**
```text
Greenhouse Smart
Nhom 3 - Ready! 
```

**Khi hoạt động:**
```text
T:28.8C H: 69% A
S: 55% F:OF P:OF
```

| Ký hiệu | Ý nghĩa |
|:---|:---|
| `T` | Nhiệt độ (°C) |
| `H` | Độ ẩm không khí (%) |
| `S` | Độ ẩm đất (%) |
| `F` | Quạt (`ON` / `OF`) |
| `P` | Máy bơm (`ON` / `OF`) |
| `!` | Còi đang bật (`!` cạnh chữ `A`/`M`) |
| `A` / `M` | Chế độ `A` = Tự động (Auto) / `M` = Thủ công (Manual) |

---

## 🔧 Cấu hình trước khi chạy

Kiểm tra các giá trị trong [`include/secrets.h`](file:///d:/HCMUTE-UNIVERSITY-2025-present/2025-2026/semester-3/Van_vat_ket_noi/Buoi/Smart_Greenhouse/include/secrets.h):

```cpp
#define ENABLE_BLYNK true
#define BLYNK_TEMPLATE_ID "TMPLxxxxxx"
#define BLYNK_TEMPLATE_NAME "Greenhouse Nhom 3"
#define BLYNK_AUTH_TOKEN "Dien_Token_Cua_Ban_Vao_Day"
```
