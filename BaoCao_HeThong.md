# BÁO CÁO CÁCH THỨC HOẠT ĐỘNG
# HỆ THỐNG NHÀ KÍNH THÔNG MINH (GREENHOUSE NHÓM 3)

---

## 1. TỔNG QUAN HỆ THỐNG
Dự án "Smart Greenhouse" (Nhà kính thông minh) được xây dựng dựa trên vi điều khiển ESP32, kết hợp các cảm biến đo lường môi trường (Nhiệt độ, Độ ẩm không khí, Độ ẩm đất) để tự động điều khiển các cơ cấu chấp hành (Quạt, Máy bơm). Hệ thống có khả năng giám sát từ xa qua nền tảng Cloud (Blynk / Azure IoT) nhưng vẫn đảm bảo khả năng hoạt động offline độc lập khi mất kết nối mạng.

---

## 2. THIẾT KẾ PHẦN CỨNG (GPIO MAPPING)

| Thiết bị | Chân ESP32 (GPIO) | Chức năng |
| :--- | :--- | :--- |
| **DHT22** (Data) | `GPIO 4` | Đo nhiệt độ và độ ẩm không khí |
| **Biến trở** (Analog) | `GPIO 34` | Giả lập cảm biến độ ẩm đất (0-100%) |
| **LCD 1602 I2C** (SDA) | `GPIO 21` | Kênh dữ liệu I2C |
| **LCD 1602 I2C** (SCL) | `GPIO 22` | Kênh xung nhịp I2C |
| **Relay Quạt** (IN) | `GPIO 26` | Đóng/ngắt Quạt (Active-HIGH) |
| **Relay Bơm** (IN) | `GPIO 27` | Đóng/ngắt Bơm (Active-HIGH) |
| **LED Đỏ** | `GPIO 14` | Đèn cảnh báo: Nhiệt độ quá cao |
| **LED Vàng** | `GPIO 12` | Đèn cảnh báo: Đất quá khô |
| **LED Xanh lá** | `GPIO 13` | Đèn trạng thái: Hệ thống an toàn |

---

## 3. NGUYÊN LÝ HOẠT ĐỘNG VÀ LOGIC ĐIỀU KHIỂN

Hệ thống hoạt động theo chu kỳ (mỗi 2 giây quét dữ liệu 1 lần) thông qua hàm `executeSystemCycle()`. Các điều kiện logic được chia tách độc lập (Single Responsibility) nhằm tối ưu mã nguồn:

### 3.1. Logic Điều khiển Quạt (Nhiệt độ)
- **Ngưỡng quy định:** 32.0 °C.
- **Hoạt động:** 
  - Nếu Nhiệt độ > 32°C: Kích hoạt Relay Quạt (bật quạt tản nhiệt) + Bật LED Đỏ (Cảnh báo nóng).
  - Nếu Nhiệt độ ≤ 32°C: Ngắt Relay Quạt + Tắt LED Đỏ.

### 3.2. Logic Điều khiển Bơm (Độ ẩm đất)
- **Ngưỡng quy định:** 40%.
- **Hoạt động:**
  - Nếu Độ ẩm đất < 40%: Kích hoạt Relay Bơm (tưới nước) + Bật LED Vàng (Cảnh báo khô ráo).
  - Nếu Độ ẩm đất ≥ 40%: Ngắt Relay Bơm + Tắt LED Vàng.

### 3.3. Trạng thái An toàn
- Khi cả hai điều kiện môi trường đều đạt chuẩn (Nhiệt độ ≤ 32°C **VÀ** Ẩm đất ≥ 40%), LED Đỏ và LED Vàng sẽ tắt, **chỉ có LED Xanh lá phát sáng** báo hiệu môi trường nhà kính đang trong trạng thái lý tưởng.

---

## 4. HIỂN THỊ MÀN HÌNH LCD TẠI CHỖ

Không gian màn hình 16x2 được tối ưu hóa tối đa để hiển thị toàn bộ thông số:
- **Khi khởi động:**
  ```text
  Greenhouse
  Nhom 3 - Ready!
  ```
- **Khi hoạt động bình thường:**
  ```text
  T:32.5°C  H:60% 
  S:45%  F:ON P:N 
  ```
  *(Giải thích: T = Temperature, H = Humidity, S = Soil Moisture, F = Fan (ON/OFF), P = Pump (Y/N))*

---

## 5. GIAO TIẾP ĐÁM MÂY (CLOUD CONNECTION)

Hệ thống sở hữu kiến trúc **Non-blocking Cloud Architecture** (Không nghẽn mạng).

- **Linh hoạt chọn Cloud:** Thông qua file `secrets.h`, người dùng có thể gạt công tắc `#define ENABLE_BLYNK true` hoặc `#define ENABLE_AZURE true`.
- **Khả năng Offline (Edge Computing):** Việc kết nối WiFi và Blynk/Azure không dùng hàm `begin()` mang tính chất chặn (blocking) mà dùng cơ chế timeout. Nếu WiFi rớt hoặc Server lỗi, ESP32 vẫn tiếp tục điều khiển Quạt, Bơm và LCD một cách bình thường. Mỗi 30 giây hệ thống sẽ tự động thử kết nối lại ngầm (Background Reconnect).
- **Virtual Pins (Blynk):**
  - `V0`: Dữ liệu Nhiệt độ (Double)
  - `V1`: Dữ liệu Độ ẩm không khí (Double)
  - `V2`: Dữ liệu Ẩm đất (Integer)
  - `V3`: Trạng thái Quạt (0 hoặc 1)
  - `V4`: Trạng thái Bơm (0 hoặc 1)

---

## 6. KẾT LUẬN
Mô hình "Smart Greenhouse" của Nhóm 3 đã đáp ứng đầy đủ yêu cầu của một hệ thống IoT công nghiệp thu nhỏ: có cảm biến, có cơ cấu chấp hành, có thuật toán xử lý biên (Edge), có khả năng chịu lỗi mạng (Fault tolerance), và có giao diện giám sát từ xa thời gian thực.
