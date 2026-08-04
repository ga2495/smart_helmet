# Smart Helmet – IoT Safety & Accident Detection System

An ESP32-based smart helmet system that enforces helmet usage and sobriety before allowing a bike to start, and automatically detects accidents via fall detection, alerting an emergency contact through Telegram with a live location link. Real-time monitoring is available through the Blynk IoT dashboard.

## Features

- **Helmet detection** — IR sensor confirms the helmet is worn before the motor is allowed to start
- **Alcohol detection** — MQ-3 gas sensor blocks ignition if alcohol levels exceed a safe threshold
- **RPM monitoring** — IR-based pulse counter estimates engine/wheel RPM
- **Ambient light sensing** — LDR automatically switches on an LED headlight in low light
- **Fall / accident detection** — MPU6050 accelerometer detects sudden impact, double-checks with a post-impact reading to avoid false positives, then triggers an alert
- **Live GPS location** — NEO-6M GPS module continuously updates real-time coordinates, used in accident alerts (falls back to a default location only if no GPS fix has been acquired yet)
- **Instant emergency alerts** — Sends an accident notification with a live Google Maps location link to Telegram
- **Remote dashboard** — Live sensor data and manual bike start/stop control via the Blynk app

## Hardware Used

| Component        | Purpose                              |
|-------------------|---------------------------------------|
| ESP32             | Main microcontroller (WiFi + control) |
| MPU6050           | Accelerometer for fall detection      |
| NEO-6M GPS Module | Live location for accident alerts     |
| IR Sensor (x2)    | Helmet detection + RPM sensing        |
| MQ-3 Gas Sensor   | Alcohol detection                     |
| LDR               | Ambient light sensing                 |
| Buzzer            | Audible alert                         |
| LED               | Auto headlight                        |
| Relay/Motor Driver| Bike ignition control                 |

## Software & Libraries

- Arduino IDE / PlatformIO
- [Blynk IoT Library](https://github.com/blynkkk/blynk-library) (`BlynkSimpleEsp32.h`)
- `MPU6050` library (I2Cdevlib)
- [TinyGPS++](https://github.com/mikalhart/TinyGPSPlus) (`TinyGPSPlus.h`)
- ESP32 core libraries: `WiFi.h`, `HTTPClient.h`, `WiFiClientSecure.h`, `HardwareSerial.h`

## Setup Instructions

### 1. Clone the repository

```bash
git clone https://github.com/<your-username>/smart-helmet.git
cd smart-helmet
```

### 2. Configure your secrets

This project keeps all credentials (WiFi, Blynk token, Telegram bot token, chat ID) out of the source code.

```bash
cp secrets_example.h secrets.h
```

Open `secrets.h` and fill in your own values:

```cpp
#define BLYNK_TEMPLATE_ID   "your_template_id"
#define BLYNK_TEMPLATE_NAME "your_template_name"
#define BLYNK_AUTH_TOKEN    "your_blynk_auth_token"

const char* ssid     = "your_wifi_ssid";
const char* password = "your_wifi_password";

const String botToken = "your_telegram_bot_token";
const String chatID   = "your_telegram_chat_id";
```

> `secrets.h` is listed in `.gitignore` and will never be pushed to GitHub.

### 3. Get your Telegram bot token & chat ID

1. Message [@BotFather](https://t.me/BotFather) on Telegram, create a bot, and copy the token it gives you.
2. Message [@userinfobot](https://t.me/userinfobot) or use the Telegram API to find your chat ID.

### 4. Get your Blynk credentials

1. Create a new template on [Blynk.Console](https://blynk.cloud/).
2. Copy the Template ID, Template Name, and Auth Token into `secrets.h`.
3. Set up virtual pins on your dashboard:

| Virtual Pin | Data                  |
|-------------|------------------------|
| V0          | Bike start/stop button |
| V1          | Helmet status           |
| V2          | Alcohol sensor reading  |
| V3          | Light sensor reading    |
| V4          | Acceleration value      |
| V5          | Status message           |
| V6          | Accident location link   |

### 5. Wire the NEO-6M GPS module

| NEO-6M Pin | ESP32 Pin |
|------------|-----------|
| VCC        | 3.3V / 5V (check your module's spec) |
| GND        | GND       |
| TX         | GPIO16 (RX2) |
| RX         | GPIO17 (TX2) |

The module is read on ESP32 hardware UART2, separate from the USB debug serial, so `Serial.print()` debug logs won't interfere with GPS parsing.

> **Note:** GPS modules need a clear sky view and can take 30 seconds to 2 minutes to get a first fix (cold start), especially indoors. Until a fix is acquired, the system falls back to `defaultLat`/`defaultLng` from `secrets.h` and flags accident alerts as using a fallback location.

### 6. Flash the firmware

Open `smart_helmet.ino` in the Arduino IDE (with ESP32 board support installed), select your board and port, and upload.

## Project Structure

```
smart-helmet/
├── smart_helmet.ino      # Main firmware
├── secrets_example.h     # Template for credentials (safe to commit)
├── secrets.h             # Your actual credentials (gitignored, create locally)
├── .gitignore
└── README.md
```

## How It Works

1. On boot, the ESP32 connects to WiFi and Blynk.
2. Every loop cycle, it reads the helmet IR sensor, alcohol sensor, RPM pulses, and light sensor, pushing live values to the Blynk dashboard.
3. The motor is only allowed to run if the helmet is worn **and** alcohol is below the safe threshold.
4. In parallel, the NEO-6M GPS module is polled continuously and `lat`/`lng` are updated whenever a valid fix is available.
5. The MPU6050 continuously checks acceleration magnitude. If it exceeds a threshold (possible impact), the system waits briefly and takes a second reading to confirm it's a genuine fall (rules out bumps/vibration).
6. On a confirmed fall, the buzzer sounds and a Telegram message with a Google Maps link to the live GPS location is sent automatically, along with a Blynk dashboard alert.

## Notes / Future Improvements

- Add a debounce/threshold calibration step for the accelerometer to reduce false positives on rough roads.
- Consider adding a manual "I'm OK" cancel button to abort false-positive accident alerts before they're sent.
- Log GPS fix quality (`gps.hdop`) alongside coordinates to gauge location accuracy in the alert message.

## License

This project is open source and available under the [MIT License](LICENSE).
