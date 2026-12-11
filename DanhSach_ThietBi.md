# 🌿 DANH SÁCH THIẾT BỊ & SƠ ĐỒ ĐẤU NỐI — Nhà Kính Thông Minh (Nhóm 3)

## Tổng quan dự án

Hệ thống nhà kính thông minh sử dụng ESP32 (30 chân) để giám sát nhiệt độ, độ ẩm không khí,
độ ẩm đất và tự động điều khiển quạt tản nhiệt, máy bơm tưới nước, còi cảnh báo.
Dữ liệu được đồng bộ hai chiều với Blynk Cloud để theo dõi thông số, bật/tắt Quạt – Bơm – Còi
và chuyển chế độ Tự động/Thủ công từ xa khi gặp sự cố hoặc không cần thiết qua điện thoại.

---

## 📋 Bảng tổng hợp thiết bị

| STT | Thiết bị | SL | Chức năng | Ghi chú |
|:---:|:---------|:--:|:----------|:--------|
| 1 | ESP32 DevKit V1 (30 chân) | 1 | Vi điều khiển trung tâm, WiFi | 15 chân mỗi bên |
| 2 | Cảm biến DHT22 | 1 | Đo nhiệt độ + độ ẩm không khí | Cắm 3.3V, DATA → D4 |
| 3 | Cảm biến ẩm đất FC-28 (YL-69) | 1 | Đo độ ẩm đất | ⚠️ **Chỉ cắm 3.3V**, AO → D34 |
| 4 | Màn hình LCD 1602 + Module I2C | 1 | Hiển thị thông số | SDA → D21, SCL → D22. Cắm 5V |
| 5 | Module Relay 2 kênh (5V) | 1 | Đóng/ngắt Quạt và Máy bơm | IN1 → D26, IN2 → D27 |
| 6 | LED đỏ 5mm | 1 | Cảnh báo nhiệt độ cao | Qua R 220Ω → D14 |
| 7 | LED vàng 5mm | 1 | Cảnh báo đất khô | Qua R 220Ω → D12 |
| 8 | LED xanh lá 5mm | 1 | Trạng thái bình thường | Qua R 220Ω → D13 |
| 9 | Điện trở 220Ω | 3 | Hạn dòng cho 3 đèn LED | Mỗi LED 1 điện trở |
| 10 | Breadboard (830 lỗ) | 1 | Bo cắm mạch thử | Loại lớn, có 2 thanh nguồn |
| 11 | Dây cắm Breadboard (Jumper) | ~25 sợi | Nối dây giữa các linh kiện | Bộ đực-đực + đực-cái |
| 12 | Quạt mini 5V DC | 1 | Tản nhiệt nhà kính | Nối qua Relay kênh 1 (NO1) |
| 13 | Máy bơm mini 5V DC | 1 | Tưới nước | Nối qua Relay kênh 2 (NO2) |
| 14 | Nguồn 5V (Adapter hoặc USB) | 1 | Cấp nguồn cho toàn bộ | Sạc điện thoại 5V/2A là đủ |
| 15 | **Tụ hóa 470µF / 16V** | 1 | Lọc nguồn, chống sụt áp khi bơm/quạt chạy | (+) → VIN 5V, (−) → GND |
| 16 | **Công tắc gạt SS12D00** | 2 | SW1: Khóa nguồn máy bơm lúc khởi động · SW2: Tắt tiếng còi | SW1: Chân1→VIN, Chân2→COM2 Relay · SW2: Chân1→D19, Chân2→Buzzer(+) |
| 17 | **Diode 1N4007** | 2 | Dập xung ngược EMF bơm & quạt, chống nhiễu LCD | Vạch bạc → NO1/NO2 Relay; đầu đen → GND |
| 18 | **Còi chíp / Buzzer 5V** | 1 | Báo động khi nhiệt độ cao hoặc đất khô | (+) → D19, (−) → GND |

---

## ⚡ Phân chia nguồn trên Breadboard

```
    ┌─────────────────── BREADBOARD ───────────────────┐
    │                                                    │
    │  Đường 3.3V (Trái)          Đường 5V (Phải)       │
    │  ──── + ──── (đỏ)          ──── + ──── (đỏ)       │
    │  ──── - ──── (xanh)        ──── - ──── (xanh)     │
    │                                                    │
    └────────────────────────────────────────────────────┘

    ESP32 3V3  ──────►  Vạch + bên TRÁI  (cấp cho DHT22, FC-28)
    ESP32 VIN  ──────►  Vạch + bên PHẢI  (cấp cho LCD, Relay)
    ESP32 GND  ──────►  Vạch - (nối chung cả 2 bên)
```

---

## 🔌 Sơ đồ chân ESP32 (30 chân)

```
              ┌──────────────────┐
        3V3  ─┤  1            30 ├─  VIN (5V)
         EN  ─┤  2            29 ├─  GND
  VP (D36)   ─┤  3            28 ├─  D23
  VN (D39)   ─┤  4            27 ├─ ►D22 ── LCD SCL
 ►D34 ───────┤  5            26 ├─  TX0
        D35  ─┤  6            25 ├─  RX0
        D33  ─┤  7            24 ├─ ►D21 ── LCD SDA
        D25  ─┤  8            23 ├─  GND
 ►D26 ───────┤  9            22 ├─  D19
 ►D27 ───────┤ 10            21 ├─  D18
 ►D14 ───────┤ 11            20 ├─  D5
 ►D12 ───────┤ 12            19 ├─  D17
        GND  ─┤ 13            18 ├─  D16
 ►D13 ───────┤ 14            17 ├─ ►D4 ── DHT22
              │ 15 (USB)      16 ├─  D0/D2/D15
              └──────────────────┘

  ► = Chân đang sử dụng trong dự án
```

### Bảng tổng hợp chân sử dụng:

| Chân | GPIO | Thiết bị | Loại |
|:-----|:----:|:---------|:-----|
| D4 | 4 | DHT22 (DATA) | Digital Input |
| D34 | 34 | FC-28 (AO) | Analog Input |
| D26 | 26 | Relay IN1 (Quạt) | Digital Output |
| D27 | 27 | Relay IN2 (Bơm) | Digital Output |
| D14 | 14 | LED Đỏ (qua R 220Ω) | Digital Output |
| D12 | 12 | LED Vàng (qua R 220Ω) | Digital Output |
| D13 | 13 | LED Xanh (qua R 220Ω) | Digital Output |
| D19 | 19 | Còi chíp Buzzer (+) | Digital Output |
| D21 | 21 | LCD I2C SDA | I2C Data |
| D22 | 22 | LCD I2C SCL | I2C Clock |
| 3V3 | — | Nguồn 3.3V (DHT22, FC-28) | Power |
| VIN | — | Nguồn 5V (LCD, Relay, Tụ 470µF, SS12D00) | Power |
| GND | — | Mass chung | Ground |

---

## 🔧 Sơ đồ kết nối chi tiết từng thiết bị

### 1. Cảm biến DHT22
```
DHT22          ESP32
 VCC  ───────  3V3 (vạch + trái)
 DATA ───────  D4
 GND  ───────  GND
```

### 2. Cảm biến ẩm đất FC-28 / YL-69
```
FC-28          ESP32
 VCC  ───────  3V3 (vạch + trái)
 AO   ───────  D34
 GND  ───────  GND
```

> [!CAUTION]
> **TUYỆT ĐỐI KHÔNG CẮM FC-28 VÀO 5V!**
> Chân Analog GPIO 34 của ESP32 chỉ chịu được tối đa 3.3V.
> Nếu cắm FC-28 vào 5V, tín hiệu ra sẽ vượt 3.3V → **CÓ THỂ CHÁY ESP32!**

> [!IMPORTANT]
> **Về code khi dùng FC-28 thật:** Cảm biến FC-28 có giá trị **ngược** so với biến trở trên Wokwi:
> - Đất ướt → ADC **thấp** | Đất khô → ADC **cao**
>
> Sửa dòng `map()` trong `main.cpp` (dòng 160):
> ```cpp
> // Wokwi (biến trở):
> currentSoilMoisturePercent = map(rawAnalogValue, 0, 4095, 0, 100);
>
> // Thiết bị thật (FC-28 - đảo ngược):
> currentSoilMoisturePercent = map(rawAnalogValue, 4095, 1500, 0, 100);
> ```

### 3. Màn hình LCD 1602 + I2C
```
LCD I2C        ESP32
 VCC  ───────  VIN / 5V (vạch + phải)
 GND  ───────  GND
 SDA  ───────  D21
 SCL  ───────  D22
```

### 4. Module Relay 2 kênh
```
Relay 2CH      ESP32
 DC+  ───────  VIN / 5V (vạch + phải)
 DC-  ───────  GND
 IN1  ───────  D26  (Điều khiển Quạt)
 IN2  ───────  D27  (Điều khiển Máy bơm)

 Quạt 5V DC  → cắm vào COM1 và NO1 của Relay
 Bơm 5V DC   → cắm vào COM2 và NO2 của Relay
```

### 5. Hệ thống 3 bóng LED cảnh báo (qua điện trở 220Ω)
```
ESP32 D14 ──── R 220Ω ──── LED Đỏ (+)    ──── GND   (Nhiệt độ cao)
ESP32 D12 ──── R 220Ω ──── LED Vàng (+)   ──── GND   (Đất khô)
ESP32 D13 ──── R 220Ω ──── LED Xanh lá (+) ──── GND   (Bình thường)
```

### 6. Còi chíp / Buzzer báo động + Công tắc tắt tiếng (SW2)
```
Buzzer / SW2    ESP32 / Breadboard
 ESP32 D19  ─── SW2 Chân 1 (vào)
 SW2 Chân 2 ─── Buzzer (+) dài
 SW2 Chân 3 ─── (để trống)
 Buzzer (−) ─── GND (Vạch xanh Breadboard)
```
> Buzzer kêu khi nhiệt độ vượt V7 (mặc định 32°C) **HOẶC** độ ẩm đất thấp hơn V8 (mặc định 40%) — đồng thời với LED đỏ/vàng.
> Gạt **SW2 về Chân 3** → Còi câm hoàn toàn (im lặng trong giờ học/đêm).

### 7. Tụ hóa 470µF (Lọc nguồn)
```
Tụ hóa 470µF   Breadboard
 Chân (+) dài ─── Vạch đỏ VIN 5V
 Chân (−) ngắn ── Vạch xanh GND
```
> ⚠️ Tụ **có cực** — nhìn vạch trắng/xám trên thân là cực âm (−). Cắm ngược → tụ nổ!

### 8. Công tắc gạt SS12D00 — 2 con

**SW1 — Khóa nguồn Máy bơm:**
```
SW1 Chân 1 (trái) ── Vạch đỏ VIN 5V (nguồn vào)
SW1 Chân 2 (giữa) ── COM2 của Relay (nguồn cấp cho bơm)
SW1 Chân 3 (phải) ── Để trống
```
> Gạt về Chân 3 → **Bơm bị cắt điện** (an toàn khi khởi động).
> Gạt về Chân 1 → **Bơm hoạt động** bình thường theo điều khiển Relay.

**SW2 — Tắt tiếng Còi:**
```
SW2 Chân 1 (trái) ── ESP32 D19 (tín hiệu báo động)
SW2 Chân 2 (giữa) ── Buzzer chân (+)
SW2 Chân 3 (phải) ── Để trống
```
> Gạt về Chân 3 → **Còi câm** (im lặng trong giờ học/đêm).
> Gạt về Chân 1 → **Còi hoạt động** bình thường khi có cảnh báo.

### 9. Diode 1N4007 (Dập xung nhiễu EMF)
```
Diode 1N4007   Relay / Breadboard
 Đầu vạch bạc ─── NO1 Relay (cùng dây đỏ Quạt)
 Đầu đen      ─── GND Breadboard

 Đầu vạch bạc ─── NO2 Relay (cùng dây đỏ Bơm)
 Đầu đen      ─── GND Breadboard
```
> Diode mắc song song ngược chiều với tải (quạt/bơm). Khi ngắt điện, xung điện ngược bị hấp thụ qua diode → LCD không bị nhiễu ký tự rác.

---

## 🛒 Gợi ý mua hàng (Tham khảo)

| Thiết bị | Giá (VNĐ) | Nơi mua |
|:---------|:---------:|:--------|
| ESP32 DevKit V1 (30 chân) | 75K - 120K | Shopee, Nshop, Cytron |
| DHT22 | 35K - 60K | Shopee |
| FC-28 Cảm biến ẩm đất | 15K - 25K | Shopee |
| LCD 1602 + Module I2C | 30K - 50K | Shopee, Nshop |
| Module Relay 2 kênh | 15K - 25K | Shopee |
| LED 5mm (bộ 3 màu) | 3K - 5K | Shopee |
| Điện trở 220Ω (bộ 10) | 2K - 5K | Shopee |
| Breadboard 830 lỗ | 20K - 35K | Shopee |
| Dây jumper (bộ 40 sợi) | 15K - 25K | Shopee |
| Quạt mini 5V | 15K - 30K | Shopee |
| Bơm mini 5V | 20K - 40K | Shopee |
| **Tụ hóa 470µF / 16V** | 2K - 5K | Shopee, tiệm linh kiện |
| **Công tắc gạt SS12D00** | 3K - 8K | Shopee, tiệm linh kiện |
| **Diode 1N4007 (bộ 5-10 con)** | 3K - 8K | Shopee, tiệm linh kiện |
| **Còi chíp Buzzer 5V** | 5K - 12K | Shopee |
| **TỔNG ƯỚC TÍNH** | **~280K - 470K** | |

---

## ✅ Checklist trước khi lắp ráp

- [ ] Kiểm tra ESP32 bằng cách cắm USB, mở Serial Monitor thấy log
- [ ] FC-28 cắm vào **3V3** (KHÔNG PHẢI 5V!)
- [ ] Tụ hóa 470µF cắm **đúng chiều** (+) vào VIN, (−) vào GND
- [ ] Diode 1N4007 **vạch bạc về phía Relay NO**, đầu đen về GND
- [ ] Công tắc SS12D00 gạt về phía **Chân 3** trước khi cấp nguồn
- [ ] Còi Buzzer (+) → D19, (−) → GND
- [ ] Đổi WiFi trong `secrets.h` thành tên WiFi thật
- [ ] Tạo tài khoản Blynk → điền Auth Token vào `secrets.h`
- [ ] Build lại code (`pio run`) trước khi nạp vào ESP32 (`pio run -t upload`)

---

*Tài liệu dự án Nhà Kính Thông Minh — Nhóm 3 — HCMUTE 2025*
