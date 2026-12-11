# BÁO CÁO ĐỒ ÁN

## HỆ THỐNG NHÀ KÍNH THÔNG MINH

**Nhóm thực hiện:** Nhóm 3  
**Nền tảng điều khiển:** ESP32, Blynk IoT  
**Mô phỏng:** Wokwi  
**Ngày lập báo cáo:** 29/11/2026

---

## Tóm tắt

Hệ thống nhà kính thông minh sử dụng ESP32 để thu thập nhiệt độ, độ ẩm không khí và độ ẩm đất. Dựa trên dữ liệu cảm biến, thiết bị tự động bật quạt, bơm tưới và còi cảnh báo. Người dùng theo dõi dữ liệu và điều khiển thiết bị qua Blynk IoT. Hệ thống có hai chế độ: tự động theo ngưỡng cảm biến và thủ công từ xa. Mô hình được xây dựng để chạy trên phần cứng thực tế và mô phỏng bằng Wokwi.

## 1. Mục tiêu

- Đo các thông số môi trường cơ bản trong nhà kính.
- Tự động điều khiển quạt theo nhiệt độ và máy bơm theo độ ẩm đất.
- Cảnh báo bằng còi và đèn LED khi điều kiện môi trường vượt ngưỡng.
- Hiển thị dữ liệu tại chỗ trên LCD 16×2.
- Giám sát và điều khiển quạt, bơm, còi từ xa qua Blynk.
- Kiểm tra nguyên lý hoạt động trên Wokwi trước khi triển khai trên mạch thật.

## 2. Kiến trúc hệ thống

ESP32 đọc cảm biến DHT22 và tín hiệu analog từ cảm biến độ ẩm đất. Chương trình quy đổi dữ liệu, áp dụng logic điều khiển, cập nhật LCD và điều khiển relay, còi, LED. Khi có kết nối mạng, ESP32 gửi dữ liệu lên Blynk và nhận lệnh từ các datastream tương ứng.

```text
DHT22 ───────────────┐
                     ├──> ESP32 ──> LCD 16×2
FC-28 / biến trở ────┘       ├────> Relay quạt ──> Quạt
                             ├────> Relay bơm ───> Máy bơm
                             ├────> LED và buzzer
                             └────> Wi-Fi ──> Blynk IoT
```

## 3. Phần cứng và phân công chân

| Thiết bị | Chân ESP32 | Vai trò |
|---|---:|---|
| DHT22 | GPIO 4 | Đo nhiệt độ và độ ẩm không khí |
| FC-28 / biến trở mô phỏng | GPIO 34 | Đọc độ ẩm đất bằng tín hiệu analog |
| Relay quạt | GPIO 26 | Đóng/ngắt quạt |
| Relay máy bơm | GPIO 27 | Đóng/ngắt máy bơm |
| Buzzer | GPIO 19 | Cảnh báo âm thanh |
| LED đỏ | GPIO 14 | Cảnh báo nhiệt độ cao |
| LED vàng | GPIO 12 | Cảnh báo đất khô |
| LED xanh | GPIO 13 | Báo trạng thái môi trường bình thường |
| LCD 1602 I2C SDA | GPIO 21 | Đường dữ liệu I2C |
| LCD 1602 I2C SCL | GPIO 22 | Đường xung nhịp I2C |

Trên Wokwi, biến trở được dùng để mô phỏng tín hiệu cảm biến độ ẩm đất. Tín hiệu analog được ánh xạ từ giá trị ADC sang phần trăm độ ẩm trong chương trình.

## 4. Nguyên lý và chế độ hoạt động

Chương trình đọc cảm biến theo chu kỳ khoảng 2,5 giây. Ngưỡng điều khiển được định nghĩa trong firmware:

- **Quạt:** bật khi nhiệt độ vượt ngưỡng V7 (mặc định 32 °C; chỉnh được trong khoảng 15–60 °C).
- **Bơm:** bật khi độ ẩm đất thấp hơn ngưỡng V8 (mặc định 40%; chỉnh được trong khoảng 5–95%), tắt khi đất đạt ngưỡng +15 điểm phần trăm (tối đa 100%) và bơm đã chạy ít nhất 5 giây.
- **Còi:** trong chế độ tự động, cảnh báo khi nhiệt độ cao hoặc đất khô. Còi nhấp nháy theo nhịp 300 ms bật và 700 ms tắt.
- **LED:** LED đỏ báo nhiệt độ cao, LED vàng báo đất khô, LED xanh báo cả hai điều kiện đang trong ngưỡng.

### 4.1 Chế độ tự động

Ở chế độ tự động, ESP32 tự điều khiển các cơ cấu chấp hành dựa trên cảm biến. Đây là chế độ mặc định khi khởi động.

### 4.2 Chế độ thủ công

Khi người dùng gửi lệnh bật/tắt quạt, bơm hoặc còi từ Blynk, firmware chuyển sang chế độ thủ công. Trong chế độ này, các thiết bị giữ trạng thái theo lệnh từ xa và không bị vòng điều khiển tự động ghi đè. Người dùng có thể bật lại chế độ tự động bằng công tắc Auto Mode trên Blynk.

## 5. Giao tiếp Blynk và ánh xạ datastream

| Virtual Pin | Tên datastream | Hướng dữ liệu | Chức năng trong firmware |
|---|---|---|---|
| V0 | Temperature | ESP32 → Blynk | Gửi nhiệt độ |
| V1 | Humidity | ESP32 → Blynk | Gửi độ ẩm không khí |
| V2 | Soil Moisture | ESP32 → Blynk | Gửi độ ẩm đất |
| V3 | Fan Status | Hai chiều | Nhận lệnh quạt và gửi trạng thái quạt |
| V4 | Pump Status | Hai chiều | Nhận lệnh bơm và gửi trạng thái bơm |
| V5 | Buzzer | Hai chiều | Nhận lệnh còi và gửi trạng thái còi |
| V6 | Auto Mode | Hai chiều | Chuyển giữa tự động và thủ công |
| V7 | Temp Threshold | Hai chiều | Nhận/đồng bộ ngưỡng nhiệt độ quạt (15–60 °C) |
| V8 | Soil Threshold | Hai chiều | Nhận/đồng bộ ngưỡng bật bơm theo ẩm đất (5–95%) |
| V9 | System Status | ESP32 → Blynk | Gửi nội dung trạng thái hệ thống |

Để điều khiển từ dashboard, widget quạt cần là **Switch** gắn với V3 và widget bơm là **Switch** gắn với V4. Hai datastream V3/V4 đã được khai báo kiểu Integer, giá trị 0–1. Nếu dùng widget chỉ báo (LED/Gauge), widget chỉ hiển thị trạng thái và không gửi lệnh điều khiển.

Firmware hiện nhận thay đổi ngưỡng qua `BLYNK_WRITE(V7)` và `BLYNK_WRITE(V8)`. Có thể chỉnh trên Blynk hoặc Telegram. Trong MANUAL, giá trị mục tiêu được lưu nhưng không tự tác động quạt/bơm; các công tắc vẫn điều khiển thiết bị trực tiếp. ESP32 đồng bộ V7/V8 từ Blynk mỗi 10 giây để tiếp nhận cập nhật do Python dashboard ghi lên Cloud.

### 5.1 Dashboard Python, lịch sử và email

Ứng dụng Python trong thư mục `dashboard/` lấy V0–V9 từ Blynk Cloud, lưu mẫu đo và sự kiện vào SQLite cục bộ, hiển thị biểu đồ lịch sử, cảnh báo nhiệt độ/đất khô và có nút gửi email kiểm tra. Endpoint `/api/ingest` nhận dữ liệu JSON để thử nghiệm bằng `send_test_data.py`. Khi có cấu hình Resend hoặc SMTP, dashboard gửi email khi phát sinh cảnh báo và khi môi trường phục hồi. `render.yaml` cung cấp cấu hình triển khai web service thử nghiệm trên Render; muốn giữ log sau khi dịch vụ khởi động lại cần kết nối cơ sở dữ liệu PostgreSQL ngoài.

Telegram điều khiển cùng các thiết bị và ngưỡng qua `/fan_on`, `/pump_on`, `/temp 32.5`, `/soil 40`, `/auto`, `/manual` và `/status`. Bot chỉ chấp nhận lệnh từ chat ID đã cấu hình trong `secrets.h`.

## 6. Màn hình tại chỗ

LCD 16×2 hiển thị nhiệt độ, độ ẩm không khí, độ ẩm đất, trạng thái quạt/bơm và chế độ vận hành. Ký hiệu `A` là tự động, `M` là thủ công; dấu `!` biểu thị còi đang hoạt động.

```text
T:28.8C H: 69% A
S: 55% F:OF P:OF
```

Trong đó `T` là nhiệt độ, `H` là độ ẩm không khí, `S` là độ ẩm đất, `F` là quạt và `P` là bơm.

## 7. Cấu hình mạng và kết quả kiểm tra mô phỏng

Log kiểm tra mô phỏng được cung cấp:

```text
[WIFI] Dang ket noi toi WiFi: Hai Trieu
[WIFI] Ket noi WiFi THAT BAI!
[BLYNK] Bo qua vi chua co WiFi
```

Log cho thấy firmware đã thử SSID `Hai Trieu` nhưng không kết nối được. Do không có kết nối Wi-Fi, chương trình đã bỏ qua kết nối Blynk. Vì vậy, ở lần chạy mô phỏng này, lệnh từ dashboard không thể tới ESP32 mô phỏng. Đây là lỗi cấu hình mạng mô phỏng, không phải giới hạn chức năng của Wokwi hay Blynk.

Wokwi dùng mạng mô phỏng `Wokwi-GUEST`, mật khẩu để trống. Cấu hình cần dùng khi chạy mô phỏng:

```cpp
#define WIFI_SSID "Wokwi-GUEST"
#define WIFI_PASS ""
```

Thông tin Wi-Fi của thiết bị thật cần được cấu hình riêng khi nạp firmware lên ESP32 thực. Sau khi sửa cấu hình mô phỏng, cần chạy lại và xác nhận Serial Monitor báo kết nối Wi-Fi thành công, tiếp theo là kết nối Blynk thành công; sau đó mới kiểm tra các lệnh V3/V4 trên dashboard.

**Kết quả xác nhận từ log hiện có:** LCD khởi tạo thành công; ESP32 không kết nối được Wi-Fi; kết nối Blynk bị bỏ qua. Chưa có log xác nhận điều khiển từ xa thành công trong mô phỏng.

## 8. Hướng dẫn chạy

1. Cấu hình `include/secrets.h` với thông tin Blynk và Wi-Fi phù hợp với môi trường chạy. Không chia sẻ công khai Auth Token.
2. Khi mô phỏng Wokwi, dùng SSID `Wokwi-GUEST` và mật khẩu rỗng.
3. Kiểm tra Template ID, Auth Token và các Virtual Pin khớp với Blynk Template.
4. Chạy firmware và mở Serial Monitor để kiểm tra trạng thái Wi-Fi/Blynk.
5. Đặt widget Switch cho V3 (quạt), V4 (bơm), V5 (còi), V6 (chế độ tự động).
6. Bật/tắt V3 hoặc V4 và quan sát trạng thái relay/LED tải trong mô phỏng hoặc thiết bị thật.

## 9. Kết luận và hướng phát triển

Đề tài xây dựng được mô hình giám sát môi trường nhà kính dùng ESP32, có điều khiển tự động tại thiết bị và giao tiếp từ xa qua Blynk. Firmware đã có xử lý lệnh thủ công cho quạt, bơm và còi; lỗi mô phỏng trong log xuất phát từ việc cấu hình Wi-Fi nhà `Hai Trieu` thay vì mạng ảo Wokwi.

Các hướng phát triển gồm: triển khai và kiểm thử dashboard trên tài khoản hosting/database, kiểm tra thực tế việc gửi email; đồng bộ trạng thái chế độ khi ESP32 khởi động lại; bổ sung kiểm tra mất cảm biến; kiểm thử lại trên mô phỏng sau khi xác nhận Cloud kết nối; và hoàn thiện bảo vệ điện cho relay, bơm, quạt khi vận hành thực tế.

---

## Tài liệu trong dự án

- `src/main.cpp` — chương trình điều khiển ESP32.
- `diagram.json` — sơ đồ mô phỏng Wokwi.
- `include/secrets.h.example` — mẫu cấu hình Wi-Fi/Blynk; thông tin thật đặt trong `include/secrets.h`.
- `DanhSach_ThietBi.md` — danh sách linh kiện và hướng dẫn đấu nối.
