# BÁO CÁO CÁCH THỨC HOẠT ĐỘNG
# HỆ THỐNG NHÀ KÍNH THÔNG MINH (GREENHOUSE NHÓM 3)

---

## 1. TỔNG QUAN HỆ THỐNG
Dự án "Smart Greenhouse" (Nhà kính thông minh) được xây dựng dựa trên vi điều khiển ESP32, kết hợp các cảm biến đo lường môi trường (Nhiệt độ, Độ ẩm không khí, Độ ẩm đất) để tự động điều khiển các cơ cấu chấp hành (Quạt, Máy bơm, Còi cảnh báo). Hệ thống hỗ trợ **giám sát và điều khiển từ xa hai chiều** qua nền tảng Cloud (Blynk IoT / Azure MQTT), đồng thời vẫn đảm bảo khả năng hoạt động offline độc lập khi mất kết nối mạng.

---

## 2. THIẾT KẾ PHẦN CỨNG (GPIO MAPPING)

| Thiết bị | Chân ESP32 (GPIO) | Chức năng |
| :--- | :--- | :--- |
| **DHT22** (Data) | `GPIO 4` | Đo nhiệt độ và độ ẩm không khí |
| **Cảm biến ẩm đất FC-28 / Biến trở** | `GPIO 34` | Đo độ ẩm đất (0–100%) |
| **LCD 1602 I2C** (SDA) | `GPIO 21` | Kênh dữ liệu I2C |
| **LCD 1602 I2C** (SCL) | `GPIO 22` | Kênh xung nhịp I2C |
| **Relay Quạt** (IN1) | `GPIO 26` | Đóng/ngắt Quạt (Active-HIGH) |
| **Relay Bơm** (IN2) | `GPIO 27` | Đóng/ngắt Bơm (Active-HIGH) |
| **Còi chíp Buzzer** (+) | `GPIO 19` | Cảnh báo âm thanh ngắt quãng 300ms/700ms |
| **LED Đỏ** | `GPIO 14` | Đèn cảnh báo: Nhiệt độ quá cao |
| **LED Vàng** | `GPIO 12` | Đèn cảnh báo: Đất quá khô |
| **LED Xanh lá** | `GPIO 13` | Đèn trạng thái: Hệ thống an toàn |

---

## 3. NGUYÊN LÝ HOẠT ĐỘNG VÀ LOGIC ĐIỀU KHIỂN

Hệ thống hoạt động theo chu kỳ (mỗi 2.5 giây quét dữ liệu 1 lần) thông qua hàm `executeSystemCycle()` và chia làm 2 chế độ vận hành:

### 3.1. Chế độ Tự động (`AUTO` — Mặc định)
- **Điều khiển Quạt (Nhiệt độ):** Dùng ngưỡng V7 (mặc định **32.0 °C**, cho phép chỉnh 15–60 °C).
  - Nhiệt độ > V7: Bật Relay Quạt + Bật LED Đỏ + Kích hoạt Còi.
  - Nhiệt độ ≤ V7: Ngắt Relay Quạt + Tắt LED Đỏ.
- **Điều khiển Bơm (Độ ẩm đất):** Dùng ngưỡng bật V8 (mặc định **40%**, cho phép chỉnh 5–95%).
  - Độ ẩm đất < V8: Bật Relay Bơm + Bật LED Vàng + Kích hoạt Còi.
  - Dùng cơ chế trễ chống nhấp nháy (**Hysteresis**): chỉ tắt bơm khi độ ẩm đạt V8 + 15 điểm phần trăm (tối đa 100%) và đã chạy tối thiểu 5 giây.
- **Trạng thái An toàn:** Khi cả Nhiệt độ và Độ ẩm đất đạt chuẩn, LED Đỏ/Vàng và Còi tắt, chỉ có LED Xanh lá sáng.

### 3.2. Chế độ Thủ công từ xa (`MANUAL` — Xử lý sự cố / Ngắt khi không cần thiết)
- Khi người dùng tắt nút **Tự động (`V6 = 0`)** hoặc bấm trực tiếp nút **Quạt (`V3`)**, **Bơm (`V4`)**, **Còi (`V5`)** trên App/Web Blynk, hệ thống tự động chuyển sang chế độ `MANUAL`.
- Trong chế độ này, người dùng toàn quyền bật/tắt Quạt, Bơm, Còi từ xa (ví dụ tắt Bơm khẩn cấp khi cạn nước/tuột cảm biến, hoặc tắt Còi đỡ ồn) mà không bị logic tự động bật lại. Đèn LED cảnh báo môi trường vẫn hiển thị song song theo giá trị cảm biến thực tế.
- Gạt lại `V6 = 1` để trả hệ thống về vận hành tự động theo cảm biến.

> **Lưu ý an toàn phần cứng:** Công tắc gạt cơ khí **SS12D00** (`SW1` cho Bơm, `SW2` cho Còi) được mắc nối tiếp vật lý (Hardware Interlock). Khi công tắc cơ khí gạt tắt, thiết bị chấp hành sẽ ngắt hoàn toàn bất kể lệnh tự động hay từ xa.

---

## 4. HIỂN THỊ MÀN HÌNH LCD TẠI CHỖ

Không gian màn hình 16x2 hiển thị đầy đủ thông số, trạng thái còi và chế độ vận hành:
- **Khi khởi động:**
  ```text
  Greenhouse Smart
  Nhom 3 - Ready!
  ```
- **Khi hoạt động:**
  ```text
  T:28.8C H: 69% A
  S: 55% F:OF P:OF
  ```
  *(Giải thích: `T` = Nhiệt độ, `H` = Độ ẩm KK, `S` = Ẩm đất, `F` = Quạt `ON/OF`, `P` = Bơm `ON/OF`, ký tự cuối dòng 1: `A` = Auto / `M` = Manual, dấu `!` trước A/M = Còi đang bật).*

---

## 5. GIAO TIẾP ĐÁM MÂY & ĐIỀU KHIỂN TỪ XA (BLYNK IOT)

Hệ thống sở hữu kiến trúc **Non-blocking Cloud Architecture** (không nghẽn mạng khi mất WiFi, tự động reconnect mỗi 30 giây).

### Bảng Datastreams (Virtual Pins) trên Blynk IoT

| Virtual Pin | Tên gợi ý | Kiểu dữ liệu | Hướng | Chức năng |
| :---: | :--- | :---: | :---: | :--- |
| `V0` | Nhiệt độ | `Double` (0–80) | ESP32 → Blynk | Hiển thị nhiệt độ (°C) |
| `V1` | Độ ẩm không khí | `Double` (0–100) | ESP32 → Blynk | Hiển thị độ ẩm không khí (%) |
| `V2` | Độ ẩm đất | `Integer` (0–100) | ESP32 → Blynk | Hiển thị độ ẩm đất (%) |
| `V3` | Quạt (Fan) | `Integer` (0/1) | **2 chiều** | Switch bật/tắt & xem trạng thái Quạt từ xa |
| `V4` | Máy bơm (Pump) | `Integer` (0/1) | **2 chiều** | Switch bật/tắt & xem trạng thái Bơm từ xa |
| `V5` | Còi báo động (Buzzer) | `Integer` (0/1) | **2 chiều** | Switch bật/tắt & xem trạng thái Còi từ xa |
| `V6` | Chế độ Tự động (AUTO) | `Integer` (0/1) | **2 chiều** | `1` = Tự động theo cảm biến, `0` = Thủ công từ xa |
| `V7` | Ngưỡng nhiệt độ | `Double` (15–60) | **Blynk → ESP32** | Slider chỉnh ngưỡng bật quạt từ xa (mặc định 32.0°C) |
| `V8` | Ngưỡng ẩm đất | `Integer` (5–95) | **Blynk → ESP32** | Slider chỉnh ngưỡng bật bơm từ xa (mặc định 40%) |
| `V9` | Trạng thái hệ thống | `String` | ESP32 → Blynk | Hiển thị mô tả trạng thái hiện tại trên App |

*Ngoài ra, hệ thống có tích hợp `Blynk.logEvent("greenhouse_alert", ...)` để gửi thông báo đẩy (Push Notification) về điện thoại khi phát hiện nhiệt độ vượt ngưỡng hoặc đất khô (có chống spam tối thiểu 5 phút/lần).*

---

## 6. KẾT LUẬN
Mô hình "Smart Greenhouse" của Nhóm 3 đáp ứng đầy đủ các tiêu chuẩn của một hệ thống IoT thực tế: đo đạc đa cảm biến, bảo vệ phần cứng chống nhiễu (Tụ hóa, Diode, Khóa cơ khí), tự động hóa tại biên (Edge Computing) khi mất mạng, và điều khiển – cấu hình ngưỡng hai chiều từ xa qua Blynk Cloud.
