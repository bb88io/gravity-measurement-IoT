# Gravity Measurement with IoT

This project estimates gravitational acceleration from a falling object's distance over time. One ESP32 releases the object and records ultrasonic readings. A second ESP32 detects the landing and sends an impact signal over MQTT. Node-RED reads the experiment from Cloud Firestore and displays an AI-generated estimate of **g** in m/s².

[View the project presentation](Final_Presentation_Slides.pdf)

## How a drop works

```mermaid
flowchart TD
    A[IR sensor detects object] --> B[Press start]
    B --> C[Upper ESP32 opens servos and starts sampling]
    D[Lower ESP32 detects impact] --> E[MQTT broker]
    E -->|IMPACT| F[Upper ESP32 ends recording]
    C --> F
    F --> G[Cloud Firestore]
    G --> H[Node-RED]
    H --> I[AI API]
    I --> J[Dashboard and experiment log]
```

The upper board requests a reading every 50 ms. Recording ends when the board receives `IMPACT`, reaches two seconds or fills the 100-reading buffer. The lower board sends a stop signal without a timestamp. The acceleration estimate comes from the ultrasonic readings.

## Hardware and wiring

Use two ESP32 boards. GPIO numbers refer to the board in each column.

| Component | Upper ESP32 | Lower ESP32 |
| --- | --- | --- |
| IR object sensor | GPIO 2, active low | — |
| Status LED | GPIO 5 | — |
| Start button | GPIO 14 to GND, internal pull-up | — |
| Servo control signals | GPIO 12 and 13 | — |
| Ultrasonic sensor | Trigger GPIO 18, echo GPIO 19 | — |
| 16×2 I²C LCD | Address `0x27`, default SDA/SCL pins | — |
| KY-002 vibration sensor | — | GPIO 19, active low |
| Buzzer | — | GPIO 4 |

Mount the ultrasonic sensor above the drop path and the vibration sensor on the landing surface. Check the echo voltage before connecting it to the ESP32. Use a level shifter or voltage divider for a 5 V echo output. Power the servos from a suitable supply with a common ground to the upper board.

## Setup

### 1. Prepare the Arduino sketches

Download the repository and make two separate local sketch folders. Put [upper.ino](upper.ino) in `upper/upper.ino` and [bottom.ino](bottom.ino) in `bottom/bottom.ino`. Opening both files as one sketch creates duplicate `setup()` and `loop()` functions.

Install ESP32 board support in Arduino IDE. Both sketches use **PubSubClient** and the ESP32 Wi-Fi libraries. The upper sketch also needs **ESP32Servo**, **LiquidCrystal_I2C** and **Firebase Arduino Client Library for ESP8266 and ESP32** providing `Firebase_ESP_Client.h`.

### 2. Configure the boards

Set these values in your local copies before uploading. Keep credentials out of commits and exported flows.

| Setting | [Upper board](upper.ino) | [Lower board](bottom.ino) |
| --- | --- | --- |
| Wi-Fi | `WIFI_SSID`, `WIFI_PASSWORD` | `ssid`, `password` |
| MQTT | `mqtt_server`, `mqtt_port`, `mqtt_user`, `mqtt_pass` | Same variable names |
| Firebase | `API_KEY`, `FIREBASE_PROJECT_ID` | Unused |

- Configure both boards for the same broker. The sketches use port `8883` and topic `gravity/fall/impact`. Allow the lower board to publish and the upper board to subscribe.
- Create a Cloud Firestore database. The upper board writes to the `freeFallTests` collection. Configure authenticated access and appropriate database rules before using real data.
- Upload each sketch to its corresponding board. Open the serial monitors at **115200 baud**.

> **Prototype security:** Both sketches call `setInsecure()`, which skips broker certificate verification. The upper sketch also enables Firebase test mode. Configure certificate validation and device authentication before deployment. Rotate any credentials previously committed to Git history.

### 3. Configure Node-RED

Install these packages using **Manage palette**. The versions below come from the exported flow.

| Package | Version |
| --- | --- |
| `node-red-dashboard` | 3.6.6 |
| `node-red-contrib-cloud-firestore` | 3.2.0 |
| `node-red-node-ui-table` | 0.4.5 |

1. Import [node-red.json](node-red.json) into Node-RED.
2. Open **Listen to collection** and configure the Firebase Admin connection for the same project. Keep the collection set to `freeFallTests`.
3. Open **Call API**. The exported POST URL is blank. Supply a compatible AI endpoint and configure authentication. The flow sends a Gemini-style `contents` request and reads a numeric result from `candidates[0].content.parts[0].text`.
4. Deploy the flow and open the [local dashboard](http://localhost:1880/ui) if using the default local settings.

## Run the first experiment

1. Power both boards and confirm that both serial monitors report an MQTT connection.
2. Place the object in the release mechanism. Wait for the LCD to show `Obj detected`.
3. Press and release the start button. The servos open and recording begins.
4. Check the lower board for `Shock Detected!!` and the upper board for `MQTT: IMPACT message received.`. A timeout can also end a run.
5. Confirm `Batch upload success` and inspect the new Firestore document. Check the dashboard result and experiment log.

## Stored data

Each document normally uses a UTC+8 timestamp ID in the format `YYYYMMDD_HHMMSS`. The `fall_data` array contains elapsed time in milliseconds and distance in centimetres. This illustrative fragment shows the format.

```json
{
  "fall_data": [
    { "time": 50, "distance": 11.23 },
    { "time": 100, "distance": 14.91 },
    { "time": 150, "distance": 21.04 }
  ]
}
```

## Interpreting the result

Treat the displayed value as an experimental estimate. The timer starts when the servos receive the open command, so the first samples can include time before release. MQTT delay can also include samples after landing. An ultrasonic timeout produces a zero-distance reading.

For an independent check, select valid samples from the free-fall interval, convert time to seconds and distance to metres, then fit **d(t) = At² + Bt + C**. When distance increases downward, **g = 2A**. Compare repeated trials with the approximate near-Earth value of **9.81 m/s²**. The current flow asks an AI model to calculate the result and does not enforce this fit.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Board keeps reconnecting | Verify Wi-Fi, broker hostname, credentials and port. Connection retries can pause sampling. |
| Run ends by timeout | Check the vibration sensor, landing surface and MQTT topic permissions. |
| No Firestore document | Check for valid readings, Firebase access and the serial upload result. Failed batches are not automatically retried. |
| Dashboard shows an older run | Check for `fallback_` IDs created before time synchronization. The flow sorts IDs alphabetically, so these can outrank dated runs. |
| Document exists but result is blank | Check Node-RED debug output, API authentication and the expected response format. |
