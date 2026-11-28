#include "secrets.h"

#include <Arduino.h>
#include <Wire.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include <WiFi.h>
#include <WiFiClient.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>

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
const int BUZZER_PIN = 19;

const float DEFAULT_TEMPERATURE_THRESHOLD = 32.0f;
const int DEFAULT_SOIL_MOISTURE_THRESHOLD = 40;
const bool ENABLE_PUMP = true;
const unsigned long PUMP_MIN_ON_TIME = 5000;

#if ENABLE_BLYNK
const int BLYNK_VPIN_TEMPERATURE = V0;
const int BLYNK_VPIN_HUMIDITY = V1;
const int BLYNK_VPIN_SOIL_MOISTURE = V2;
const int BLYNK_VPIN_FAN_CONTROL = V3;
const int BLYNK_VPIN_PUMP_CONTROL = V4;
const int BLYNK_VPIN_BUZZER_CONTROL = V5;
const int BLYNK_VPIN_AUTO_MODE = V6;       // 1 = AUTO, 0 = MANUAL
const int BLYNK_VPIN_TEMP_THRESHOLD = V7;
const int BLYNK_VPIN_SOIL_THRESHOLD = V8;
const int BLYNK_VPIN_SYSTEM_STATUS = V9;
BlynkTimer systemTimer;
#endif

DHT dhtSensor(DHT_PIN, DHT22);
LiquidCrystal_I2C lcdDisplay(0x27, 16, 2);

#if ENABLE_AZURE
WiFiClient espClient;
PubSubClient mqttClient(espClient);
#endif

float temperatureThreshold = DEFAULT_TEMPERATURE_THRESHOLD;
int soilMoistureThreshold = DEFAULT_SOIL_MOISTURE_THRESHOLD;

float currentTemperature = 0;
float currentHumidity = 0;
int currentSoilMoisturePercent = 0;
bool hasReadSensorsOnce = false;

bool isAutoMode = true;
bool isFanActive = false;
bool isPumpActive = false;
bool isBuzzerActive = false;

unsigned long pumpStartTime = 0;
unsigned long lastBuzzerToggleTime = 0;
bool buzzerPhysicalState = false;
int lcdRefreshCounter = 0;

unsigned long lastBlynkAlertTime = 0;
const unsigned long BLYNK_ALERT_COOLDOWN = 300000;
bool wasInAlertState = false;

unsigned long lastCycleTime = 0;
const unsigned long CYCLE_INTERVAL = 2500;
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
  pinMode(BUZZER_PIN, OUTPUT);

  deactivateRelay(FAN_RELAY_PIN);
  deactivateRelay(PUMP_RELAY_PIN);
  turnOffAllWarningLeds();
  digitalWrite(BUZZER_PIN, LOW);
}

void showStartupScreen() {
  Serial.println("\n=================================");
  Serial.println("  NHA KINH THONG MINH - NHOM 3  ");
  Serial.println("=================================");
  Serial.println("[SYSTEM] Dang khoi tao man hinh LCD...");
  Wire.begin(21, 22);
  Wire.setClock(50000);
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
    Serial.println("[WIFI] Ket noi WiFi THAT BAI!");
    lcdDisplay.print("WiFi Failed!    ");
  }
  delay(1000);
}

#if ENABLE_BLYNK
void connectToBlynk() {
  Blynk.config(BLYNK_AUTH_TOKEN);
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

  if (!isnan(temp) && temp >= -10.0 && temp <= 80.0) {
    currentTemperature = temp;
  }
  if (!isnan(hum) && hum >= 0.0 && hum <= 100.0) {
    currentHumidity = hum;
  }

  int rawAnalogValue = analogRead(SOIL_MOISTURE_PIN);
  // Dao nguoc cho FC-28: 4095 = 0%, ~1500 = 100%
  currentSoilMoisturePercent = map(rawAnalogValue, 4095, 1500, 0, 100);
  currentSoilMoisturePercent = constrain(currentSoilMoisturePercent, 0, 100);
  hasReadSensorsOnce = true;
}

bool isSensorDataValid() {
  if (isnan(currentTemperature) || isnan(currentHumidity)) return false;
  if (currentTemperature < -10 || currentTemperature > 80) return false;
  if (currentHumidity < 0 || currentHumidity > 100) return false;
  return true;
}

bool isTemperatureTooHigh() {
  return currentTemperature > temperatureThreshold;
}

bool isSoilTooDry() {
  return currentSoilMoisturePercent < soilMoistureThreshold;
}

int getSoilPumpOffThreshold() {
  return min(soilMoistureThreshold + 15, 95);
}

void setFanState(bool active) {
  if (active) {
    activateRelay(FAN_RELAY_PIN);
    isFanActive = true;
  } else {
    deactivateRelay(FAN_RELAY_PIN);
    isFanActive = false;
  }
}

void setPumpState(bool active) {
  if (!ENABLE_PUMP) {
    deactivateRelay(PUMP_RELAY_PIN);
    isPumpActive = false;
    return;
  }

  if (active) {
    if (!isPumpActive) {
      pumpStartTime = millis();
    }
    activateRelay(PUMP_RELAY_PIN);
    isPumpActive = true;
  } else {
    deactivateRelay(PUMP_RELAY_PIN);
    isPumpActive = false;
  }
}

void setBuzzerState(bool active) {
  if (active == isBuzzerActive) {
    return;
  }

  isBuzzerActive = active;
  if (active) {
    buzzerPhysicalState = true;
    lastBuzzerToggleTime = millis();
    digitalWrite(BUZZER_PIN, HIGH);
  } else {
    buzzerPhysicalState = false;
    digitalWrite(BUZZER_PIN, LOW);
  }
}

void controlFanBasedOnTemperature() {
  setFanState(isTemperatureTooHigh());
}

void controlPumpBasedOnSoilMoisture() {
  if (!ENABLE_PUMP) {
    setPumpState(false);
    return;
  }
  if (!isPumpActive && isSoilTooDry()) {
    setPumpState(true);
  } else if (isPumpActive &&
             currentSoilMoisturePercent >= getSoilPumpOffThreshold() &&
             millis() - pumpStartTime >= PUMP_MIN_ON_TIME) {
    setPumpState(false);
  }
}

void controlBuzzerAuto() {
  setBuzzerState(isTemperatureTooHigh() || isSoilTooDry());
}

void applyAutoControl() {
  controlFanBasedOnTemperature();
  controlPumpBasedOnSoilMoisture();
  controlBuzzerAuto();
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

// Coi keu ngat quang 300ms/700ms de tranh sut ap LCD
void updateBuzzer() {
  if (!isBuzzerActive) {
    if (buzzerPhysicalState) {
      digitalWrite(BUZZER_PIN, LOW);
      buzzerPhysicalState = false;
    }
    return;
  }

  unsigned long now = millis();
  unsigned long interval = buzzerPhysicalState ? 300 : 700;
  if (now - lastBuzzerToggleTime >= interval) {
    lastBuzzerToggleTime = now;
    buzzerPhysicalState = !buzzerPhysicalState;
    digitalWrite(BUZZER_PIN, buzzerPhysicalState ? HIGH : LOW);
  }
}

void recoverLcdIfNeeded() {
  Wire.beginTransmission(0x27);
  byte error = Wire.endTransmission();

  if (error != 0 || ++lcdRefreshCounter >= 10) {
    lcdRefreshCounter = 0;
    lcdDisplay.init();
    lcdDisplay.backlight();
  }
}

void updateLcd() {
  char line1[17];
  char line2[17];

  snprintf(line1, sizeof(line1), "T:%4.1fC H:%3d%%%c%c",
           currentTemperature,
           (int)currentHumidity,
           isBuzzerActive ? '!' : ' ',
           isAutoMode ? 'A' : 'M');

  snprintf(line2, sizeof(line2), "S:%3d%% F:%s P:%s",
           currentSoilMoisturePercent,
           isFanActive ? "ON" : "OF",
           isPumpActive ? "ON" : "OF");

  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print(line1);
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print(line2);
}

String getSystemStatusText() {
  if (!isAutoMode) {
    return "THU CONG | Dieu khien tu xa";
  }
  if (isTemperatureTooHigh() && isSoilTooDry()) {
    return "TU DONG | Nhiet cao & Dat kho";
  }
  if (isTemperatureTooHigh()) {
    return "TU DONG | Nhiet do vuot nguong";
  }
  if (isSoilTooDry()) {
    return "TU DONG | Dat kho - Dang tuoi";
  }
  return "TU DONG | Moi truong on dinh";
}

void sendSensorDataToCloud() {
#if ENABLE_BLYNK
  if (Blynk.connected()) {
    Blynk.virtualWrite(BLYNK_VPIN_TEMPERATURE, currentTemperature);
    Blynk.virtualWrite(BLYNK_VPIN_HUMIDITY, currentHumidity);
    Blynk.virtualWrite(BLYNK_VPIN_SOIL_MOISTURE, currentSoilMoisturePercent);
    Blynk.virtualWrite(BLYNK_VPIN_FAN_CONTROL, isFanActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_PUMP_CONTROL, isPumpActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_BUZZER_CONTROL, isBuzzerActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, isAutoMode ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_SYSTEM_STATUS, getSystemStatusText());

    bool inAlert = isAutoMode && (isTemperatureTooHigh() || isSoilTooDry());
    unsigned long now = millis();
    if (inAlert && (!wasInAlertState || now - lastBlynkAlertTime >= BLYNK_ALERT_COOLDOWN)) {
      String alertMsg = "Nhiet: " + String(currentTemperature, 1) + "C | Dat: " + String(currentSoilMoisturePercent) + "%";
      Blynk.logEvent("greenhouse_alert", alertMsg);
      lastBlynkAlertTime = now;
    }
    wasInAlertState = inAlert;
  }
#endif

#if ENABLE_AZURE
  if (mqttClient.connected()) {
    String payload = "{";
    payload += "\"temperature\":" + String(currentTemperature, 1) + ",";
    payload += "\"humidity\":" + String(currentHumidity, 1) + ",";
    payload += "\"soilMoisture\":" + String(currentSoilMoisturePercent) + ",";
    payload += "\"fanStatus\":" + String(isFanActive ? 1 : 0) + ",";
    payload += "\"pumpStatus\":" + String(isPumpActive ? 1 : 0) + ",";
    payload += "\"buzzerStatus\":" + String(isBuzzerActive ? 1 : 0) + ",";
    payload += "\"autoMode\":" + String(isAutoMode ? 1 : 0);
    payload += "}";

    String topic = "devices/" + String(MQTT_DEVICE_ID) + "/messages/events/";
    mqttClient.publish(topic.c_str(), payload.c_str());
  }
#endif
}

void executeSystemCycle() {
  readAllSensors();

  if (!isSensorDataValid()) {
    Serial.println("[CANH BAO] Khong doc duoc DHT22!");
  }

  if (isAutoMode) {
    applyAutoControl();
  }

  Serial.printf("[%s] Nhiet: %.1f C | KK: %.1f %% | Dat: %d %% | Quat: %s | Bom: %s | Coi: %s\r\n",
                isAutoMode ? "AUTO" : "MANUAL",
                currentTemperature, currentHumidity, currentSoilMoisturePercent,
                isFanActive ? "BAT" : "TAT",
                isPumpActive ? "BAT" : "TAT",
                isBuzzerActive ? "BAT" : "TAT");

  updateWarningLeds();
  updateBuzzer();
  recoverLcdIfNeeded();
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

#if ENABLE_BLYNK
void enterManualModeFromRemote() {
  if (isAutoMode) {
    isAutoMode = false;
    Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, 0);
    Serial.println("[BLYNK] Chuyen sang che do THU CONG");
  }
}

void handleRemoteActuatorCommand(const char* deviceName, bool turnOn, void (*applyFn)(bool)) {
  enterManualModeFromRemote();
  applyFn(turnOn);
  Serial.printf("[BLYNK] %s tu xa: %s\r\n", deviceName, turnOn ? "BAT" : "TAT");
  updateLcd();
  Blynk.virtualWrite(BLYNK_VPIN_SYSTEM_STATUS, getSystemStatusText());
}

void refreshSystemAfterThresholdChange() {
  if (isAutoMode && hasReadSensorsOnce) {
    applyAutoControl();
    updateWarningLeds();
    updateLcd();
    sendSensorDataToCloud();
  }
}

BLYNK_CONNECTED() {
  Serial.println("[BLYNK] Da ket noi Blynk Cloud!");
  Blynk.syncVirtual(BLYNK_VPIN_TEMP_THRESHOLD, BLYNK_VPIN_SOIL_THRESHOLD);
  Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, isAutoMode ? 1 : 0);
  sendSensorDataToCloud();
}

BLYNK_WRITE(V3) {
  handleRemoteActuatorCommand("Quat", param.asInt() == 1, setFanState);
}

BLYNK_WRITE(V4) {
  handleRemoteActuatorCommand("May bom", param.asInt() == 1, setPumpState);
}

BLYNK_WRITE(V5) {
  handleRemoteActuatorCommand("Coi", param.asInt() == 1, setBuzzerState);
}

BLYNK_WRITE(V6) {
  isAutoMode = (param.asInt() == 1);
  Serial.printf("[BLYNK] Che do: %s\r\n", isAutoMode ? "AUTO" : "MANUAL");
  if (isAutoMode && hasReadSensorsOnce) {
    applyAutoControl();
    updateWarningLeds();
  }
  updateLcd();
  sendSensorDataToCloud();
}

BLYNK_WRITE(V7) {
  float newThreshold = param.asFloat();
  if (newThreshold >= 15.0f && newThreshold <= 60.0f) {
    temperatureThreshold = newThreshold;
    Serial.printf("[BLYNK] Nguong nhiet moi: %.1f C\r\n", temperatureThreshold);
    refreshSystemAfterThresholdChange();
  } else {
    Blynk.virtualWrite(BLYNK_VPIN_TEMP_THRESHOLD, temperatureThreshold);
  }
}

BLYNK_WRITE(V8) {
  int newThreshold = param.asInt();
  if (newThreshold >= 5 && newThreshold <= 95) {
    soilMoistureThreshold = newThreshold;
    Serial.printf("[BLYNK] Nguong am dat moi: %d %%\r\n", soilMoistureThreshold);
    refreshSystemAfterThresholdChange();
  } else {
    Blynk.virtualWrite(BLYNK_VPIN_SOIL_THRESHOLD, soilMoistureThreshold);
  }
}
#endif

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n[ESP32] He thong nha kinh khoi dong...");

  initializeOutputPins();

  dhtSensor.begin();
  showStartupScreen();
  delay(2000);

  connectToWiFi();
  readAllSensors();

#if ENABLE_BLYNK
  connectToBlynk();
  systemTimer.setInterval(CYCLE_INTERVAL, executeSystemCycle);
  systemTimer.setInterval(RECONNECT_INTERVAL, checkReconnects);
#endif

#if ENABLE_AZURE
  connectToMQTT();
#endif

  lcdDisplay.clear();
  Serial.println("[ESP32] Setup hoan tat!");
}

void loop() {
#if ENABLE_BLYNK
  if (Blynk.connected()) {
    Blynk.run();
  }
  systemTimer.run();
#else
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

  updateBuzzer();
}
