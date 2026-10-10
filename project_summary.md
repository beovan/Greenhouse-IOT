# 🌿 GIAP's GREENHOUSE — Tóm tắt thiết kế hệ thống

## ✅ Kết quả Build

```
RAM:   [=         ]  14.1% (used 46176 bytes from 327680 bytes)
Flash: [======    ]  59.8% (used 783797 bytes from 1310720 bytes)
========================= [SUCCESS] =========================
```

---

## 📋 Sơ đồ kết nối phần cứng (GPIO Mapping)

| Thiết bị | Chân ESP32 | Ghi chú |
|:---|:---|:---|
| DHT22 (SDA) | `GPIO 4` | Cảm biến nhiệt độ & độ ẩm không khí |
| Biến trở (SIG) | `GPIO 34` | Giả lập cảm biến ẩm đất (ADC) |
| LCD 1602 (SDA) | `GPIO 21` | I2C Data |
| LCD 1602 (SCL) | `GPIO 22` | I2C Clock |
| Relay Quạt (IN) | `GPIO 26` | Active-Low |
| Relay Bơm (IN) | `GPIO 27` | Active-Low |
| LED Đỏ 🔴 | `GPIO 14` | Cảnh báo: Nhiệt độ cao |
| LED Vàng 🟡 | `GPIO 12` | Cảnh báo: Đất khô |
| LED Xanh lá 🟢 | `GPIO 13` | Trạng thái: An toàn |

---

## ⚙️ Logic điều khiển

```mermaid
graph TD
    A["Đọc cảm biến"] --> B{"Nhiệt độ > 32°C?"}
    B -->|Có| C["🔴 Bật Quạt + LED Đỏ"]
    B -->|Không| D{"Ẩm đất < 40%?"}
    D -->|Có| E["🟡 Bật Bơm + LED Vàng"]
    D -->|Không| F["🟢 Tắt cả 2 + LED Xanh"]
    
    C --> G["Kiểm tra Ẩm đất"]
    G -->|"< 40%"| H["🟡 Bật thêm Bơm + LED Vàng"]
    G -->|">= 40%"| I["Giữ nguyên"]
```

> [!IMPORTANT]
> LED Đỏ và LED Vàng có thể sáng **đồng thời** nếu cả nhiệt độ cao VÀ đất khô. LED Xanh **chỉ sáng** khi cả hai điều kiện đều an toàn.

---

## 📊 Blynk Virtual Pins

| Virtual Pin | Dữ liệu | Kiểu |
|:---|:---|:---|
| `V0` | Nhiệt độ (°C) | `float` |
| `V1` | Độ ẩm không khí (%) | `float` |
| `V2` | Độ ẩm đất (%) | `int` |
| `V3` | Trạng thái Quạt (0/1) | `int` |
| `V4` | Trạng thái Bơm (0/1) | `int` |

---

## 🖥️ Hiển thị LCD

**Khi khởi động:**
```
GIAP's GREENHOUSE
Connecting...
```

**Khi hoạt động:**
```
T:28.5°C  H:65%
S:35% F:ON P:Y
```

| Ký hiệu | Ý nghĩa |
|:---|:---|
| `T` | Temperature (Nhiệt độ) |
| `H` | Humidity (Độ ẩm KK) |
| `S` | Soil moisture (Ẩm đất) |
| `F` | Fan (ON/OFF) |
| `P` | Pump (Y = Yes / N = No) |

---

## 📁 Cấu trúc file đã tạo/cập nhật

| File | Mô tả |
|:---|:---|
| [`diagram.json`](file:///d:/CongNgheKiThuat(HCMUTE)-2025/2025-2026/semester-3/Van_vat_ket_noi/Buoi/Smart_Greenhouse/diagram.json) | Sơ đồ phần cứng Wokwi (13 linh kiện) |
| [`main.cpp`](file:///d:/CongNgheKiThuat(HCMUTE)-2025/2025-2026/semester-3/Van_vat_ket_noi/Buoi/Smart_Greenhouse/src/main.cpp) | Firmware ESP32 — Clean Code, không comment |

---

## 🔧 Cần cấu hình trước khi chạy

Thay thế 3 giá trị Blynk trong [`main.cpp`](file:///d:/CongNgheKiThuat(HCMUTE)-2025/2025-2026/semester-3/Van_vat_ket_noi/Buoi/Smart_Greenhouse/src/main.cpp#L1-L3):

```cpp
#define BLYNK_TEMPLATE_ID "TMPLxxxxxx"         // ← Thay bằng Template ID thực
#define BLYNK_TEMPLATE_NAME "GIAP's GREENHOUSE" 
#define BLYNK_AUTH_TOKEN "Dien_Token_Cua_Ban_Vao_Day"  // ← Thay bằng Auth Token thực
```
