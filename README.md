# Nhà kính thông minh nhóm 3

Dự án sử dụng ESP32 để theo dõi nhiệt độ, độ ẩm không khí và độ ẩm đất; tự động điều khiển quạt, bơm tưới và còi cảnh báo; đồng thời cho phép giám sát, điều khiển từ xa qua Blynk IoT. Mạch có thể chạy trên phần cứng thật và được mô tả bằng sơ đồ Wokwi trong `diagram.json`.

## Tài liệu nộp bài

- [Thư mục dự án trên Google Drive](https://drive.google.com/drive/u/0/folders/1H0aYFe8JmIDhNafez_9s2xsltL-Q-JvE)

## Chức năng

- Đọc DHT22 và cảm biến độ ẩm đất. Mô phỏng có chip đất tự tạo `soil_sensor` với thanh chỉnh 0–100%; biến trở cũ vẫn được giữ trong sơ đồ làm nguồn thay thế.
- Hiển thị cảm biến, chế độ hoạt động và trạng thái quạt/bơm trên LCD 1602 I2C.
- Chế độ **AUTO**: quạt bật khi nhiệt độ vượt ngưỡng nhiệt độ đang đặt; bơm bật khi độ ẩm đất thấp hơn ngưỡng đất, rồi tắt khi đạt ngưỡng đất +15 điểm phần trăm (tối đa 100%) sau thời gian chạy tối thiểu 5 giây; còi cảnh báo khi nhiệt độ cao hoặc đất khô.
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
| V7 | Temp Threshold | Ngưỡng quạt theo nhiệt độ (15–60 °C) |
| V8 | Soil Threshold | Ngưỡng bật bơm theo độ ẩm đất (5–95%) |
| V9 | System Status | Mô tả trạng thái hệ thống |

Gắn widget **Switch** với V3, V4, V5 và V6 để gửi lệnh. Gắn **Number Input** với V7 và V8 để nhập ngưỡng từ web/app Blynk. V7 mặc định 32 °C; V8 mặc định 40%. Có thể sửa ngưỡng trong cả AUTO lẫn MANUAL; khi ở MANUAL, ngưỡng được lưu làm giá trị mục tiêu cho lần chạy AUTO sau nhưng không tự bật/tắt thiết bị. Công tắc quạt/bơm vẫn điều khiển trực tiếp. Khi nhập ngưỡng qua Python dashboard, ESP32 đồng bộ V7/V8 từ Blynk định kỳ (tối đa khoảng 10 giây); nhập trực tiếp trên Blynk hoặc Telegram được áp dụng ngay.

### Thiết lập dashboard, biểu đồ và email cảnh báo

1. Trong Template > Datastreams, tạo V7 kiểu **Double**, min 15, max 60, default 32, unit °C; tạo V8 kiểu **Integer**, min 5, max 95, default 40, unit %. Bật tùy chọn đồng bộ giá trị mới nhất từ server khi thiết bị kết nối lại để giữ ngưỡng đã chỉnh.
2. Trong Web Dashboard và Mobile Dashboard, thêm Number Input cho V7/V8; Switch cho V3–V6; Gauge/Label cho V0–V2 và V9. Web và mobile cần cấu hình widget riêng nhưng có thể dùng chung datastream.
3. Thêm Chart với V0, V1, V2 để xem dữ liệu cảm biến theo thời gian. Blynk Chart hỗ trợ xem dữ liệu lịch sử; thời gian lưu/giới hạn phụ thuộc gói dịch vụ và cấu hình tài khoản.
4. Trong Template > Events, tạo event code `greenhouse_alert` và cho phép event gửi notification. Firmware hiện gọi event này khi AUTO phát hiện nhiệt độ vượt ngưỡng hoặc đất khô. Trong Device > Notification Settings, chọn kênh Email và người nhận. Blynk chỉ gửi email sau khi event và recipient được cấu hình trong tài khoản.

### Điều khiển và cảnh báo qua Telegram

Firmware hỗ trợ bot Telegram qua thư viện `UniversalTelegramBot` và HTTPS có xác thực chứng chỉ. Trong `include/secrets.h` (file riêng, Git bỏ qua), đặt `ENABLE_TELEGRAM true`, token BotFather vào `TELEGRAM_BOT_TOKEN` và chat ID được phép điều khiển vào `TELEGRAM_CHAT_ID`. Các placeholder trong `secrets.h.example` không gửi tin cho đến khi được thay bằng cấu hình thật. Sau khi điền, nạp lại firmware và xem Serial Monitor; bot gửi tin xác nhận kết nối nếu Wi-Fi và thông tin hợp lệ.

Gửi lệnh trong chat đã khai báo:

| Lệnh | Tác dụng |
|---|---|
| `/status` | Trả về nhiệt độ, độ ẩm không khí/đất, trạng thái thiết bị và ngưỡng |
| `/fan_on`, `/fan_off` | Bật/tắt quạt và chuyển sang MANUAL |
| `/pump_on`, `/pump_off` | Bật/tắt bơm và chuyển sang MANUAL |
| `/buzzer_on`, `/buzzer_off` | Bật/tắt còi và chuyển sang MANUAL |
| `/auto`, `/manual` | Chọn chế độ tự động/thủ công |
| `/temp 32.5` | Đặt ngưỡng quạt theo nhiệt độ (15–60 °C) |
| `/soil 40` | Đặt ngưỡng bật bơm theo độ ẩm đất (5–95%) |
| `/help` | Hiện danh sách lệnh |

Firmware chỉ xử lý lệnh có chat ID khớp `TELEGRAM_CHAT_ID`; nếu dùng nhóm, tất cả thành viên trong nhóm đó có thể gửi lệnh. Cảnh báo Telegram được gửi khi môi trường vượt ngưỡng, nhắc lại tối đa mỗi 5 phút và báo khi trở về ngưỡng. Token đã từng bị lộ trong ảnh cần thu hồi bằng BotFather rồi thay bằng token mới; không đưa token mới lên README, ảnh báo cáo hoặc Git.

## Dashboard Python, lịch sử và email

Ứng dụng trong `dashboard/` lấy datastream V0–V9 bằng Blynk Device HTTPS API, lưu mẫu và cảnh báo vào SQLite khi chạy cục bộ, rồi hiển thị biểu đồ lịch sử. Có thể thử endpoint nhận dữ liệu bằng lệnh `python dashboard/send_test_data.py --case temperature-high` hoặc `--case soil-dry`; mẫu test được tách nguồn, không tạo cảnh báo thật và không gửi email. Bộ lọc dashboard cho phép xem Blynk, dữ liệu test hoặc tất cả. Blynk External API dùng Device Auth Token để lấy datastreams; giữ token trong `.env`, không trong mã nguồn. Dashboard có phần tổng hợp theo ngày: trung bình nhiệt độ/độ ẩm, cực trị, số cảnh báo và tình huống lệch ngưỡng nghiêm trọng nhất; có thể chọn ngày và gửi báo cáo HTML qua email. Nút **Tải CSV** xuất file cho ngày và nguồn đang chọn, gồm phần tổng hợp, mẫu cảm biến theo thời gian và nhật ký sự kiện. Email báo cáo ngày cũng đính kèm file `greenhouse-report-YYYY-MM-DD.csv` để lưu hoặc mở bằng Excel.

Chạy cục bộ trên Windows PowerShell:

```powershell
cd dashboard
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
Copy-Item .env.example .env
```

Điền `BLYNK_AUTH_TOKEN`, `DASHBOARD_USER`, mật khẩu dashboard, `SECRET_KEY`, `INGEST_API_KEY` và cấu hình email trong `dashboard/.env`, sau đó chạy `python app.py` và mở `http://127.0.0.1:5000`. Tạo các chuỗi bí mật bằng `python -c "import secrets; print(secrets.token_urlsafe(48))"`; chạy lệnh riêng cho `SECRET_KEY` và `INGEST_API_KEY`. Khi chưa điền Blynk token, dùng `python send_test_data.py --case temperature-high`; dữ liệu này được phân loại riêng và không tạo cảnh báo/email thật.

Email hỗ trợ Resend API qua HTTPS hoặc SMTP. Mẫu cấu hình dùng `EMAIL_PROVIDER=resend`; điền `RESEND_API_KEY`, `EMAIL_FROM`, `EMAIL_TO` trong `dashboard/.env`. Resend yêu cầu người gửi phù hợp với tài khoản/domain. Không cần điền `SMTP_*` khi chọn Resend. Email có thể bật/tắt trên dashboard và cài khoảng nghỉ từ 0 đến 1440 phút; email thử cũng tuân theo giới hạn. Cảnh báo thật từ Blynk chỉ gửi lúc trạng thái mới xuất hiện, không gửi lại ở mỗi lần poll; các cảnh báo test không gửi ra ngoài. Khi dashboard đang mở, toast hiện cảnh báo Blynk mới, trạng thái gửi email và kết quả báo cáo tự động; dữ liệu test không phát toast. Báo cáo ngày có thể bật/tắt và đặt giờ trực tiếp trên giao diện. Cần để dashboard/server chạy tại thời điểm gửi.

Khi bật bảo vệ, dashboard dùng trang đăng nhập riêng với cookie phiên, CSRF token, giới hạn thử mật khẩu và thời hạn phiên 12 giờ. Trên Render bắt buộc đặt `DASHBOARD_USER`, `DASHBOARD_PASSWORD`, `SECRET_KEY` và `INGEST_API_KEY` trong Environment; không dùng giá trị mẫu. SQLite cục bộ giữ cấu hình và log trên máy, còn online nên dùng PostgreSQL để giữ cài đặt, lịch sử và trạng thái email qua lần khởi động lại.

Có thể triển khai `render.yaml` thành web service miễn phí trên Render và dùng PostgreSQL bên ngoài qua `DATABASE_URL` để giữ lịch sử. Gói Render Free sẽ tự sleep sau 15 phút không có truy cập và filesystem cục bộ không bền; vì vậy SQLite online có thể mất log khi service restart/sleep. Free Postgres trên Render hiện hết hạn sau 30 ngày; Supabase Free là lựa chọn database ngoài nhưng project có thể bị pause khi ít hoạt động. Đây là bản demo; để gửi cảnh báo liên tục 24/7, nên dùng Blynk Events/email hoặc server không sleep.

Thiết lập Render: push repo lên GitHub, tạo Blueprint từ repo để dùng `render.yaml`, đặt biến môi trường bí mật trong Render Dashboard (`BLYNK_AUTH_TOKEN`, `DASHBOARD_PASSWORD`, `SECRET_KEY`, `INGEST_API_KEY`, `DATABASE_URL`, `RESEND_API_KEY`, `EMAIL_FROM`, `EMAIL_TO`). `EMAIL_PROVIDER` được đặt là `resend`. Không commit `dashboard/.env`. Mở URL Render để xem dashboard; với dịch vụ Free, nếu ngủ thì lần truy cập đầu có thể cần đợi máy chủ khởi động.

Dashboard và email được cấu hình trong tài khoản Blynk, không được tạo tự động từ mã nguồn trong repo này. Các bước trên hướng dẫn cách ghép datastream/widget với firmware.

## Cấu hình và chạy

### Wi-Fi tự chọn cho Wokwi và ESP32 thật

Firmware dùng chung một build (`esp32dev`) cho cả Wokwi và ESP32 thật. Khi khởi động, firmware thử SSID/mật khẩu trong `include/secrets.h`; nếu không kết nối được thì thử điểm truy cập ảo `Wokwi-GUEST` (không mật khẩu). Vì vậy không cần đổi Wi-Fi hay build profile khi chuyển môi trường. Build bằng `pio run -e esp32dev`; mở Wokwi bằng cấu hình `wokwi.toml`, hoặc nạp firmware lên board bằng `pio run -e esp32dev -t upload`. Wi-Fi thật vẫn phải là mạng 2.4 GHz mà ESP32 truy cập được.

1. Tạo `include/secrets.h` từ `include/secrets.h.example` nếu chưa có.
2. Điền Template ID, Template Name, Auth Token của Blynk và SSID/mật khẩu Wi-Fi 2.4 GHz của ESP32 thật. Không đưa Auth Token hoặc mật khẩu Wi-Fi lên Git.
3. Dùng cùng môi trường `esp32dev` để chạy mô phỏng hoặc nạp board thật. Firmware tự thử Wi-Fi thật rồi chuyển sang `Wokwi-GUEST` nếu cần.
4. Mở Serial Monitor ở 115200 baud. Xác nhận Wi-Fi kết nối thành công rồi kiểm tra Blynk trước khi thử điều khiển từ xa.

### Khắc phục lỗi kết nối mô phỏng

Khi chạy Wokwi, log có thể hiện lần thử SSID nhà trước; nếu không kết nối được, firmware tự chuyển sang `Wokwi-GUEST`. ESP32 thật sẽ kết nối SSID trong `secrets.h` nếu đúng mật khẩu và mạng 2.4 GHz.

Log được cung cấp trước đó cho thấy LCD khởi tạo thành công, nhưng Wi-Fi mô phỏng thất bại và Blynk bị bỏ qua. Chưa có log xác nhận điều khiển Blynk thành công trong mô phỏng.

## Mô phỏng và sơ đồ

- Sơ đồ mạch: [`diagram.json`](diagram.json)
- Cấu hình mô phỏng: [`wokwi.toml`](wokwi.toml)
- Mô tả chip: [`chips/soil_sensor.chip.json`](chips/soil_sensor.chip.json)
- Mã nguồn chip: [`chips/soil_sensor.chip.c`](chips/soil_sensor.chip.c)
- Firmware: [`src/main.cpp`](src/main.cpp)

Trong firmware, `USE_CUSTOM_SOIL_SENSOR` đang bật theo mặc định: chip `soil_sensor` nối GPIO 35 và thanh điều khiển của chip đặt trực tiếp độ ẩm đất. Biến trở cũ vẫn nối GPIO 34 và có thể dùng thay chip bằng cách đặt `USE_CUSTOM_SOIL_SENSOR` thành `false` trong `src/main.cpp`. Hai nguồn có cách ánh xạ analog riêng để kết quả phần trăm phù hợp với từng loại nguồn.

## Slide báo cáo

Bộ slide báo cáo có 10 trang, từ tổng quan, phần cứng và ngưỡng điều khiển đến các kịch bản demo. Các ảnh xem trước được render từ file PowerPoint hiện tại; trang cuối gom ảnh Wokwi, dashboard và Telegram. Ảnh dashboard minh họa giao diện lịch sử/cảnh báo/cài đặt, không xác nhận trạng thái kết nối Blynk trực tiếp.

- [Mở file PowerPoint](output/BaoCao_Nha_Kinh_Thong_Minh_Nhom3_cap_nhat.pptx)
- [Xem ảnh trang 10: minh chứng mô phỏng và giao diện](docs/images/slides/slide-10.png)

![Tổng quan 10 trang trình bày](docs/images/slides/overview.png)

<details>
<summary>Trang 01 · Trang bìa và thành viên</summary>

![Trang 01 · Trang bìa](docs/images/slides/slide-01.png)
</details>

<details>
<summary>Trang 02 · Tổng quan luồng dữ liệu</summary>

![Trang 02 · Tổng quan hệ thống](docs/images/slides/slide-02.png)
</details>

<details>
<summary>Trang 03 · Thiết bị và chân kết nối</summary>

![Trang 03 · Thiết bị](docs/images/slides/slide-03.png)
</details>

<details>
<summary>Trang 04 · Nguyên lý AUTO và ngưỡng</summary>

![Trang 04 · Nguyên lý điều khiển](docs/images/slides/slide-04.png)
</details>

<details>
<summary>Trang 05 · Datastream và điều khiển Blynk</summary>

![Trang 05 · Blynk](docs/images/slides/slide-05.png)
</details>

<details>
<summary>Trang 06 · Cài đặt hệ thống</summary>

![Trang 06 · Cài đặt](docs/images/slides/slide-06.png)
</details>

<details>
<summary>Trang 07 · Demo nhiệt độ cao</summary>

![Trang 07 · Demo nhiệt độ cao](docs/images/slides/slide-07.png)
</details>

<details>
<summary>Trang 08 · Demo độ ẩm đất thấp</summary>

![Trang 08 · Demo đất khô](docs/images/slides/slide-08.png)
</details>

<details>
<summary>Trang 09 · Demo điều khiển từ xa qua Blynk và Telegram</summary>

![Trang 09 · Điều khiển từ xa](docs/images/slides/slide-09.png)
</details>

<details>
<summary>Trang 10 · Ảnh Wokwi, dashboard và Telegram</summary>

![Trang 10 · Minh chứng mô phỏng và giao diện](docs/images/slides/slide-10.png)
</details>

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
