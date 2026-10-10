#include "secrets.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>

const char WIFI_SSID_CONFIG[] = WIFI_SSID;
const char WIFI_PASS_CONFIG[] = WIFI_PASS;

const int DHT_PIN = 4;
const int SOIL_MOISTURE_PIN = 34;
const int FAN_RELAY_PIN = 26;
const int PUMP_RELAY_PIN = 27;
const int LED_RED_PIN = 14;
const int LED_YELLOW_PIN = 12;
const int LED_GREEN_PIN = 13;

const float TEMPERATURE_THRESHOLD = 32.0;
const int SOIL_MOISTURE_THRESHOLD = 40;

const int BLYNK_VPIN_TEMPERATURE = V0;
const int BLYNK_VPIN_HUMIDITY = V1;
const int BLYNK_VPIN_SOIL_MOISTURE = V2;
const int BLYNK_VPIN_FAN_STATUS = V3;
const int BLYNK_VPIN_PUMP_STATUS = V4;

DHT dhtSensor(DHT_PIN, DHT22);
LiquidCrystal_I2C lcdDisplay(0x27, 16, 2);
BlynkTimer systemTimer;

float currentTemperature = 0;
float currentHumidity = 0;
int currentSoilMoisturePercent = 0;

bool isFanActive = false;
bool isPumpActive = false;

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
  lcdDisplay.init();
  lcdDisplay.backlight();
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("Greenhouse");
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("Nhom 3 - Ready!");
}

void connectToWiFi() {
  WiFi.begin(WIFI_SSID_CONFIG, WIFI_PASS_CONFIG);

  lcdDisplay.clear();
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("WiFi...");

  unsigned long wifiTimeout = millis() + 15000;
  while (WiFi.status() != WL_CONNECTED && millis() < wifiTimeout) {
    delay(500);
    lcdDisplay.print(".");
  }

  lcdDisplay.setCursor(0, 1);
  if (WiFi.status() == WL_CONNECTED) {
    lcdDisplay.print("WiFi OK!");
  } else {
    lcdDisplay.print("WiFi FAILED");
  }
  delay(1000);
}

void connectToBlynk() {
  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect(5000);
}

void attemptBlynkReconnect() {
  if (WiFi.status() == WL_CONNECTED && !Blynk.connected()) {
    Blynk.connect(3000);
  }
}

void readAllSensors() {
  currentTemperature = dhtSensor.readTemperature();
  currentHumidity = dhtSensor.readHumidity();

  int rawAnalogValue = analogRead(SOIL_MOISTURE_PIN);
  currentSoilMoisturePercent = map(rawAnalogValue, 0, 4095, 0, 100);
}

bool isSensorDataValid() {
  return !isnan(currentTemperature) && !isnan(currentHumidity);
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
  } else {
    deactivateRelay(FAN_RELAY_PIN);
    isFanActive = false;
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

void updateLcdSensorReadings() {
  lcdDisplay.setCursor(0, 0);
  lcdDisplay.print("T:");
  lcdDisplay.print(currentTemperature, 1);
  lcdDisplay.print((char)223);
  lcdDisplay.print("C ");

  lcdDisplay.setCursor(9, 0);
  lcdDisplay.print("H:");
  lcdDisplay.print(currentHumidity, 0);
  lcdDisplay.print("% ");
}

void updateLcdActuatorStatus() {
  lcdDisplay.setCursor(0, 1);
  lcdDisplay.print("S:");
  lcdDisplay.print(currentSoilMoisturePercent);
  lcdDisplay.print("% ");

  lcdDisplay.setCursor(7, 1);
  if (isFanActive) {
    lcdDisplay.print("F:ON ");
  } else {
    lcdDisplay.print("F:OFF");
  }

  lcdDisplay.setCursor(13, 1);
  if (isPumpActive) {
    lcdDisplay.print("P:Y");
  } else {
    lcdDisplay.print("P:N");
  }
}

void sendSensorDataToBlynk() {
  if (!Blynk.connected()) {
    return;
  }
  Blynk.virtualWrite(BLYNK_VPIN_TEMPERATURE, currentTemperature);
  Blynk.virtualWrite(BLYNK_VPIN_HUMIDITY, currentHumidity);
  Blynk.virtualWrite(BLYNK_VPIN_SOIL_MOISTURE, currentSoilMoisturePercent);
  Blynk.virtualWrite(BLYNK_VPIN_FAN_STATUS, isFanActive ? 1 : 0);
  Blynk.virtualWrite(BLYNK_VPIN_PUMP_STATUS, isPumpActive ? 1 : 0);
}

void executeSystemCycle() {
  readAllSensors();

  if (!isSensorDataValid()) {
    return;
  }

  controlFanBasedOnTemperature();
  controlPumpBasedOnSoilMoisture();
  updateWarningLeds();
  updateLcdSensorReadings();
  updateLcdActuatorStatus();
  sendSensorDataToBlynk();
}

void setup() {
  Serial.begin(115200);

  initializeOutputPins();
  dhtSensor.begin();
  showStartupScreen();
  delay(2000);

  connectToWiFi();
  connectToBlynk();

  lcdDisplay.clear();

  systemTimer.setInterval(2000L, executeSystemCycle);
  systemTimer.setInterval(30000L, attemptBlynkReconnect);
}

void loop() {
  if (Blynk.connected()) {
    Blynk.run();
  }
  systemTimer.run();
}