#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <algorithm> // for std::sort
#include <time.h>    // For handling time

// ------------------- PIN DEFINITIONS -------------------
#define IR_PIN 2
#define LED_PIN 5
#define BUTTON_PIN 14
#define SERVO1_PIN 12
#define SERVO2_PIN 13
#define TRIG_PIN 18
#define ECHO_PIN 19

// ------------------- WIFI + FIREBASE -------------------
#define WIFI_SSID "YewKokChuan_2.5G"      // Wifi name
#define WIFI_PASSWORD ""                  // Wifi password
#define API_KEY ""                        // Firebase project api 
#define FIREBASE_PROJECT_ID ""            // Firebase project id 

// Firebase objects
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

const char *mqtt_server = "";             // Hivemq url
const int mqtt_port = 8883;               // Hivemq port
const char *mqtt_user = "";               // Hivemq access management authentication username
const char *mqtt_pass = "";               // Hivemq access management authentication password
//----------------------------------------------------//

// MQTT Topic
const char *impact_topic = "gravity/fall/impact";

// MQTT & Wi-Fi Client Objects
WiFiClientSecure espClient;
PubSubClient client(espClient);

// ------------------- LCD -------------------
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ------------------- SERVO -------------------
Servo myServo1;
Servo myServo2;
const int SERVO1_STOP = 90;
const int SERVO2_STOP = 95;
const int SERVO1_OPEN = 135;
const int SERVO2_OPEN = 60;
const int SERVO1_CLOSE = 55;
const int SERVO2_CLOSE = 123;
const unsigned long SERVO_MOVE_DURATION = 300;

// ------------------- DATA STORAGE -------------------
#define MAX_READINGS 100
struct DataPoint
{
    unsigned long timestamp_ms;
    float distance_cm;
};
DataPoint readings[MAX_READINGS];
int readingCount = 0;

// ------------------- STATE MACHINE & TIMING -------------------
enum ProgramState
{
    IDLE,
    STARTING_TEST,
    TEST_IN_PROGRESS,
    UPLOADING_DATA
};
ProgramState currentState = IDLE;

unsigned long stateChangeTime = 0;
unsigned long lastSampleTime = 0;
unsigned long recordingStartTime = 0;
const unsigned long SAMPLE_INTERVAL = 50;
const unsigned long RECORDING_DURATION = 2000;

// --- ADDED: Flag for MQTT trigger ---
volatile bool impactDetected = false;

const char *ntpServer = "pool.ntp.org";
// Malaysia Time 8h * 60m * 60s = 28800s
const long gmtOffset_sec = 28800;
// Malaysia does not observe daylight saving time
const int daylightOffset_sec = 0;

// ------------------- FUNCTION DECLARATIONS -------------------
String getFormattedDocumentId();

// ------------------- SETUP -------------------
void setup()
{
    Serial.begin(115200);

    pinMode(IR_PIN, INPUT);
    pinMode(LED_PIN, OUTPUT);
    pinMode(BUTTON_PIN, INPUT_PULLUP);
    pinMode(TRIG_PIN, OUTPUT);
    pinMode(ECHO_PIN, INPUT);

    myServo1.attach(SERVO1_PIN);
    myServo2.attach(SERVO2_PIN);
    myServo1.write(SERVO1_STOP);
    myServo2.write(SERVO2_STOP);

    lcd.init();
    lcd.backlight();
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Booting...");
    delay(1000);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Connecting to WiFi");
    while (WiFi.status() != WL_CONNECTED)
    {
        delay(500);
        Serial.print(".");
    }
    Serial.println("\nWiFi connected!");

    // Initialize NTP Client to get time
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    Serial.println("Time configured for UTC+8.");

    // Setup MQTT
    espClient.setInsecure();
    client.setServer(mqtt_server, mqtt_port);
    client.setCallback(mqttCallback);
    connectToMQTT();

    // Firebase Initialization
    config.api_key = API_KEY;
    config.signer.test_mode = true;
    Firebase.begin(&config, &auth);
    Firebase.reconnectWiFi(true);

    if (Firebase.ready())
    {
        Serial.println("Firebase Initialized!");
    }
    else
    {
        Serial.println("Failed to initialize Firebase.");
        Serial.println(fbdo.errorReason());
    }

    // Enable Wi-Fi reconnection for Firebase
    Firebase.reconnectWiFi(true);

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Ready...");
}

void connectToMQTT()
{
    while (!client.connected())
    {
        Serial.print("Connecting to MQTT...");
        if (client.connect("ESP32-SUB", mqtt_user, mqtt_pass))
        {
            Serial.println(" connected.");
            client.subscribe(impact_topic);
        }
        else
        {
            Serial.print(" failed, rc=");
            Serial.print(client.state());
            Serial.println(" try again in 5 seconds");
            delay(5000);
        }
    }
}

void mqttCallback(char *topic, byte *payload, unsigned int length)
{
    Serial.print("Message arrived [");
    Serial.print(topic);
    Serial.print("] ");
    String message;
    for (unsigned int i = 0; i < length; i++)
    {
        message += (char)payload[i];
    }
    Serial.println(message);

    if (String(topic) == "gravity/fall/impact")
    {
        if (message == "IMPACT")
        {
            // Set the flag if a test is in progress ---
            Serial.println("MQTT: IMPACT message received.");
            if (currentState == TEST_IN_PROGRESS) {
                impactDetected = true;
            }
        }
    }
}

// ------------------- MAIN LOOP -------------------
void loop()
{
    if (!client.connected())
    {
        connectToMQTT();
    }
    client.loop();

    if (Firebase.ready() == false)
    {
        Serial.println("Firebase not connected, reconnecting...");
        delay(2000);
    }

    int irValue = digitalRead(IR_PIN);
    if (irValue == LOW)
    {
        digitalWrite(LED_PIN, LOW);
        lcd.setCursor(0, 0);
        lcd.print("Obj detected  ");
    }
    else
    {
        digitalWrite(LED_PIN, HIGH);
        lcd.setCursor(0, 0);
        lcd.print("Waiting obj...");
    }

    switch (currentState)
    {
    case IDLE:
        if (digitalRead(LED_PIN) == LOW && digitalRead(BUTTON_PIN) == LOW)
        {
            Serial.println("Button pressed. Starting test.");
            currentState = STARTING_TEST;
            stateChangeTime = millis();
        }
        break;

    case STARTING_TEST:
        lcd.setCursor(0, 1);
        lcd.print("Button OK       ");

        myServo1.write(SERVO1_OPEN);
        myServo2.write(SERVO2_OPEN);
        Serial.println("Servos opening...");

        // Reset the flag for the new test
        impactDetected = false; 
        readingCount = 0;
        recordingStartTime = millis();
        lastSampleTime = recordingStartTime;

        currentState = TEST_IN_PROGRESS;
        stateChangeTime = millis();
        lcd.setCursor(0, 1);
        lcd.print("Recording...    ");
        break;

    case TEST_IN_PROGRESS:
        if (millis() - lastSampleTime >= SAMPLE_INTERVAL)
        {
            lastSampleTime = millis();
            measureAndStoreDistance();
        }

        if (millis() - stateChangeTime >= SERVO_MOVE_DURATION &&
            (myServo1.read() != SERVO1_STOP || myServo2.read() != SERVO2_STOP))
        {
            myServo1.write(SERVO1_STOP);
            myServo2.write(SERVO2_STOP);
        }

        // --- UPDATED: Stop recording on timer, max readings, OR impact message ---
        if (millis() - recordingStartTime >= RECORDING_DURATION || readingCount >= MAX_READINGS || impactDetected)
        {
            if (impactDetected) {
                Serial.println("Recording finished due to IMPACT message.");
            } else {
                Serial.println("Recording finished due to timeout or max readings.");
            }
            currentState = UPLOADING_DATA;
            stateChangeTime = millis();
        }
        break;

    case UPLOADING_DATA:
        lcd.setCursor(0, 1);
        lcd.print("Uploading...    ");
        uploadBatchToFirestore();

        lcd.setCursor(0, 1);
        lcd.print("Upload Done     ");
        Serial.println("Upload complete. Closing servos...");
        myServo1.write(SERVO1_CLOSE);
        myServo2.write(SERVO2_CLOSE);

        delay(SERVO_MOVE_DURATION);

        myServo1.write(SERVO1_STOP);
        myServo2.write(SERVO2_STOP);
        Serial.println("Servos stop.");

        delay(1700);

        lcd.clear();
        lcd.print("Ready...");

        currentState = IDLE;
        break;
    }
}

// ------------------- HELPER FUNCTIONS -------------------

String getFormattedDocumentId()
{
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo))
    {
        Serial.println("Failed to obtain time");
        // Return a fallback ID based on millis() if time isn't available
        return "fallback_" + String(millis());
    }
    char buffer[32];
    // Format: YYYYMMDD_HHMMSS
    strftime(buffer, sizeof(buffer), "%Y%m%d_%H%M%S", &timeinfo);
    return String(buffer);
}

void measureAndStoreDistance()
{
    if (readingCount >= MAX_READINGS)
    {
        return;
    }

    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    float duration_us = pulseIn(ECHO_PIN, HIGH, 25000);
    float distance_cm = duration_us * 0.017;

    readings[readingCount].timestamp_ms = millis() - recordingStartTime;
    readings[readingCount].distance_cm = distance_cm;
    readingCount++;
}

void uploadBatchToFirestore()
{
    if (readingCount == 0)
        return;
    if (WiFi.status() != WL_CONNECTED || !Firebase.ready())
        return;

    FirebaseJson content;
    FirebaseJsonArray readingsArray;

    for (int i = 0; i < readingCount; i++)
    {
        FirebaseJson readingPoint;
        readingPoint.set("mapValue/fields/time/integerValue", String(readings[i].timestamp_ms));
        readingPoint.set("mapValue/fields/distance/doubleValue", String(readings[i].distance_cm, 2));
        readingsArray.add(readingPoint);
    }

    content.set("fields/fall_data/arrayValue/values", readingsArray);

    String documentId = getFormattedDocumentId();

    if (Firebase.Firestore.createDocument(&fbdo, FIREBASE_PROJECT_ID, "", "freeFallTests/" + documentId, content.raw()))
    {
        Serial.println("Batch upload success");
    }
    else
    {
        Serial.println("Batch upload failed: " + fbdo.errorReason());
    }
}

