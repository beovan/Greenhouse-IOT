#include "secrets.h"

#include <Arduino.h>
#include <Wire.h>
#include <cstring>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include <WiFi.h>
#include <WiFiClient.h>
#ifndef ENABLE_TELEGRAM
#define ENABLE_TELEGRAM true
#endif
#ifndef TELEGRAM_BOT_TOKEN
#define TELEGRAM_BOT_TOKEN ""
#endif
#ifndef TELEGRAM_CHAT_ID
#define TELEGRAM_CHAT_ID ""
#endif
#if ENABLE_TELEGRAM
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#endif
#include <DHT.h>
#include <LiquidCrystal_I2C.h>
#include <time.h>

#if ENABLE_BLYNK
#include <BlynkSimpleEsp32.h>
#endif

#if ENABLE_AZURE
#include <PubSubClient.h>
#endif

// Physical ESP32 credentials; Wokwi-GUEST is tried as a runtime fallback below.
const char WIFI_SSID_CONFIG[] = WIFI_SSID;
const char WIFI_PASS_CONFIG[] = WIFI_PASS;

const int DHT_PIN = 4;
// Wokwi custom chip is the default soil sensor. Set this to false to use
// the original potentiometer on GPIO 34 instead (kept in diagram.json).
const bool USE_CUSTOM_SOIL_SENSOR = true;
const int CUSTOM_SOIL_MOISTURE_PIN = 35;
const int POT_SOIL_MOISTURE_PIN = 34;
const int SOIL_MOISTURE_PIN = USE_CUSTOM_SOIL_SENSOR
                                  ? CUSTOM_SOIL_MOISTURE_PIN
                                  : POT_SOIL_MOISTURE_PIN;
const int FAN_RELAY_PIN = 26;
const int PUMP_RELAY_PIN = 27;
const int LED_RED_PIN = 14;
const int LED_YELLOW_PIN = 12;
const int LED_GREEN_PIN = 13;
const int BUZZER_PIN = 19;

// Defaults are used until Blynk sends the saved V7/V8 threshold values.
float temperatureThreshold = 32.0;
int soilMoistureThreshold = 40;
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
const unsigned long BLYNK_SETPOINT_SYNC_INTERVAL = 10000;
BlynkTimer systemTimer;
#endif

DHT dhtSensor(DHT_PIN, DHT22);
LiquidCrystal_I2C lcdDisplay(0x27, 16, 2);

#if ENABLE_AZURE
WiFiClient espClient;
PubSubClient mqttClient(espClient);
#endif

float currentTemperature = 0;
float currentHumidity = 0;
int currentSoilMoisturePercent = 0;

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

#if ENABLE_TELEGRAM
WiFiClientSecure telegramClient;
UniversalTelegramBot telegramBot(TELEGRAM_BOT_TOKEN, telegramClient);
bool telegramReady = false;
unsigned long lastTelegramPollTime = 0;
// Poll less often to avoid repeated HTTPS/TLS handshakes when Telegram is unreachable.
const unsigned long TELEGRAM_POLL_INTERVAL = 15000;
unsigned long lastTelegramFailureLogTime = 0;
const unsigned long TELEGRAM_FAILURE_LOG_INTERVAL = 30000;
unsigned long lastTelegramInitAttemptTime = 0;
const unsigned long TELEGRAM_INIT_RETRY_INTERVAL = 60000;
unsigned long lastTelegramAlertTime = 0;
const unsigned long TELEGRAM_ALERT_COOLDOWN = 300000;
bool wasInTelegramAlertState = false;
#endif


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

bool tryWiFiNetwork(const char* ssid, const char* password, unsigned long timeoutMs) {
  if (!ssid || !ssid[0]) return false;
  Serial.printf("[WIFI] Thu ket noi: %s\r\n", ssid);
  WiFi.disconnect(false, true);
  delay(200);
  WiFi.begin(ssid, password ? password : "");
  const unsigned long startedAt = millis();
  unsigned long lastDotAt = startedAt;
  while (WiFi.status() != WL_CONNECTED && millis() - startedAt < timeoutMs) {
    delay(100);
    if (millis() - lastDotAt >= 1000) {
      Serial.print(".");
      lastDotAt = millis();
    }
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WIFI] Da ket noi %s. IP: %s\r\n", ssid, WiFi.localIP().toString().c_str());
    return true;
  }
  Serial.printf("[WIFI] Khong ket noi duoc %s.\r\n", ssid);
  return false;
}

void connectToWiFi() {
  WiFi.mode(WIFI_STA);
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("Connecting WiFi ");
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("Please wait...  ");

  // The same firmware works in both environments: use the configured network,
  // then fall back to Wokwi's virtual access point if the first one is absent.
  bool connected = tryWiFiNetwork(WIFI_SSID_CONFIG, WIFI_PASS_CONFIG, 8000);
  if (!connected && strcmp(WIFI_SSID_CONFIG, "Wokwi-GUEST") != 0) {
    connected = tryWiFiNetwork("Wokwi-GUEST", "", 8000);
  }

  lcdDisplay.setCursor(0, 1);
  if (connected) {
    lcdDisplay.print("WiFi Connected! ");
  } else {
    Serial.println("[WIFI] Khong ket noi duoc WiFi nao; Blynk/Telegram se cho den khi co mang.");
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
  if (USE_CUSTOM_SOIL_SENSOR) {
    // Wokwi chip: its 0-3.3V output reads approximately 0-2702 on this ADC setup.
    currentSoilMoisturePercent = map(rawAnalogValue, 0, 2702, 0, 100);
  } else {
    // Original FC-28/potentiometer setup: higher ADC means drier soil.
    currentSoilMoisturePercent = map(rawAnalogValue, 4095, 1500, 0, 100);
  }
  currentSoilMoisturePercent = constrain(currentSoilMoisturePercent, 0, 100);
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
             currentSoilMoisturePercent >= min(soilMoistureThreshold + 15, 100) &&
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

#if ENABLE_TELEGRAM
bool isTelegramConfigured() {
  return TELEGRAM_BOT_TOKEN[0] != '\0' && TELEGRAM_CHAT_ID[0] != '\0' &&
         String(TELEGRAM_BOT_TOKEN).indexOf("Dien_Token_") != 0 &&
         String(TELEGRAM_CHAT_ID).indexOf("Dien_Chat_") != 0;
}

bool sendTelegramMessage(const String& message) {
  if (!isTelegramConfigured() || WiFi.status() != WL_CONNECTED) return false;
  bool sent = telegramBot.sendMessage(TELEGRAM_CHAT_ID, message, "");
  if (sent) {
    Serial.println("[TELEGRAM] Gui tin nhan thanh cong");
  } else if (millis() - lastTelegramFailureLogTime >= TELEGRAM_FAILURE_LOG_INTERVAL) {
    Serial.println("[TELEGRAM] Gui that bai; se thu lai sau");
    lastTelegramFailureLogTime = millis();
  }
  return sent;
}

String getTelegramStatusMessage() {
  String message = "NHA KINH THONG MINH - NHOM 3\n";
  message += "Nhiet do: " + String(currentTemperature, 1) + " C (nguong " + String(temperatureThreshold, 1) + " C)\n";
  message += "Do am khong khi: " + String(currentHumidity, 1) + "%\n";
  message += "Do am dat: " + String(currentSoilMoisturePercent) + "% (bat bom duoi " + String(soilMoistureThreshold) + "%)\n";
  message += "Quat: " + String(isFanActive ? "BAT" : "TAT") +
             " | Bom: " + String(isPumpActive ? "BAT" : "TAT") +
             " | Coi: " + String(isBuzzerActive ? "BAT" : "TAT") + "\n";
  message += "Che do: " + String(isAutoMode ? "TU DONG" : "THU CONG");
  return message;
}

void setManualActuatorFromTelegram(const char* name, bool turnOn, void (*applyFn)(bool)) {
  isAutoMode = false;
  applyFn(turnOn);
  Serial.printf("[TELEGRAM] %s: %s\r\n", name, turnOn ? "BAT" : "TAT");
#if ENABLE_BLYNK
  if (Blynk.connected()) {
    Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, 0);
    Blynk.virtualWrite(BLYNK_VPIN_FAN_CONTROL, isFanActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_PUMP_CONTROL, isPumpActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_BUZZER_CONTROL, isBuzzerActive ? 1 : 0);
    Blynk.virtualWrite(BLYNK_VPIN_SYSTEM_STATUS, getSystemStatusText());
  }
#endif
  updateLcd();
  sendTelegramMessage(String(name) + (turnOn ? " da BAT." : " da TAT.") + "\n" + getTelegramStatusMessage());
}

void handleTelegramCommand(const telegramMessage& message) {
  // Only accept commands from the chat configured by the device owner.
  if (message.chat_id != String(TELEGRAM_CHAT_ID)) {
    Serial.println("[TELEGRAM] Tu choi lenh tu chat ID khong duoc phep.");
    return;
  }

  String command = message.text;
  command.trim();
  int mentionPosition = command.indexOf('@');
  if (mentionPosition >= 0) command = command.substring(0, mentionPosition);
  command.toLowerCase();

  int separator = command.indexOf(' ');
  String commandName = separator >= 0 ? command.substring(0, separator) : command;
  String argument = separator >= 0 ? command.substring(separator + 1) : "";
  argument.trim();

  if (commandName == "/start" || commandName == "/help") {
    sendTelegramMessage("Lenh dieu khien:\n/status - xem trang thai\n/fan_on, /fan_off\n/pump_on, /pump_off\n/buzzer_on, /buzzer_off\n/auto, /manual\n/temp 32.5 - dat nguong nhiet 15-60 C\n/soil 40 - dat nguong do am dat 5-95%");
  } else if (commandName == "/status") {
    sendTelegramMessage(getTelegramStatusMessage());
  } else if (commandName == "/temp") {
    float value = argument.toFloat();
    if (argument.length() == 0 || value < 15.0 || value > 60.0) {
      sendTelegramMessage("Cu phap: /temp 32.5 (nhan 15-60 C).");
      return;
    }
    temperatureThreshold = value;
    if (isAutoMode) applyAutoControl();
#if ENABLE_BLYNK
    if (Blynk.connected()) Blynk.virtualWrite(BLYNK_VPIN_TEMP_THRESHOLD, temperatureThreshold);
#endif
    updateLcd();
    sendTelegramMessage("Da dat nguong nhiet do " + String(temperatureThreshold, 1) + " C.\n" + getTelegramStatusMessage());
  } else if (commandName == "/soil") {
    int value = argument.toInt();
    if (argument.length() == 0 || value < 5 || value > 95) {
      sendTelegramMessage("Cu phap: /soil 40 (nhan 5-95%). Day la do am dat.");
      return;
    }
    soilMoistureThreshold = value;
    if (isAutoMode) applyAutoControl();
#if ENABLE_BLYNK
    if (Blynk.connected()) Blynk.virtualWrite(BLYNK_VPIN_SOIL_THRESHOLD, soilMoistureThreshold);
#endif
    updateLcd();
    sendTelegramMessage("Da dat nguong do am dat " + String(soilMoistureThreshold) + "%.\n" + getTelegramStatusMessage());
  } else if (commandName == "/fan_on") {
    setManualActuatorFromTelegram("Quat", true, setFanState);
  } else if (commandName == "/fan_off") {
    setManualActuatorFromTelegram("Quat", false, setFanState);
  } else if (commandName == "/pump_on") {
    setManualActuatorFromTelegram("May bom", true, setPumpState);
  } else if (commandName == "/pump_off") {
    setManualActuatorFromTelegram("May bom", false, setPumpState);
  } else if (commandName == "/buzzer_on") {
    setManualActuatorFromTelegram("Coi", true, setBuzzerState);
  } else if (commandName == "/buzzer_off") {
    setManualActuatorFromTelegram("Coi", false, setBuzzerState);
  } else if (commandName == "/manual") {
    isAutoMode = false;
#if ENABLE_BLYNK
    if (Blynk.connected()) Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, 0);
#endif
    updateLcd();
    sendTelegramMessage("Da chuyen sang che do THU CONG.\n" + getTelegramStatusMessage());
  } else if (commandName == "/auto") {
    isAutoMode = true;
    applyAutoControl();
    updateWarningLeds();
#if ENABLE_BLYNK
    if (Blynk.connected()) Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, 1);
#endif
    updateLcd();
    sendTelegramMessage("Da chuyen sang che do TU DONG.\n" + getTelegramStatusMessage());
  } else {
    sendTelegramMessage("Lenh khong hop le. Gui /help de xem danh sach lenh.");
  }
}

void pollTelegramCommands() {
  if (!telegramReady || !isTelegramConfigured() || WiFi.status() != WL_CONNECTED) return;
  unsigned long now = millis();
  if (now - lastTelegramPollTime < TELEGRAM_POLL_INTERVAL) return;
  lastTelegramPollTime = now;

  int messageCount = telegramBot.getUpdates(telegramBot.last_message_received + 1);
  while (messageCount > 0) {
    for (int i = 0; i < messageCount; i++) handleTelegramCommand(telegramBot.messages[i]);
    messageCount = telegramBot.getUpdates(telegramBot.last_message_received + 1);
  }
}

void processTelegramAlerts() {
  if (!telegramReady || !isTelegramConfigured() || WiFi.status() != WL_CONNECTED) return;
  bool inAlert = isTemperatureTooHigh() || isSoilTooDry();
  unsigned long now = millis();
  if (inAlert && (!wasInTelegramAlertState || now - lastTelegramAlertTime >= TELEGRAM_ALERT_COOLDOWN)) {
    sendTelegramMessage("CANH BAO NHA KINH\n" + getTelegramStatusMessage());
    lastTelegramAlertTime = now;
  } else if (!inAlert && wasInTelegramAlertState) {
    sendTelegramMessage("Moi truong da tro ve trong nguong.\n" + getTelegramStatusMessage());
  }
  wasInTelegramAlertState = inAlert;
}

void initializeTelegram() {
  lastTelegramInitAttemptTime = millis();
  telegramReady = false;
  if (!isTelegramConfigured()) {
    Serial.println("[TELEGRAM] Bo qua: chua cau hinh bot token/chat ID trong secrets.h.");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[TELEGRAM] Bo qua: WiFi chua ket noi Internet.");
    return;
  }
  Serial.println("[TELEGRAM] Dang khoi tao HTTPS toi api.telegram.org:443...");
  // Wokwi supports UDP/NTP, but a server can occasionally be slow to answer.
  // Multiple servers let SNTP fall back without weakening TLS verification.
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.nist.gov");
  time_t currentTime = time(nullptr);
  unsigned long timeSyncStarted = millis();
  while (currentTime < 1700000000 && millis() - timeSyncStarted < 10000) {
    delay(250);
    currentTime = time(nullptr);
  }
  if (currentTime < 1700000000) {
    Serial.println("[TELEGRAM] LOI: khong dong bo duoc gio; khong the xac thuc HTTPS an toan.");
    return;
  }
  Serial.println("[TELEGRAM] Dong bo gio thanh cong; dang bat xac thuc chung chi HTTPS...");
  telegramClient.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  telegramClient.setTimeout(5000);
  telegramBot.longPoll = 0;

  Serial.println("[TELEGRAM] Dang xac thuc bot voi Telegram Bot API...");
  if (!telegramBot.getMe()) {
    Serial.println("[TELEGRAM] LOI xac thuc bot. Kiem tra token trong secrets.h va ket noi Internet.");
    return;
  }
  telegramReady = true;
  Serial.printf("[TELEGRAM] Ket noi thanh cong voi bot @%s.\r\n", telegramBot.userName.c_str());

  // Discard queued old updates so an old actuator command is never replayed after reboot.
  telegramBot.getUpdates(0);
  lastTelegramPollTime = millis();
  Serial.println("[TELEGRAM] Dang gui tin nhan khoi dong toi chat ID da cau hinh...");
  if (sendTelegramMessage("Bot nha kinh da ket noi. Gui /help de xem lenh.")) {
    Serial.println("[TELEGRAM] San sang nhan lenh /help, /status, /fan_on, /pump_on...");
  } else {
    Serial.println("[TELEGRAM] Bot da xac thuc nhung chua gui duoc tin. Kiem tra chat ID va nhan Start voi bot.");
  }
}
#endif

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
#if ENABLE_TELEGRAM
  processTelegramAlerts();
#endif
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

BLYNK_CONNECTED() {
  Serial.println("[BLYNK] Da ket noi Blynk Cloud!");
  // Pull the last values saved in the cloud; configure V7/V8 to sync on connect.
  Blynk.syncVirtual(BLYNK_VPIN_TEMP_THRESHOLD, BLYNK_VPIN_SOIL_THRESHOLD);
  Blynk.virtualWrite(BLYNK_VPIN_AUTO_MODE, isAutoMode ? 1 : 0);
  sendSensorDataToCloud();
}

void syncThresholdsFromCloud() {
  if (Blynk.connected()) {
    // Also pull external API changes (for example, from the Python dashboard).
    Blynk.syncVirtual(BLYNK_VPIN_TEMP_THRESHOLD, BLYNK_VPIN_SOIL_THRESHOLD);
  }
}

BLYNK_WRITE(V7) {
  float value = param.asFloat();
  if (value >= 15.0 && value <= 60.0) {
    temperatureThreshold = value;
    Serial.printf("[BLYNK] Nguong nhiet do: %.1f C\r\n", temperatureThreshold);
    if (isAutoMode) applyAutoControl();
  }
}

BLYNK_WRITE(V8) {
  int value = param.asInt();
  if (value >= 5 && value <= 95) {
    soilMoistureThreshold = value;
    Serial.printf("[BLYNK] Nguong do am dat: %d %% (tat bom khi dat dat nguong +15%%)\r\n",
                  soilMoistureThreshold);
    if (isAutoMode) applyAutoControl();
  }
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
  if (isAutoMode) {
    applyAutoControl();
    updateWarningLeds();
  }
  updateLcd();
  sendSensorDataToCloud();
}
#endif

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n[ESP32] He thong nha kinh khoi dong...");

  initializeOutputPins();

  analogReadResolution(12);
  analogSetPinAttenuation(SOIL_MOISTURE_PIN, ADC_11db);
  pinMode(SOIL_MOISTURE_PIN, INPUT);

  dhtSensor.begin();
  showStartupScreen();
  delay(2000);

  connectToWiFi();
  readAllSensors();

#if ENABLE_TELEGRAM
  initializeTelegram();
#endif

#if ENABLE_BLYNK
  connectToBlynk();
  systemTimer.setInterval(CYCLE_INTERVAL, executeSystemCycle);
  systemTimer.setInterval(RECONNECT_INTERVAL, checkReconnects);
  systemTimer.setInterval(BLYNK_SETPOINT_SYNC_INTERVAL, syncThresholdsFromCloud);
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

#if ENABLE_TELEGRAM
  if (!telegramReady && isTelegramConfigured() && WiFi.status() == WL_CONNECTED &&
      millis() - lastTelegramInitAttemptTime >= TELEGRAM_INIT_RETRY_INTERVAL) {
    Serial.println("[TELEGRAM] Thu khoi tao lai sau loi ket noi truoc do...");
    initializeTelegram();
  }
  pollTelegramCommands();
#endif

#if ENABLE_AZURE
  if (mqttClient.connected()) {
    mqttClient.loop();
  }
#endif

  updateBuzzer();
}
