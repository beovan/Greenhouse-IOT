#include "secrets.h"

#include <Arduino.h>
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
const unsigned long CYCLE_INTERVAL = 2000;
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

  deactivateRelay(FAN_RELAY_PIN);
  deactivateRelay(PUMP_RELAY_PIN);
  turnOffAllWarningLeds();
}

void showStartupScreen() {
  Serial.println("\n=================================");
  Serial.println("  NHA KINH THONG MINH - NHOM 3  ");
  Serial.println("=================================");
  Serial.println("[SYSTEM] Dang khoi tao man hinh LCD...");
  lcdDisplay.init();
  lcdDisplay.backlight();
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("Greenhouse");
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("Nhom 3 - Ready!");
  Serial.println("[SYSTEM] Khoi tao LCD thanh cong!");
}

void connectToWiFi() {
  Serial.print("[WIFI] Dang ket noi toi WiFi: ");
  Serial.println(WIFI_SSID_CONFIG);

  WiFi.begin(WIFI_SSID_CONFIG, WIFI_PASS_CONFIG);

  lcdDisplay.clear();
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("WiFi...");

  unsigned long wifiTimeout = millis() + 15000;
  while (WiFi.status() != WL_CONNECTED && millis() < wifiTimeout) {
    delay(500);
    Serial.print(".");
    lcdDisplay.print(".");
  }
  Serial.println();

  lcdDisplay.setCursor(0, 1);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[WIFI] Ket noi WiFi thanh cong! IP: ");
    Serial.println(WiFi.localIP());
    lcdDisplay.print("WiFi OK!");
  } else {
    Serial.println("[WIFI] Ket noi WiFi THAT BAI! (Kiem tra lai SSID & Pass trong secrets.h)");
    lcdDisplay.print("WiFi FAILED");
  }
  delay(1000);
}

#if ENABLE_BLYNK
void connectToBlynk() {
  Blynk.config(BLYNK_AUTH_TOKEN);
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
  currentTemperature = dhtSensor.readTemperature();
  currentHumidity = dhtSensor.readHumidity();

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

void controlPumpBasedOnSoilMoisture() {
  if (isSoilTooDry()) {
    activateRelay(PUMP_RELAY_PIN);
    isPumpActive = true;
  } else {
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

void updateLcd() {
  // Line 1: "Tmp:31.5C  RH:61%"  (16 chars)
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("Tmp:");
  lcdDisplay.print(currentTemperature, 1);
  lcdDisplay.print("C  ");
  lcdDisplay.setCursor(10, 0);
  lcdDisplay.print("RH:");
  lcdDisplay.print((int)currentHumidity);
  lcdDisplay.print("% ");

  // Line 2: "S:55%  F:ON P:ON"  (16 chars)
  // S = Soil Moisture | F = Fan | P = Pump
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("S:");
  lcdDisplay.print(currentSoilMoisturePercent);
  lcdDisplay.print("%   "); // 3 trailing spaces de xoa chu cu (1-3 chu so)
  lcdDisplay.setCursor(7, 1);
  lcdDisplay.print("F:");
  lcdDisplay.print(isFanActive ? "ON" : "OF");
  lcdDisplay.setCursor(12, 1);
  lcdDisplay.print("P:");
  lcdDisplay.print(isPumpActive ? "ON" : "OF");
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
    Serial.println("[CANH BAO] Khong doc duoc DHT22! (Kiem tra lai day tin hieu chan D4, 3V3 va GND)");
    return;
  }

  Serial.printf("[SENSOR] Nhiet do: %.1f C | Do am: %.1f %% | Dat: %d %% | Quat: %s | Bom: %s\n", 
                currentTemperature, currentHumidity, currentSoilMoisturePercent,
                isFanActive ? "BAT" : "TAT", isPumpActive ? "BAT" : "TAT");

  controlFanBasedOnTemperature();
  controlPumpBasedOnSoilMoisture();
  updateWarningLeds();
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
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0); // Vô hiệu hóa brownout detector để tránh reset do sụt áp nguồn USB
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
}