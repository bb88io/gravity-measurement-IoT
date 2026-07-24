#include <WiFi.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h> 

//-----------UPDATE YOUR CREDENTIALS BELOW-----------//
// Wi-Fi Credentials
const char* ssid = "ddd";
const char* password = "13501350";

// HiveMQ MQTT Broker Credentials
const char* mqtt_server = "75176208b0c5480fbb2aceafab2286f0.s1.eu.hivemq.cloud";
const int mqtt_port = 8883;                         // Use 8883 for secure TLS connection
const char* mqtt_user = "gravity";     // Your created username
const char* mqtt_pass = "Gravity981";     // Your created password
//----------------------------------------------------//

// MQTT Topic
const char* impact_topic = "gravity/fall/impact";

// Hardware Pins
#define Dig_pin 19
#define BUZZER_PIN 4

// Global Variables
int Dig_out = LOW;
bool wasTriggered = false;

// MQTT & Wi-Fi Client Objects
WiFiClientSecure espClient; // <-- 2. USE WiFiClientSecure INSTEAD OF WiFiClient
PubSubClient client(espClient);

// Function to connect to Wi-Fi
void setup_wifi() {
    delay(10);
    Serial.println();
    Serial.print("Connecting to ");
    Serial.println(ssid);
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("");
    Serial.println("WiFi connected");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
}

// Function to reconnect to MQTT Broker
void reconnect() {
    // Loop until we're reconnected
    while (!client.connected()) {
        Serial.print("Attempting MQTT connection...");
        // Attempt to connect
        if (client.connect("ESP32_PUB", mqtt_user, mqtt_pass)) {
            Serial.println("connected");
        } else {
            Serial.print("failed, rc=");
            Serial.print(client.state());
            Serial.println(" try again in 5 seconds");
            // Wait 5 seconds before retrying
            delay(5000);
        }
    }
}

void setup() {
    Serial.begin(115200);
    pinMode(Dig_pin, INPUT_PULLUP); // Use internal pull-up resistor
    pinMode(BUZZER_PIN, OUTPUT);
    
    setup_wifi();
    espClient.setInsecure(); // Skip server certificate verification
    client.setServer(mqtt_server, mqtt_port);
    
    Serial.println("KY-002 Vibration Sensor Ready. Waiting for impact...");
}

void loop() {
    // Reconnect to MQTT if the connection is lost
    if (!client.connected()) {
        reconnect();
    }
    client.loop(); // Maintain MQTT connection

    // Read the state of the vibration sensor
    Dig_out = digitalRead(Dig_pin);

    // Check if a vibration/shock has been detected
    if (Dig_out == LOW && !wasTriggered) {
        Serial.println("Shock Detected!!");

        // --- MQTT PUBLISH ACTION ---
        // Publish "IMPACT" message to the topic to signal the top ESP32
        client.publish(impact_topic, "IMPACT");
        Serial.println("Published 'IMPACT' message to topic: gravity/fall/impact");
        // -------------------------
        
        // Play alert tone
        tone(BUZZER_PIN, 3500, 1500);
        
        wasTriggered = true; // Set flag to prevent multiple triggers for one event
    }
    // Reset the trigger flag once the vibration has stopped
    else if (Dig_out == HIGH) {
        wasTriggered = false;
        noTone(BUZZER_PIN); // Ensure buzzer is off
    }
}