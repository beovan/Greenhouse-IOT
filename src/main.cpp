#include "secrets.h"

#include <Arduino.h>
#include <Wire.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>
#include <AccelStepper.h>

#if ENABLE_BLYNK
#include <BlynkSimpleEsp32.h>
#endif

#if ENABLE_AZURE
#include <PubSubClient.h>
#endif

const char WIFI_SSID_CONFIG[] = WIFI_SSID;
const char WIFI_PASS_CONFIG[] = WIFI_PASS;

const int DHT_PIN = 4;
const int SOIL_MOISTURE_PIN = 34;
const int FAN_RELAY_PIN = 26;
const int PUMP_RELAY_PIN = 27;
const int LED_RED_PIN = 14;
const int LED_YELLOW_PIN = 12;
const int LED_GREEN_PIN = 13;
const int BUZZER_PIN = 19;   // Còi chíp báo động — chân dương (+) → D19
const int STEP_PIN = 25;
const int DIR_PIN = 33;

const float TEMPERATURE_THRESHOLD = 32.0;
const int SOIL_MOISTURE_THRESHOLD = 40;

#if ENABLE_BLYNK
const int BLYNK_VPIN_TEMPERATURE = V0;
const int BLYNK_VPIN_HUMIDITY = V1;
const int BLYNK_VPIN_SOIL_MOISTURE = V2;
const int BLYNK_VPIN_FAN_STATUS = V3;
const int BLYNK_VPIN_PUMP_STATUS = V4;
BlynkTimer systemTimer;
#endif

DHT dhtSensor(DHT_PIN, DHT22);
LiquidCrystal_I2C lcdDisplay(0x27, 16, 2);
AccelStepper roofStepper(AccelStepper::DRIVER, STEP_PIN, DIR_PIN);

#if ENABLE_AZURE
WiFiClient espClient;
PubSubClient mqttClient(espClient);
#endif

float currentTemperature = 0;
float currentHumidity = 0;
int currentSoilMoisturePercent = 0;

bool isFanActive = false;
bool isPumpActive = false;
bool isRoofOpen = false;

// Variables for timing if BlynkTimer is not used
unsigned long lastCycleTime = 0;
const unsigned long CYCLE_INTERVAL = 2500; // DHT22 can >= 2s giua 2 lan doc
unsigned long lastReconnectTime = 0;
const unsigned long RECONNECT_INTERVAL = 30000;


void activateRelay(int relayPin) {
  digitalWrite(relayPin, HIGH);
}

void deactivateRelay(int relayPin) {
  digitalWrite(relayPin, LOW);
}

void turnOnLed(int ledPin) {
  digitalWrite(ledPin, HIGH);
}

void turnOffLed(int ledPin) {
  digitalWrite(ledPin, LOW);
}

void turnOffAllWarningLeds() {
  turnOffLed(LED_RED_PIN);
  turnOffLed(LED_YELLOW_PIN);
  turnOffLed(LED_GREEN_PIN);
}

void initializeOutputPins() {
  pinMode(FAN_RELAY_PIN, OUTPUT);
  pinMode(PUMP_RELAY_PIN, OUTPUT);
  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(LED_YELLOW_PIN, OUTPUT);
  pinMode(LED_GREEN_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);      // Còi chíp báo động

  deactivateRelay(FAN_RELAY_PIN);
  deactivateRelay(PUMP_RELAY_PIN);
  turnOffAllWarningLeds();
  digitalWrite(BUZZER_PIN, LOW);    // Tắt còi lúc khởi động
}

void showStartupScreen() {
  Serial.println("\n=================================");
  Serial.println("  NHA KINH THONG MINH - NHOM 3  ");
  Serial.println("=================================");
  Serial.println("[SYSTEM] Dang khoi tao man hinh LCD...");
  Wire.begin(21, 22);
  Wire.setClock(50000); // 50kHz: xung I2C on dinh cao, chong nhieu tot
  lcdDisplay.init();
  lcdDisplay.backlight();
  lcdDisplay.clear();
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("Greenhouse Smart");
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("Nhom 3 - Ready! ");
  Serial.println("[SYSTEM] Khoi tao LCD thanh cong!");
}

void connectToWiFi() {
  Serial.print("[WIFI] Dang ket noi toi WiFi: ");
  Serial.println(WIFI_SSID_CONFIG);

  WiFi.begin(WIFI_SSID_CONFIG, WIFI_PASS_CONFIG);

  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("Connecting WiFi ");
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("Please wait...  ");

  unsigned long wifiTimeout = millis() + 15000;
  while (WiFi.status() != WL_CONNECTED && millis() < wifiTimeout) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  lcdDisplay.setCursor(0, 1);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[WIFI] Ket noi WiFi thanh cong! IP: ");
    Serial.println(WiFi.localIP());
    lcdDisplay.print("WiFi Connected! ");
  } else {
    Serial.println("[WIFI] Ket noi WiFi THAT BAI! (Kiem tra lai SSID & Pass trong secrets.h)");
    lcdDisplay.print("WiFi Failed!    ");
  }
  delay(1000);
}

#if ENABLE_BLYNK
void connectToBlynk() {
  Blynk.config(BLYNK_AUTH_TOKEN); // luon config de lan reconnect sau con dung duoc
  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("[BLYNK] Bo qua vi chua co WiFi\r\n");
    return;
  }
  Blynk.connect(5000);
}

void attemptBlynkReconnect() {
  if (WiFi.status() == WL_CONNECTED && !Blynk.connected()) {
    Blynk.connect(3000);
  }
}
#endif

#if ENABLE_AZURE
void connectToMQTT() {
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  if (WiFi.status() == WL_CONNECTED) {
    mqttClient.connect(MQTT_DEVICE_ID, MQTT_USERNAME, MQTT_PASSWORD);
  }
}

void attemptMQTTReconnect() {
  if (WiFi.status() == WL_CONNECTED && !mqttClient.connected()) {
    mqttClient.connect(MQTT_DEVICE_ID, MQTT_USERNAME, MQTT_PASSWORD);
  }
}
#endif

void readAllSensors() {
  float temp = dhtSensor.readTemperature();
  float hum = dhtSensor.readHumidity();

  // Chi cap nhat khi doc duoc gia tri hop le, tranh bi NaN lam loi LCD/he thong
  if (!isnan(temp) && temp >= -10.0 && temp <= 80.0) {
    currentTemperature = temp;
  }
  if (!isnan(hum) && hum >= 0.0 && hum <= 100.0) {
    currentHumidity = hum;
  }

  int rawAnalogValue = analogRead(SOIL_MOISTURE_PIN);
  // Đảo ngược: 4095 (khô/không cắm) = 0%, ~1500 (nhúng nước) = 100%
  currentSoilMoisturePercent = map(rawAnalogValue, 4095, 1500, 0, 100);
  currentSoilMoisturePercent = constrain(currentSoilMoisturePercent, 0, 100);
}

bool isSensorDataValid() {
  // DHT22: Dải đo hợp lệ 0-80°C và 0-100% độ ẩm
  if (isnan(currentTemperature) || isnan(currentHumidity)) return false;
  if (currentTemperature < -10 || currentTemperature > 80) return false;
  if (currentHumidity < 0 || currentHumidity > 100) return false;
  return true;
}

bool isTemperatureTooHigh() {
  return currentTemperature > TEMPERATURE_THRESHOLD;
}

bool isSoilTooDry() {
  return currentSoilMoisturePercent < SOIL_MOISTURE_THRESHOLD;
}

void controlFanBasedOnTemperature() {
  if (isTemperatureTooHigh()) {
    activateRelay(FAN_RELAY_PIN);
    isFanActive = true;
    
    // Mở mái vòm (quay 200 bước ~ 1 vòng)
    if (!isRoofOpen) {
      roofStepper.moveTo(200);
      isRoofOpen = true;
    }
  } else {
    deactivateRelay(FAN_RELAY_PIN);
    isFanActive = false;
    
    // Đóng mái vòm (quay về vị trí 0)
    if (isRoofOpen) {
      roofStepper.moveTo(0);
      isRoofOpen = false;
    }
  }
}

// Dat true khi da mua du linh kien (nguon rieng, tu, diode, cong tac SS12D00) de bat lai bom
const bool ENABLE_PUMP = true;

const int SOIL_PUMP_OFF_THRESHOLD = 55;            // tat bom khi dat >= 55% (hysteresis)
const unsigned long PUMP_MIN_ON_TIME = 5000;       // bom chay toi thieu 5s, tranh dong/ngat lien tuc
unsigned long pumpStartTime = 0;

void controlPumpBasedOnSoilMoisture() {
  if (!ENABLE_PUMP) {
    deactivateRelay(PUMP_RELAY_PIN);
    isPumpActive = false;
    return;
  }
  if (!isPumpActive && isSoilTooDry()) {
    activateRelay(PUMP_RELAY_PIN);
    isPumpActive = true;
    pumpStartTime = millis();
  } else if (isPumpActive &&
             currentSoilMoisturePercent >= SOIL_PUMP_OFF_THRESHOLD &&
             millis() - pumpStartTime >= PUMP_MIN_ON_TIME) {
    deactivateRelay(PUMP_RELAY_PIN);
    isPumpActive = false;
  }
}

void updateWarningLeds() {
  turnOffAllWarningLeds();

  if (isTemperatureTooHigh()) {
    turnOnLed(LED_RED_PIN);
  }

  if (isSoilTooDry()) {
    turnOnLed(LED_YELLOW_PIN);
  }

  if (!isTemperatureTooHigh() && !isSoilTooDry()) {
    turnOnLed(LED_GREEN_PIN);
  }
}

// Còi chíp: kêu ngắt quãng (beep nhịp) khi có cảnh báo để không ngâm dòng gây sụt áp LCD
unsigned long lastBuzzerToggleTime = 0;
bool buzzerCurrentState = false;

void updateBuzzer() {
  bool alarmCondition = isTemperatureTooHigh() || isSoilTooDry();
  
  if (!alarmCondition) {
    if (buzzerCurrentState) {
      digitalWrite(BUZZER_PIN, LOW);
      buzzerCurrentState = false;
    }
    return;
  }

  // Kêu ngắt quãng: 300ms kêu, 700ms nghỉ để giảm tải nguồn và chống sụt áp
  unsigned long now = millis();
  unsigned long interval = buzzerCurrentState ? 300 : 700;
  if (now - lastBuzzerToggleTime >= interval) {
    lastBuzzerToggleTime = now;
    buzzerCurrentState = !buzzerCurrentState;
    digitalWrite(BUZZER_PIN, buzzerCurrentState ? HIGH : LOW);
  }
}

// Biến đếm để tự động "hồi sinh" LCD nếu bị xung nhiễu làm trượt thanh ghi
int lcdRefreshCounter = 0;

void recoverLcdIfNeeded() {
  // Mỗi 10 chu kỳ (~25s), hoặc khi vừa có thao tác đóng/ngắt Bơm/Quạt,
  // tái khởi động lại chế độ 4-bit của LCD để xóa sạch ký tự rác/giun dế
  Wire.beginTransmission(0x27);
  byte error = Wire.endTransmission();

  if (error != 0 || ++lcdRefreshCounter >= 10) {
    lcdRefreshCounter = 0;
    lcdDisplay.init();
    lcdDisplay.backlight();
  }
}

void updateLcd() {
  recoverLcdIfNeeded();

  char line1[17];
  char line2[17];

  // Line 1: "T:28.8C  H: 69% " (Chinh xac 16 ky tu, khong tran man hinh)
  snprintf(line1, sizeof(line1), "T:%4.1fC  H:%3d%% ", currentTemperature, (int)currentHumidity);

  // Line 2: "S:  0% F:OF P:ON" (Chinh xac 16 ky tu: S = Soil, F = Fan, P = Pump)
  snprintf(line2, sizeof(line2), "S:%3d%% F:%s P:%s", 
           currentSoilMoisturePercent, 
           isFanActive ? "ON" : "OF", 
           isPumpActive ? "ON" : "OF");

  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print(line1);
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print(line2);
}

void sendSensorDataToCloud() {
#if ENABLE_BLYNK
  if (Blynk.connected()) {
    Blynk.virtualWrite(BLYNK_VPIN_TEMPERATURE, currentTemperature);
    Blynk.virtualWrite(BLYNK_VPIN_HUMIDITY, currentHumidity);
    Blynk.virtualWrite(BLYNK_VPIN_SOIL_MOISTURE, currentSoilMoisturePercent);
    Blynk.virtualWrite(BLYNK_VPIN_FAN_STATUS, isFanActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_PUMP_STATUS, isPumpActive ? 1 : 0);
  }
#endif

#if ENABLE_AZURE
  if (mqttClient.connected()) {
    String payload = "{";
    payload += "\"temperature\":" + String(currentTemperature, 1) + ",";
    payload += "\"humidity\":" + String(currentHumidity, 1) + ",";
    payload += "\"soilMoisture\":" + String(currentSoilMoisturePercent) + ",";
    payload += "\"fanStatus\":" + String(isFanActive ? 1 : 0) + ",";
    payload += "\"pumpStatus\":" + String(isPumpActive ? 1 : 0);
    payload += "}";
    
    // Azure IoT Hub MQTT format: devices/{device_id}/messages/events/
    String topic = "devices/" + String(MQTT_DEVICE_ID) + "/messages/events/";
    mqttClient.publish(topic.c_str(), payload.c_str());
  }
#endif
}

void executeSystemCycle() {
  readAllSensors();

  if (!isSensorDataValid()) {
    Serial.println("[CANH BAO] Khong doc duoc DHT22! (Giu nguyen gia tri cu de tiep tuc giam sat dat & LCD)");
  }

  Serial.printf("[SENSOR] Nhiet do: %.1f C | Do am: %.1f %% | Dat: %d %% | Quat: %s | Bom: %s\r\n", 
                currentTemperature, currentHumidity, currentSoilMoisturePercent,
                isFanActive ? "BAT" : "TAT", isPumpActive ? "BAT" : "TAT");

  controlFanBasedOnTemperature();
  controlPumpBasedOnSoilMoisture();
  updateWarningLeds();
  updateBuzzer();    // Còi chíp báo động khi nhiệt độ cao hoặc đất khô
  updateLcd();
  sendSensorDataToCloud();
}

void checkReconnects() {
#if ENABLE_BLYNK
  attemptBlynkReconnect();
#endif
#if ENABLE_AZURE
  attemptMQTTReconnect();
#endif
}

void setup() {
  Serial.begin(115200);
  delay(1000); // Chờ cổng Serial ổn định
  Serial.println("\n[ESP32] He thong nha kinh khoi dong...");

  initializeOutputPins();
  
  // Cấu hình động cơ bước
  roofStepper.setMaxSpeed(500);
  roofStepper.setAcceleration(200);
  
  dhtSensor.begin();
  showStartupScreen();
  delay(2000);

  connectToWiFi();

#if ENABLE_BLYNK
  connectToBlynk();
  systemTimer.setInterval(CYCLE_INTERVAL, executeSystemCycle);
  systemTimer.setInterval(RECONNECT_INTERVAL, checkReconnects);
#endif

#if ENABLE_AZURE
  connectToMQTT();
#endif

  lcdDisplay.clear();
  Serial.println("[ESP32] Da hoan tat setup! Bat dau chu ky giam sat (loop)...");
}

void loop() {
#if ENABLE_BLYNK
  if (Blynk.connected()) {
    Blynk.run();
  }
  systemTimer.run();
#else
  // Nếu không dùng BlynkTimer, dùng millis() tiêu chuẩn
  unsigned long currentMillis = millis();
  if (currentMillis - lastCycleTime >= CYCLE_INTERVAL) {
    lastCycleTime = currentMillis;
    executeSystemCycle();
  }
  if (currentMillis - lastReconnectTime >= RECONNECT_INTERVAL) {
    lastReconnectTime = currentMillis;
    checkReconnects();
  }
#endif

#if ENABLE_AZURE
  if (mqttClient.connected()) {
    mqttClient.loop();
  }
#endif

  // Hàm này phải được gọi liên tục trong loop() để động cơ bước quay mượt mà
  roofStepper.run();

  // Cập nhật nhịp kêu còi báo động (ngắt quãng để không sụt áp)
  updateBuzzer();
}