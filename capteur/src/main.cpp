
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <DHT.h>
#include <PubSubClient.h>
#include <time.h>

#include "ca_cert.h"
#include "secrets.h"

// ==========================================
// 1. CONFIGURATION DU CAPTEUR
// ==========================================

#define DHTPIN 27
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);

// ==========================================
// 2. CONFIGURATION MQTT
// ==========================================

const char* mqtt_server = "192.168.1.2";
const int mqtt_port = 8883;

const char* mqtt_topic = "mqtt/capteur";

// Identifiant unique du client
String clientId;

// ==========================================
// 3. CLIENTS RESEAU
// ==========================================

WiFiClientSecure espClient;
PubSubClient client(espClient);

// ==========================================
// 4. TEMPORISATION
// ==========================================

unsigned long previousMillis = 0;

const unsigned long publishInterval = 5000;

unsigned long lastReconnectAttempt = 0;

const unsigned long reconnectInterval = 5000;

// ==========================================
// 5. CONNEXION WIFI
// ==========================================

bool connectWiFi() {

    if (WiFi.status() == WL_CONNECTED) {
        return true;
    }

    Serial.println("\nConnexion WiFi...");

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    unsigned long startAttempt = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - startAttempt < 20000) {

        delay(500);
        Serial.print(".");
    }

    if (WiFi.status() != WL_CONNECTED) {

        Serial.println("\nEchec connexion WiFi");

        return false;
    }

    Serial.println("\nWiFi connecte !");

    Serial.print("Adresse IP ESP32 : ");
    Serial.println(WiFi.localIP());

    Serial.print("Passerelle : ");
    Serial.println(WiFi.gatewayIP());

    Serial.print("DNS : ");
    Serial.println(WiFi.dnsIP());

    return true;
}

// ==========================================
// 6. SYNCHRONISATION DE L'HEURE
// ==========================================

bool syncClock() {

    Serial.println("\nSynchronisation de l'heure...");

    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    struct tm timeInfo;

    for (int i = 0; i < 20; i++) {

        if (getLocalTime(&timeInfo, 1000)) {

            Serial.println("Heure synchronisee !");

            Serial.println(&timeInfo, "%A, %d %B %Y %H:%M:%S");

            return true;
        }

        Serial.println("Attente synchronisation NTP...");
    }

    Serial.println("ERREUR : Heure non synchronisee");

    return false;
}

// ==========================================
// 7. CONFIGURATION TLS
// ==========================================

void configureTLS() {

    Serial.println("\nConfiguration TLS...");

    // Verification du certificat du broker
    espClient.setCACert(rootCACertificate);

    Serial.println("Certificat CA configure.");

    // Timeout de connexion TLS
    espClient.setHandshakeTimeout(15);

}

// ==========================================
// 8. TEST TLS
// ==========================================

bool testTLS() {

    Serial.println("\n========== TEST TLS ==========");

    WiFiClientSecure testClient;

    testClient.setCACert(rootCACertificate);
    testClient.setHandshakeTimeout(15);

    Serial.print("Connexion TLS vers ");
    Serial.print(mqtt_server);
    Serial.print(":");
    Serial.println(mqtt_port);

    if (testClient.connect(mqtt_server, mqtt_port)) {

        Serial.println("SUCCES : Connexion TLS et certificat valides.");

        testClient.stop();

        return true;
    }

    Serial.println("ECHEC : Connexion TLS impossible.");

    testClient.stop();

    return false;
}

// ==========================================
// 9. CONNEXION MQTT
// ==========================================

bool connectMQTT() {

    if (WiFi.status() != WL_CONNECTED) {

        Serial.println("WiFi indisponible.");

        return false;
    }

    if (client.connected()) {
        return true;
    }

    Serial.println("\nConnexion au broker MQTT...");

    Serial.print("Broker : ");
    Serial.println(mqtt_server);

    Serial.print("Port : ");
    Serial.println(mqtt_port);

    Serial.print("Client ID : ");
    Serial.println(clientId);

    bool connected = client.connect(
        clientId.c_str(),
        MQTT_USERNAME,
        MQTT_PASSWORD
    );

    if (connected) {

        Serial.println("MQTT CONNECTE !");

        Serial.print("Topic : ");
        Serial.println(mqtt_topic);

        return true;
    }

    Serial.print("ECHEC MQTT, code : ");
    Serial.println(client.state());

    switch (client.state()) {

        case MQTT_CONNECTION_TIMEOUT:
            Serial.println("Timeout connexion serveur.");
            break;

        case MQTT_CONNECTION_LOST:
            Serial.println("Connexion MQTT perdue.");
            break;

        case MQTT_CONNECT_FAILED:
            Serial.println("Echec connexion reseau/TLS.");
            break;

        case MQTT_DISCONNECTED:
            Serial.println("Client MQTT deconnecte.");
            break;

        case MQTT_CONNECT_BAD_PROTOCOL:
            Serial.println("Protocole MQTT incorrect.");
            break;

        case MQTT_CONNECT_BAD_CLIENT_ID:
            Serial.println("Client ID refuse.");
            break;

        case MQTT_CONNECT_UNAVAILABLE:
            Serial.println("Broker indisponible.");
            break;

        case MQTT_CONNECT_BAD_CREDENTIALS:
            Serial.println("Identifiants MQTT incorrects.");
            break;

        case MQTT_CONNECT_UNAUTHORIZED:
            Serial.println("Authentification refusee.");
            break;

        default:
            Serial.println("Erreur MQTT inconnue.");
            break;
    }

    return false;
}

// ==========================================
// 10. PUBLICATION DES DONNEES
// ==========================================

void publishData() {

    if (!client.connected()) {

        Serial.println("Publication impossible : MQTT deconnecte.");

        return;
    }

    float temperature = dht.readTemperature();

    float humidity = dht.readHumidity();

    if (isnan(temperature) || isnan(humidity)) {

        Serial.println("Erreur lecture DHT11.");

        return;
    }

    char payload[100];

    snprintf(
        payload,
        sizeof(payload),
        "{\"temperature\":%.1f,\"humidite\":%.1f}",
        temperature,
        humidity
    );

    Serial.println("\nPublication MQTT...");

    if (client.publish(mqtt_topic, payload)) {

        Serial.println("Publication reussie !");

        Serial.print("Topic : ");
        Serial.println(mqtt_topic);

        Serial.print("Payload : ");
        Serial.println(payload);

    } else {

        Serial.println("Echec publication MQTT.");

        Serial.print("Etat MQTT : ");
        Serial.println(client.state());
    }
}

// ==========================================
// 11. INITIALISATION
// ==========================================

void setup() {

    Serial.begin(115200);

    delay(1000);

    Serial.println("\n================================");
    Serial.println(" ESP32 - MQTT TLS - DHT11");
    Serial.println("================================");

    // Initialisation du capteur
    dht.begin();

    // Identifiant unique
    clientId = "ESP32-DHT11-" +
               String((uint32_t)ESP.getEfuseMac(), HEX);

    // Connexion WiFi
    if (!connectWiFi()) {
        Serial.println("Redemarrage necessaire.");
        return;
    }

    // Synchronisation NTP obligatoire
    // pour la validation temporelle du certificat
    if (!syncClock()) {
        Serial.println("TLS non initialise : heure indisponible.");
        return;
    }

    // Configuration TLS
    configureTLS();

    // Configuration MQTT
    client.setServer(mqtt_server, mqtt_port);

    // Taille maximale du message
    client.setBufferSize(256);

    // Timeout MQTT
    client.setSocketTimeout(10);

    // Test TLS indépendant
    testTLS();

    // Première connexion MQTT
    connectMQTT();

    Serial.println("\nInitialisation terminee.");
}

// ==========================================
// 12. BOUCLE PRINCIPALE
// ==========================================

void loop() {

    // Vérification WiFi
    if (WiFi.status() != WL_CONNECTED) {

        connectWiFi();
    }

    // Reconnexion MQTT sans boucle bloquante
    if (!client.connected()) {

        unsigned long now = millis();

        if (now - lastReconnectAttempt >= reconnectInterval) {

            lastReconnectAttempt = now;

            connectMQTT();
        }
    }

    // Maintenance de la connexion MQTT
    client.loop();

    // Publication périodique
    unsigned long currentMillis = millis();

    if (client.connected() &&
        currentMillis - previousMillis >= publishInterval) {

        previousMillis = currentMillis;

        publishData();
    }
}
