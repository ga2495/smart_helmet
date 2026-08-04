#define BLYNK_PRINT Serial

#include <Wire.h>
#include <MPU6050.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <BlynkSimpleEsp32.h>
#include <TinyGPSPlus.h>
#include <HardwareSerial.h>

// All credentials and private config live in secrets.h (git-ignored).
// Copy secrets_example.h -> secrets.h and fill in your own values before building.
#include "secrets.h"

MPU6050 mpu;

// ---------------- GPS (NEO-6M) ----------------
// NEO-6M connected on ESP32 hardware Serial2: RX2 = GPIO16 <- GPS TX, TX2 = GPIO17 -> GPS RX
#define GPS_RX_PIN 16
#define GPS_TX_PIN 17
#define GPS_BAUD   9600

TinyGPSPlus gps;
HardwareSerial gpsSerial(2); // ESP32 UART2

// Live location, updated continuously from GPS. Falls back to defaultLat/defaultLng
// (from secrets.h) if the module has never achieved a valid fix (e.g. cold start indoors).
float lat = defaultLat;
float lng = defaultLng;
bool gpsFixEverAcquired = false;

// ---------------- PIN DEFINITIONS ----------------
#define HELMET_IR 4
#define RPM_IR 5
#define MOTOR 6
#define BUZZER 7
#define LDR 2
#define MQ3 1
#define LED 10

volatile int pulseCount = 0;

// ---------------- URL ENCODE ----------------
String urlEncode(String str) {
  String encoded = "";
  char c;
  char hex[] = "0123456789ABCDEF";

  for (int i = 0; i < str.length(); i++) {
    c = str.charAt(i);

    if (isalnum(c)) encoded += c;
    else if (c == ' ') encoded += "%20";
    else if (c == '\n') encoded += "%0A";
    else {
      encoded += '%';
      encoded += hex[(c >> 4) & 0xF];
      encoded += hex[c & 0xF];
    }
  }
  return encoded;
}

// ---------------- GPS ----------------
// Feeds any waiting bytes from the NEO-6M into the TinyGPS++ parser and,
// if a valid fix is present, updates the global lat/lng with live coordinates.
void updateGPS() {
  while (gpsSerial.available() > 0) {
    gps.encode(gpsSerial.read());
  }

  if (gps.location.isValid() && gps.location.isUpdated()) {
    lat = gps.location.lat();
    lng = gps.location.lng();
    gpsFixEverAcquired = true;
  }
}

// ---------------- TELEGRAM ----------------
void sendTelegram(String message) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  String url = "https://api.telegram.org/bot" + botToken + "/sendMessage";
  url += "?chat_id=" + chatID + "&text=" + urlEncode(message);

  if (http.begin(client, url)) {
    http.GET();
    http.end();
  }
}

// ---------------- BLYNK BUTTON ----------------
BLYNK_WRITE(V0) {
  int button = param.asInt();

  int helmetState = digitalRead(HELMET_IR);
  int alcohol = analogRead(MQ3);

  if (button == 1) {
    if (helmetState == LOW && alcohol < 4200) {
      digitalWrite(MOTOR, HIGH);
      Blynk.virtualWrite(V5, "Bike Started");
    } else {
      digitalWrite(MOTOR, LOW);
      Blynk.virtualWrite(V5, "Cannot Start!");
    }
  } else {
    digitalWrite(MOTOR, LOW);
  }
}

void setup() {

  Serial.begin(115200);

  pinMode(HELMET_IR, INPUT);
  pinMode(RPM_IR, INPUT);
  pinMode(BUZZER, OUTPUT);
  pinMode(LED, OUTPUT);
  pinMode(MOTOR, OUTPUT);

  attachInterrupt(digitalPinToInterrupt(RPM_IR), []() {
    pulseCount++;
  }, FALLING);

  Wire.begin(8, 9);
  mpu.initialize();

  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, password);

  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.setDNS(IPAddress(8, 8, 8, 8));

  Serial.println("System Started...");
}

void loop() {

  Blynk.run();
  updateGPS();

  digitalWrite(BUZZER, LOW);

  int helmetState = digitalRead(HELMET_IR);

  pulseCount = 0;
  unsigned long rpmSampleStart = millis();
  while (millis() - rpmSampleStart < 1000) {
    updateGPS(); // keep parsing GPS bytes instead of blocking blindly for 1s
  }
  int rpm = pulseCount * 60;

  Serial.print("RPM: ");
  Serial.println(rpm);

  int alcohol = analogRead(MQ3);
  if (helmetState == LOW && alcohol < 4200) {   // both conditions must pass
    digitalWrite(MOTOR, HIGH);
  } else {
    digitalWrite(MOTOR, LOW);
    digitalWrite(BUZZER, HIGH);
  }

  Serial.print("Alcohol: ");
  Serial.println(alcohol);

  if (alcohol > 4200) {
    digitalWrite(MOTOR, LOW);
    digitalWrite(BUZZER, HIGH);
  }

  int light = analogRead(LDR);

  Serial.print("Light: ");
  Serial.println(light);

  if (light > 1000) digitalWrite(LED, HIGH);
  else digitalWrite(LED, LOW);

  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);

  float accel = sqrt(ax * ax + ay * ay + az * az) / 16384.0;

  Serial.print("Accel: ");
  Serial.println(accel);

  // -------- BLYNK DATA --------
  Blynk.virtualWrite(V1, helmetState);
  Blynk.virtualWrite(V2, alcohol);
  Blynk.virtualWrite(V3, light);
  Blynk.virtualWrite(V4, accel);

  // -------- FALL DETECTION --------
  if (accel > 1.1) {

    Serial.println("Impact detected!");
    unsigned long impactDelayStart = millis();
    while (millis() - impactDelayStart < 2000) {
      updateGPS(); // keep GPS current during the confirmation window
    }

    mpu.getAcceleration(&ax, &ay, &az);
    float accel2 = sqrt(ax * ax + ay * ay + az * az) / 16384.0;

    Serial.print("Post-impact accel: ");
    Serial.println(accel2);

    if (accel2 < 1.0) {

      Serial.println("REAL FALL DETECTED");
      digitalWrite(BUZZER, HIGH);

      String link = "https://maps.google.com/?q=";
      link += String(lat, 6) + "," + String(lng, 6);

      String msg = "ACCIDENT DETECTED\nLocation:\n" + link;
      if (!gpsFixEverAcquired) {
        msg += "\n(Warning: no GPS fix acquired yet — this is a fallback/default location, not live position)";
      }

      sendTelegram(msg);

      Blynk.virtualWrite(V5, "ACCIDENT DETECTED");
      Blynk.virtualWrite(V6, link);
    }
  }

  delay(500);
}
