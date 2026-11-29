#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <string.h>
#include <time.h>

#include "ca_cert.h"
#include "secrets.h"

constexpr uint8_t LED_PIN = 2;
constexpr char MQTT_TOPIC[] = "mqtt/action";
constexpr char MQTT_SERVER[] = "192.168.1.2";
constexpr uint16_t MQTT_PORT = 8883;
constexpr unsigned long RECONNECT_INTERVAL = 5000;

WiFiClientSecure secureClient;
PubSubClient mqttClient(secureClient);

unsigned long lastReconnectAttempt = 0;
bool clockSynchronized = false;

void handleMqttMessage(char* topic, byte* payload, unsigned int length) {
    if (strcmp(topic, MQTT_TOPIC) != 0) {
        return;
    }

    if (length == 2 && memcmp(payload, "on", 2) == 0) {
        digitalWrite(LED_PIN, HIGH);
        Serial.println("Commande ON : LED allumee.");
    } else if (length == 3 && memcmp(payload, "off", 3) == 0) {
        digitalWrite(LED_PIN, LOW);
        Serial.println("Commande OFF : LED eteinte.");
    } else {
        Serial.println("Commande ignoree : envoyer exactement on ou off.");
    }
}

bool connectWiFi() {
    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }

    Serial.println("Connexion Wi-Fi...");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    const unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED &&
           millis() - startAttempt < 20000) {
        delay(500);
        Serial.print(".");
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("\nEchec de connexion Wi-Fi.");
        return false;
    }

    Serial.print("\nWi-Fi connecte, IP : ");
    Serial.println(WiFi.localIP());
    return true;
}

bool syncClock() {
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    struct tm timeInfo;
    for (uint8_t attempt = 0; attempt < 20; ++attempt) {
        if (getLocalTime(&timeInfo, 1000)) {
            Serial.println("Heure synchronisee.");
            return true;
        }
    }

    Serial.println("Echec de synchronisation de l'heure (necessaire pour TLS).");
    return false;
}

bool connectMqtt() {
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    const String clientId =
        "ESP32-actionneur-" + String(static_cast<uint32_t>(ESP.getEfuseMac()), HEX);

    Serial.print("Connexion MQTT...");
    if (!mqttClient.connect(clientId.c_str(), MQTT_USERNAME, MQTT_PASSWORD)) {
        Serial.print(" echec, code : ");
        Serial.println(mqttClient.state());
        return false;
    }

    if (!mqttClient.subscribe(MQTT_TOPIC)) {
        Serial.println("Echec de souscription au topic mqtt/action.");
        mqttClient.disconnect();
        return false;
    }

    Serial.println(" connecte, souscrit a mqtt/action.");
    return true;
}

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
    mqttClient.setCallback(handleMqttMessage);

    secureClient.setCACert(rootCACertificate);
    if (connectWiFi()) {
        clockSynchronized = syncClock();
        if (clockSynchronized) {
            connectMqtt();
        }
    }
    lastReconnectAttempt = millis();
}

void loop() {
    const unsigned long now = millis();
    if (now - lastReconnectAttempt >= RECONNECT_INTERVAL) {
        lastReconnectAttempt = now;

        if (WiFi.status() != WL_CONNECTED) {
            connectWiFi();
        } else if (!clockSynchronized) {
            clockSynchronized = syncClock();
        } else if (!mqttClient.connected()) {
            connectMqtt();
        }
    }

    mqttClient.loop();
}
