/*
 * ═══════════════════════════════════════════════════════
 *  NEXUS IOT — ESP32 Sensor Node
 *  Reads DHT11, MQ135, LDR and POSTs data to Express server
 * ═══════════════════════════════════════════════════════
 *
 *  REQUIRED LIBRARIES (install via Arduino Library Manager):
 *  ─────────────────────────────────────────────────────────
 *  1. DHT sensor library         → by Adafruit
 *  2. Adafruit Unified Sensor    → by Adafruit (dependency)
 *  3. ArduinoJson                → by Benoit Blanchon
 *  4. WiFi          ──────────────  built-in with ESP32 board package
 *  5. HTTPClient    ──────────────  built-in with ESP32 board package
 *
 *  HOW TO INSTALL ESP32 BOARD IN ARDUINO IDE:
 *  ─────────────────────────────────────────────────────────
 *  File → Preferences → Additional Board Manager URLs:
 *  https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
 *  Then: Tools → Board → Boards Manager → search "esp32" → Install
 *
 * ═══════════════════════════════════════════════════════
 *  PIN CONNECTIONS
 * ═══════════════════════════════════════════════════════
 *
 *  DHT11 (Temperature & Humidity)
 *  ┌─────────────┬──────────────┐
 *  │ DHT11 Pin   │ ESP32 Pin    │
 *  ├─────────────┼──────────────┤
 *  │ VCC         │ 3.3V or 5V  │
 *  │ DATA        │ GPIO 4       │
 *  │ GND         │ GND          │
 *  └─────────────┴──────────────┘
 *  Note: Place a 10kΩ pull-up resistor between VCC and DATA pin.
 *
 *  MQ135 (Air Quality / AQI)
 *  ┌─────────────┬──────────────┐
 *  │ MQ135 Pin   │ ESP32 Pin    │
 *  ├─────────────┼──────────────┤
 *  │ VCC         │ 5V           │
 *  │ GND         │ GND          │
 *  │ AOUT        │ GPIO 34      │  ← Analog output
 *  │ DOUT        │ Not used     │
 *  └─────────────┴──────────────┘
 *  Note: MQ135 needs 5V. AOUT gives analog voltage (0–5V).
 *        ESP32 ADC is 3.3V max — use a voltage divider:
 *        AOUT → [10kΩ] → GPIO 34 → [20kΩ] → GND
 *
 *  LDR (Light Intensity)
 *  ┌─────────────┬──────────────┐
 *  │ LDR Circuit │ ESP32 Pin    │
 *  ├─────────────┼──────────────┤
 *  │ VCC         │ 3.3V         │
 *  │ LDR leg 1   │ 3.3V         │
 *  │ LDR leg 2   │ GPIO 35 + [10kΩ to GND]  │
 *  │ GND         │ GND          │
 *  └─────────────┴──────────────┘
 *  Wiring: 3.3V → LDR → GPIO 35 → 10kΩ → GND
 *  (Voltage divider: higher light = higher ADC reading)
 *
 * ═══════════════════════════════════════════════════════
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <DHT.h>

// ── WiFi Credentials ──────────────────────────────────
const char* WIFI_SSID     = "YOUR_WIFI_NAME";       // ← Change this
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";   // ← Change this

// ── Server URL ────────────────────────────────────────
// Replace YOUR_IP with your computer's local IP (e.g. 192.168.1.5)
// Find it: Windows → ipconfig | Mac/Linux → ifconfig
const char* SERVER_URL = "http://YOUR_IP:3000/data"; // ← Change this

// ── Pin Definitions ───────────────────────────────────
#define DHT_PIN     4     // DHT11 DATA pin
#define DHT_TYPE    DHT11 // Sensor model
#define MQ135_PIN   34    // MQ135 analog output (ADC1)
#define LDR_PIN     35    // LDR analog output   (ADC1)

// ── Timing ────────────────────────────────────────────
const unsigned long SEND_INTERVAL = 10000; // 10 seconds in milliseconds
unsigned long lastSendTime = 0;

// ── DHT Sensor Object ─────────────────────────────────
DHT dht(DHT_PIN, DHT_TYPE);

// ─────────────────────────────────────────────────────
//  SETUP — runs once on boot
// ─────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n╔══════════════════════════════╗");
  Serial.println("║    NEXUS IOT — ESP32 Node    ║");
  Serial.println("╚══════════════════════════════╝\n");

  // Start DHT sensor
  dht.begin();
  Serial.println("[DHT11]  Sensor initialized on GPIO " + String(DHT_PIN));

  // ADC pins are input by default on ESP32 — no pinMode needed for analog
  Serial.println("[MQ135]  Sensor on GPIO " + String(MQ135_PIN));
  Serial.println("[LDR]    Sensor on GPIO " + String(LDR_PIN));

  // Connect to WiFi
  connectToWiFi();
}

// ─────────────────────────────────────────────────────
//  LOOP — runs repeatedly
// ─────────────────────────────────────────────────────
void loop() {
  // Reconnect WiFi if dropped
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WiFi]   Connection lost. Reconnecting...");
    connectToWiFi();
  }

  unsigned long now = millis();

  // Send data every SEND_INTERVAL milliseconds
  if (now - lastSendTime >= SEND_INTERVAL) {
    lastSendTime = now;

    // 1. Read all sensors
    float temperature = readTemperature();
    float humidity    = readHumidity();
    int   aqi         = readAQI();
    int   light       = readLight();

    // 2. Print readings to Serial Monitor
    printReadings(temperature, humidity, aqi, light);

    // 3. Send to server (only if readings are valid)
    if (!isnan(temperature) && !isnan(humidity)) {
      sendDataToServer(temperature, humidity, aqi, light);
    } else {
      Serial.println("[ERROR]  Skipping send — invalid DHT11 reading.");
    }
  }
}

// ─────────────────────────────────────────────────────
//  WiFi CONNECTION
// ─────────────────────────────────────────────────────
void connectToWiFi() {
  Serial.print("[WiFi]   Connecting to: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WiFi]   Connected!");
    Serial.print("[WiFi]   IP Address: ");
    Serial.println(WiFi.localIP());
    Serial.print("[WiFi]   Signal (RSSI): ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm\n");
  } else {
    Serial.println("\n[WiFi]   Failed to connect. Will retry in next loop.");
  }
}

// ─────────────────────────────────────────────────────
//  SENSOR READING FUNCTIONS
// ─────────────────────────────────────────────────────

// Returns temperature in Celsius from DHT11
float readTemperature() {
  float t = dht.readTemperature();
  if (isnan(t)) {
    Serial.println("[DHT11]  Failed to read temperature!");
  }
  return t;
}

// Returns relative humidity (%) from DHT11
float readHumidity() {
  float h = dht.readHumidity();
  if (isnan(h)) {
    Serial.println("[DHT11]  Failed to read humidity!");
  }
  return h;
}

// Returns a 0–500 AQI estimate mapped from MQ135 raw ADC value
int readAQI() {
  int rawValue = analogRead(MQ135_PIN); // 0–4095 on ESP32 (12-bit ADC)

  // Map raw ADC reading to AQI scale 0–500
  // Clean air → low raw value; polluted air → high raw value
  // Adjust these bounds after calibrating your sensor in fresh air
  int aqi = map(rawValue, 0, 4095, 0, 500);
  aqi = constrain(aqi, 0, 500); // Safety clamp

  return aqi;
}

// Returns light intensity as a percentage (0–100%)
int readLight() {
  int rawValue = analogRead(LDR_PIN); // 0–4095

  // Map ADC reading to 0–100%
  // In bright light → high ADC; in dark → low ADC (voltage divider setup)
  int lightPercent = map(rawValue, 0, 4095, 0, 100);
  lightPercent = constrain(lightPercent, 0, 100);

  return lightPercent;
}

// ─────────────────────────────────────────────────────
//  SEND DATA TO SERVER
// ─────────────────────────────────────────────────────
void sendDataToServer(float temperature, float humidity, int aqi, int light) {
  HTTPClient http;

  // Build JSON payload using ArduinoJson
  StaticJsonDocument<200> doc;
  doc["temperature"] = temperature;
  doc["humidity"]    = humidity;
  doc["aqi"]         = aqi;
  doc["light"]       = light;

  String jsonPayload;
  serializeJson(doc, jsonPayload);

  Serial.println("[HTTP]   Sending POST to: " + String(SERVER_URL));
  Serial.println("[HTTP]   Payload: " + jsonPayload);

  // Begin HTTP connection
  http.begin(SERVER_URL);
  http.addHeader("Content-Type", "application/json");

  // Send the POST request
  int responseCode = http.POST(jsonPayload);

  if (responseCode > 0) {
    String response = http.getString();
    Serial.println("[HTTP]   Response Code: " + String(responseCode));
    Serial.println("[HTTP]   Response Body: " + response);
  } else {
    Serial.println("[HTTP]   Request failed. Error: " + http.errorToString(responseCode));
    Serial.println("[HTTP]   Is the server running? Is the IP correct?");
  }

  http.end(); // Free resources
  Serial.println();
}

// ─────────────────────────────────────────────────────
//  PRINT TO SERIAL MONITOR
// ─────────────────────────────────────────────────────
void printReadings(float temperature, float humidity, int aqi, int light) {
  Serial.println("──────────────────────────────");
  Serial.print("[TEMP]   ");
  Serial.print(temperature);
  Serial.println(" °C");

  Serial.print("[HUMID]  ");
  Serial.print(humidity);
  Serial.println(" %RH");

  Serial.print("[AQI]    ");
  Serial.println(aqi);

  Serial.print("[LIGHT]  ");
  Serial.print(light);
  Serial.println(" %");
  Serial.println("──────────────────────────────");
}
