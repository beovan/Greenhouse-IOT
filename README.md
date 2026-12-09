# Nhà kính thông minh nhóm 3

Dự án sử dụng ESP32 để theo dõi nhiệt độ, độ ẩm không khí và độ ẩm đất; tự động điều khiển quạt, bơm tưới và còi cảnh báo; đồng thời cho phép giám sát, điều khiển từ xa qua Blynk IoT. Mạch có thể chạy trên phần cứng thật và được mô tả bằng sơ đồ Wokwi trong `diagram.json`.

## Chức năng

- Đọc DHT22 và cảm biến độ ẩm đất. Mô phỏng có chip đất tự tạo `soil_sensor` với thanh chỉnh 0–100%; biến trở cũ vẫn được giữ trong sơ đồ làm nguồn thay thế.
- Hiển thị cảm biến, chế độ hoạt động và trạng thái quạt/bơm trên LCD 1602 I2C.
- Chế độ **AUTO**: quạt bật khi nhiệt độ trên 32 °C; bơm bật khi độ ẩm đất dưới 40%, tắt khi đạt ít nhất 55% sau thời gian chạy tối thiểu 5 giây; còi cảnh báo khi nhiệt độ cao hoặc đất khô.
- Chế độ **MANUAL**: điều khiển quạt, bơm, còi từ Blynk. Gửi lệnh thiết bị từ xa sẽ tự chuyển hệ thống sang thủ công.
- LED đỏ báo nhiệt độ cao, LED vàng báo đất khô, LED xanh báo điều kiện cảm biến bình thường.

## Phần cứng và chân GPIO

| Thiết bị | ESP32 | Mô tả |
|---|---:|---|
| DHT22 | GPIO 4 | Nhiệt độ và độ ẩm không khí |
| Cảm biến FC-28 / biến trở mô phỏng | GPIO 34 | Độ ẩm đất, ngõ vào analog |
| Relay quạt | GPIO 26 | Điều khiển quạt |
| Relay bơm | GPIO 27 | Điều khiển máy bơm |
| Buzzer | GPIO 19 | Cảnh báo âm thanh |
| LED đỏ / vàng / xanh | GPIO 14 / 12 / 13 | Cảnh báo và trạng thái |
| LCD 1602 I2C SDA / SCL | GPIO 21 / 22 | Hiển thị tại chỗ |

## Blynk IoT

| Virtual Pin | Datastream | Vai trò |
|---|---|---|
| V0 | Temperature | Nhiệt độ ESP32 gửi lên Blynk |
| V1 | Humidity | Độ ẩm không khí ESP32 gửi lên Blynk |
| V2 | Soil Moisture | Độ ẩm đất ESP32 gửi lên Blynk |
| V3 | Fan Status | Lệnh và trạng thái quạt |
| V4 | Pump Status | Lệnh và trạng thái bơm |
| V5 | Buzzer | Lệnh và trạng thái còi |
| V6 | Auto Mode | 1 = tự động, 0 = thủ công |
| V9 | System Status | Mô tả trạng thái hệ thống |

Gắn widget **Switch** với V3, V4, V5 và V6 để gửi lệnh. Widget chỉ báo như LED hoặc Gauge chỉ hiển thị, không điều khiển thiết bị. Các datastream V7/V8 có thể có trên dashboard nhưng firmware hiện chưa nhận giá trị ngưỡng từ hai pin này; ngưỡng 32 °C và 40% đang cố định trong mã nguồn.

## Cấu hình và chạy

1. Tạo `include/secrets.h` từ `include/secrets.h.example` nếu chưa có.
2. Điền Template ID, Template Name, Auth Token của Blynk và thông tin Wi-Fi phù hợp. Không đưa Auth Token hoặc mật khẩu Wi-Fi lên Git.
3. Để chạy trên ESP32 thật, cấu hình SSID và mật khẩu của mạng mà thiết bị có thể truy cập.
4. Để chạy mô phỏng Wokwi, đặt cấu hình Wi-Fi mô phỏng như sau:

   ```cpp
   #define WIFI_SSID "Wokwi-GUEST"
   #define WIFI_PASS ""
   ```

5. Mở dự án bằng PlatformIO, build/nạp firmware lên ESP32 hoặc chạy mô phỏng Wokwi với `diagram.json` và cấu hình `wokwi.toml`.
6. Mở Serial Monitor ở 115200 baud. Xác nhận Wi-Fi kết nối thành công rồi kiểm tra Blynk trước khi thử điều khiển từ xa.

### Khắc phục lỗi kết nối mô phỏng

Nếu Serial Monitor báo đang kết nối SSID Wi-Fi nhà (ví dụ `Hai Trieu`), sau đó báo thất bại và `[BLYNK] Bo qua vi chua co WiFi`, ESP32 mô phỏng chưa có mạng nên không thể nhận lệnh Blynk. Hãy dùng `Wokwi-GUEST` với mật khẩu rỗng cho mô phỏng, rồi chạy lại. Cấu hình mạng thật và mạng mô phỏng cần được chọn đúng theo môi trường chạy.

Log được cung cấp trước đó cho thấy LCD khởi tạo thành công, nhưng Wi-Fi mô phỏng thất bại và Blynk bị bỏ qua. Chưa có log xác nhận điều khiển Blynk thành công trong mô phỏng.

## Mô phỏng và sơ đồ

- Sơ đồ mạch: [`diagram.json`](diagram.json)
- Cấu hình mô phỏng: [`wokwi.toml`](wokwi.toml)
- Mô tả chip: [`chips/soil_sensor.chip.json`](chips/soil_sensor.chip.json)
- Mã nguồn chip: [`chips/soil_sensor.chip.c`](chips/soil_sensor.chip.c)
- Firmware: [`src/main.cpp`](src/main.cpp)

Trong firmware, `USE_CUSTOM_SOIL_SENSOR` đang bật theo mặc định: chip `soil_sensor` nối GPIO 35 và thanh điều khiển của chip đặt trực tiếp độ ẩm đất. Biến trở cũ vẫn nối GPIO 34 và có thể dùng thay chip bằng cách đặt `USE_CUSTOM_SOIL_SENSOR` thành `false` trong `src/main.cpp`. Hai nguồn có cách ánh xạ analog riêng để kết quả phần trăm phù hợp với từng loại nguồn.

Ảnh chụp simulator chưa được thêm vào README: môi trường làm việc hiện tại không có Wokwi CLI/trình chạy mô phỏng cục bộ, và log gần nhất cho biết mô phỏng chưa kết nối Wi-Fi. Có thể chèn ảnh sau khi chạy mô phỏng thành công, ví dụ lưu ảnh tại `docs/images/wokwi-simulator.png`, rồi thêm dòng sau:

```markdown
![Mô phỏng nhà kính thông minh trên Wokwi](docs/images/wokwi-simulator.png)
```

## Tài liệu dự án

- [Báo cáo đồ án Markdown](BaoCao_DoAn_Smart_Greenhouse.md)
- [Báo cáo đồ án Word](BaoCao_DoAn_Smart_Greenhouse.docx)
- [Báo cáo cách thức hoạt động](BaoCao_HeThong.md)
- [Danh sách thiết bị và sơ đồ đấu nối](DanhSach_ThietBi.md)
- [Tóm tắt thiết kế](project_summary.md)

## Cấu trúc chính

```text
src/main.cpp                       Firmware ESP32
include/secrets.h.example          Mẫu cấu hình Wi-Fi và Blynk
diagram.json                       Sơ đồ phần cứng Wokwi
wokwi.toml                         Cấu hình mô phỏng
platformio.ini                     Cấu hình build PlatformIO
BaoCao_DoAn_Smart_Greenhouse.md    Báo cáo đồ án
BaoCao_DoAn_Smart_Greenhouse.docx  Báo cáo Word
```
