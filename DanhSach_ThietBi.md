# 🌿 DANH SÁCH THIẾT BỊ THỰC TẾ - Nhà Kính Thông Minh (Nhóm 3)

## Tổng quan dự án

Hệ thống nhà kính thông minh sử dụng ESP32 để giám sát nhiệt độ, độ ẩm không khí, độ ẩm đất
và tự động điều khiển quạt tản nhiệt, máy bơm tưới nước, mái vòm che nắng.
Dữ liệu được gửi lên Blynk Cloud để theo dõi từ xa qua điện thoại.

---

## 📋 Bảng tổng hợp thiết bị

| STT | Thiết bị | Số lượng | Chức năng | Ghi chú |
|:---:|:---------|:--------:|:----------|:--------|
| 1 | ESP32 DevKit V1 (30 chân) | 1 | Vi điều khiển trung tâm, kết nối WiFi | Chọn loại 30 chân (15 chân mỗi bên) |
| 2 | Cảm biến DHT22 | 1 | Đo nhiệt độ + độ ẩm không khí | Cắm vào 3.3V, chân DATA → GPIO 4 |
| 3 | Cảm biến ẩm đất FC-28 (YL-69) | 1 | Đo độ ẩm đất | ⚠️ **Chỉ cắm 3.3V**, chân AO → GPIO 34 |
| 4 | Màn hình LCD 1602 + Module I2C | 1 | Hiển thị thông số lên màn hình | SDA → GPIO 21, SCL → GPIO 22. Cắm 5V |
| 5 | Module Relay 1 kênh (5V) | 2 | Đóng/ngắt Quạt và Máy bơm | IN Quạt → GPIO 26, IN Bơm → GPIO 27 |
| 6 | Module Driver A4988 | 1 | Điều khiển động cơ bước | STEP → GPIO 25, DIR → GPIO 33 |
| 7 | Động cơ bước NEMA 17 | 1 | Mở/đóng mái vòm che nắng | 4 dây, nối qua A4988 |
| 8 | LED đỏ 5mm | 1 | Cảnh báo nhiệt độ cao | Qua điện trở 220Ω → GPIO 14 |
| 9 | LED vàng 5mm | 1 | Cảnh báo đất khô | Qua điện trở 220Ω → GPIO 12 |
| 10 | LED xanh lá 5mm | 1 | Trạng thái bình thường | Qua điện trở 220Ω → GPIO 13 |
| 11 | Điện trở 220Ω | 3 | Hạn dòng cho 3 đèn LED | Mỗi LED 1 điện trở |
| 12 | Breadboard (830 lỗ) | 1 | Bo cắm mạch thử | Loại lớn, có 2 thanh nguồn |
| 13 | Dây cắm Breadboard (Jumper) | ~30 sợi | Nối dây giữa các linh kiện | Mua bộ đực-đực + đực-cái |
| 14 | Quạt mini 5V DC | 1 | Tản nhiệt nhà kính | Nối qua Relay 1 |
| 15 | Máy bơm mini 5V DC | 1 | Tưới nước | Nối qua Relay 2 |
| 16 | Nguồn 5V (Adapter hoặc USB) | 1 | Cấp nguồn cho toàn bộ hệ thống | Dùng sạc điện thoại 5V/2A là đủ |
| 17 | Tụ điện 100µF (16V) | 1 | Lọc nguồn cho A4988 | Cắm giữa VMOT và GND trên A4988 |

---

## 🔌 Sơ đồ chân ESP32 (30 chân) — Bảng đấu nối

```
              ┌──────────────────┐
        3V3  ─┤  1            30 ├─  VIN (5V)
         EN  ─┤  2            29 ├─  GND
  VP (D36)   ─┤  3            28 ├─  D23
  VN (D39)   ─┤  4            27 ├─  D22 ──── LCD SCL
 ►D34 ───────┤  5            26 ├─  TX0
        D35  ─┤  6            25 ├─  RX0
►D33 ────────┤  7            24 ├─  D21 ──── LCD SDA
►D25 ────────┤  8            23 ├─  GND
►D26 ────────┤  9            22 ├─  D19
►D27 ────────┤ 10            21 ├─  D18
►D14 ────────┤ 11            20 ├─  D5
►D12 ────────┤ 12            19 ├─  D17
        GND  ─┤ 13            18 ├─  D16
►D13 ────────┤ 14            17 ├─ ►D4
              │ 15 (USB)      16 ├─  D0/D2/D15
              └──────────────────┘

  ► = Chân đang sử dụng trong dự án
```

### Chi tiết chân đang sử dụng:

| Chân ESP32 | GPIO | Thiết bị | Loại tín hiệu |
|:-----------|:----:|:---------|:---------------|
| D4 | GPIO 4 | DHT22 (DATA) | Digital Input |
| D34 | GPIO 34 | Cảm biến ẩm đất (AO) | Analog Input |
| D26 | GPIO 26 | Relay Quạt (IN) | Digital Output |
| D27 | GPIO 27 | Relay Máy bơm (IN) | Digital Output |
| D14 | GPIO 14 | LED Đỏ (qua R 220Ω) | Digital Output |
| D12 | GPIO 12 | LED Vàng (qua R 220Ω) | Digital Output |
| D13 | GPIO 13 | LED Xanh (qua R 220Ω) | Digital Output |
| D25 | GPIO 25 | A4988 STEP | Digital Output |
| D33 | GPIO 33 | A4988 DIR | Digital Output |
| D21 | GPIO 21 | LCD I2C SDA | I2C Data |
| D22 | GPIO 22 | LCD I2C SCL | I2C Clock |
| 3V3 | — | Nguồn 3.3V cho DHT22, FC-28 | Power |
| VIN | — | Nguồn 5V cho LCD, Relay, A4988 | Power |
| GND | — | Mass chung | Ground |

---

## ⚡ Sơ đồ đấu nối từng thiết bị

### 1. Cảm biến DHT22
```
DHT22          ESP32
 VCC  ───────  3V3
 DATA ───────  D4  (GPIO 4)
 GND  ───────  GND
```

### 2. Cảm biến ẩm đất FC-28
```
FC-28          ESP32
 VCC  ───────  3V3   ⚠️ TUYỆT ĐỐI KHÔNG CẮM 5V!
 AO   ───────  D34  (GPIO 34)
 GND  ───────  GND
```
> **⚠️ LƯU Ý QUAN TRỌNG:** Chân Analog GPIO 34 của ESP32 chỉ chịu được tối đa 3.3V.
> Nếu cắm FC-28 vào 5V, tín hiệu ra sẽ vượt quá 3.3V và **CÓ THỂ LÀM CHÁY ESP32!**

> **📝 Về code:** Ngoài đời thực, cảm biến FC-28 có giá trị **ngược** so với biến trở:
> - Đất ướt → Giá trị ADC **thấp**
> - Đất khô → Giá trị ADC **cao**
>
> Bạn cần sửa dòng `map()` trong file `main.cpp` (dòng 160) từ:
> ```cpp
> // Biến trở (Wokwi): 
> currentSoilMoisturePercent = map(rawAnalogValue, 0, 4095, 0, 100);
> 
> // FC-28 thực tế (đảo ngược):
> currentSoilMoisturePercent = map(rawAnalogValue, 4095, 1500, 0, 100);
> ```

### 3. Màn hình LCD 1602 + I2C
```
LCD I2C        ESP32
 VCC  ───────  VIN (5V)
 GND  ───────  GND
 SDA  ───────  D21  (GPIO 21)
 SCL  ───────  D22  (GPIO 22)
```

### 4. Module Relay Quạt
```
Relay Quạt     ESP32
 VCC  ───────  VIN (5V)
 GND  ───────  GND
 IN   ───────  D26  (GPIO 26)

Quạt 5V DC: Nối vào cổ COM và NO của Relay
```

### 5. Module Relay Máy bơm
```
Relay Bơm      ESP32
 VCC  ───────  VIN (5V)
 GND  ───────  GND
 IN   ───────  D27  (GPIO 27)

Bơm 5V DC: Nối vào cổ COM và NO của Relay
```

### 6. Module A4988 + Động cơ bước NEMA 17
```
A4988          ESP32
 VDD  ───────  3V3
 GND  ───────  GND
 STEP ───────  D25  (GPIO 25)
 DIR  ───────  D33  (GPIO 33)
 RESET ──┐
 SLEEP ──┘    (Nối chập 2 chân này lại với nhau)

A4988          NEMA 17
 1A   ───────  Cuộn B+
 1B   ───────  Cuộn B-
 2A   ───────  Cuộn A+
 2B   ───────  Cuộn A-

A4988          Nguồn
 VMOT ───────  VIN (5V) — qua tụ lọc 100µF
 GND  ───────  GND
```

### 7. Đèn LED cảnh báo (x3)
```
ESP32 D14 ──── R 220Ω ──── LED Đỏ (+) ──── GND
ESP32 D12 ──── R 220Ω ──── LED Vàng (+) ── GND
ESP32 D13 ──── R 220Ω ──── LED Xanh (+) ── GND
```

---

## 🛒 Gợi ý mua hàng (Tham khảo)

| Thiết bị | Giá tham khảo (VNĐ) | Nơi mua |
|:---------|:--------------------:|:--------|
| ESP32 DevKit V1 (30 chân) | 75.000 - 120.000 | Shopee, Điện tử Nshop, Cytron |
| DHT22 | 35.000 - 60.000 | Shopee |
| FC-28 Cảm biến ẩm đất | 15.000 - 25.000 | Shopee |
| LCD 1602 + Module I2C | 30.000 - 50.000 | Shopee, Nshop |
| Module Relay 1 kênh (x2) | 10.000 - 15.000 / cái | Shopee |
| A4988 Driver | 15.000 - 25.000 | Shopee |
| NEMA 17 Stepper Motor | 80.000 - 150.000 | Shopee, Lazada |
| LED 5mm (bộ 3 màu) | 3.000 - 5.000 | Shopee |
| Điện trở 220Ω (bộ 10 con) | 2.000 - 5.000 | Shopee |
| Breadboard 830 lỗ | 20.000 - 35.000 | Shopee |
| Dây jumper (bộ 40 sợi) | 15.000 - 25.000 | Shopee |
| Quạt mini 5V | 15.000 - 30.000 | Shopee |
| Bơm mini 5V | 20.000 - 40.000 | Shopee |
| Tụ điện 100µF 16V | 1.000 - 2.000 | Shopee |
| **TỔNG ƯỚC TÍNH** | **~350.000 - 600.000** | |

---

## ✅ Checklist trước khi lắp ráp

- [ ] Kiểm tra ESP32 hoạt động bằng cách cắm USB vào máy tính, mở Serial Monitor
- [ ] Cắm FC-28 vào **3.3V** (KHÔNG PHẢI 5V!)
- [ ] Nối chập chân RESET và SLEEP của A4988
- [ ] Gắn tụ lọc 100µF vào VMOT và GND trên A4988
- [ ] Đổi WiFi trong `secrets.h` thành tên WiFi thật của bạn
- [ ] Đổi dòng `map()` trong `main.cpp` cho phù hợp với cảm biến FC-28 thật
- [ ] Tạo tài khoản Blynk và điền Auth Token vào `secrets.h`
- [ ] Build lại code trước khi nạp vào ESP32

---

*Tài liệu này được tạo cho dự án Nhà Kính Thông Minh - Nhóm 3 - HCMUTE 2025*
