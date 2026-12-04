#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include "esp_wifi.h"

// IP auf 192.168.0.199 mit static lease setzen

// --- WLAN & MQTT Konfiguration ---
const char* ssid = "JMHome-Oben-24";
const char* password = "JuergMaierWireless";
const char* mqttServer = "192.168.0.15"; // IP deines jmServer (Mosquitto MQTT Broker)
const int mqttPort = 1883;


// --- Webserver auf Port 60000 ---
WebServer server(60000);
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// Struktur für Teilnehmer-Daten
struct Teilnehmer {
  String id;
  float pi;
  float po;
  float ei;
  float eo;
  unsigned long lastSeen;
};

// Einfache Liste für bis zu 8 Teilnehmer
const int maxTeilnehmers = 8;
Teilnehmer teilnehmer[maxTeilnehmers];
int teilnehmerCount = 0;


void setup() {
  
  // 1. CPU-Takt auf 80 MHz senken (reicht für Webserver + MQTT locker und spart ca. 20-30 mA im Peak)
  setCpuFrequencyMhz(80); 

  Serial.begin(115200);

  // Statische IP konfigurieren, bevor WiFi.begin aufgerufen wird
  //if (!WiFi.config(local_IP, gateway, subnet, primaryDNS)) {
  //  Serial.println("Fehler bei der Konfiguration der statischen IP!");
  //}

  // WLAN verbinden
  WiFi.setHostname("ESP-vZEVVerwalter");

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("vZEVVerwalter MAC: "); Serial.println(WiFi.macAddress());
  
  Serial.println("\nVerwalter-ESP verbunden mit IP: " + WiFi.localIP().toString());

  // MQTT Broker verbinden
  mqttClient.setServer(mqttServer, mqttPort);

  // Webserver Routen definieren
  server.on("/vzev/update", HTTP_POST, handleTeilnehmerUpdate);
  server.begin();
  Serial.println("Verwalter-Webserver gestartet auf Port 60000");
  
  // strom sparen
  esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
}

void loop() {
  // MQTT Verbindung aufrechterhalten
  if (!mqttClient.connected()) {
    reconnectMqtt();
  }
  mqttClient.loop();

  // Webserver Anfragen verarbeiten
  server.handleClient();
}

// MQTT Reconnect Hilfsfunktion
void reconnectMqtt() {
  while (!mqttClient.connected()) {
    Serial.print("Verbinde mit MQTT Broker (jmServer)...");
    if (mqttClient.connect("vZEV-Verwalter-ESP")) {
      Serial.println("verbunden!");
    } else {
      Serial.print("fehlgeschlagen, rc=");
      Serial.print(mqttClient.state());
      delay(5000);
    }
  }
}

// Handler für eintreffende Teilnehmer-Daten
void handleTeilnehmerUpdate() {

  rgbLedWrite(48, 0, 0, 50); // Blau an (R, G, B)

  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Bad Request\"}");
    return;
  }

  String body = server.arg("plain");
  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, body);

  if (error) {
    server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
    return;
  }

  String id = doc["id"];
  float pi = doc["pi"];
  float po = doc["po"];
  float ei = doc["ei"];
  float eo = doc["eo"];

  Serial.printf("%s meldet pi: %.0f W, po: %.0f W, ei: %.0f W, eo: %.0f W", id.c_str(), pi, po, ei, eo);

  // Teilnehmer in der Liste suchen oder hinzufügen
  updateTeilnehmerData(id, pi, po, ei, eo);

  // Gesamtsaldo des vZEV berechnen (Summe aller Leistungen)
  float saldo = calculateTotalBalance();

  // LED-Zustand und Frequenz für den Teilnehmer berechnen
  // Negativ = Überschuss (Einspeisung ins Netz) -> Grüne LED blinken
  // Positiv = Bezug -> Rote LED blinken
  String ledState = "green_blink";
  int freq = 1;

  float absBalance = abs(saldo);
  if (absBalance > 200) {
    // Frequenz proportional zum Saldo: z.B. 1 kW (1000W) = 5 Hz, gedeckelt bei 10 Hz
    freq = (int)(absBalance / 200.0);
    if (freq > 10) freq = 10;
    if (freq < 1) freq = 1;
  } else {
    freq = 1;
  }

  if (saldo < 0) {
    ledState = "green_blink"; // Überschuss
  } else {
    ledState = "red_blink";   // Bezug
  }

  // Antwort an den Teilnehmer-ESP zurückschicken
  Serial.print("response, ledState: "); Serial.print(ledState); 
  Serial.print(" freq: "); Serial.print(freq);
  Serial.print(" vZEV: "); Serial.println(saldo);

  StaticJsonDocument<250> resDoc;
  resDoc["state"] = ledState;
  resDoc["freq"] = freq;
  resDoc["vZEV"] = saldo;
  String responseString;
  serializeJson(resDoc, responseString);

  server.send(200, "application/json", responseString);

  // MQTT-Weiterleitung an den jmServer
  // 4 Float-Werte als kompaktes JSON formatieren
  char jsonPayload[128];
  snprintf(jsonPayload, sizeof(jsonPayload), 
          "{\"pi\":%.2f,\"po\":%.2f,\"ei\":%.2f,\"eo\":%.2f}", 
          pi, po, ei, eo);

  // Senden an den jmServer
  String mqttTopicValues = "vzev/teilnehmer/" + id + "/values";
  mqttClient.publish(mqttTopicValues.c_str(), jsonPayload);

  rgbLedWrite(48, 0, 0, 0);  // Aus

}

// falls die meldung nicht von einem espTeilnehmer kommt:
// gleiche prüfung wie im espTeilnehmer
bool plausibleWerte(int teilnehmerIndex, float pi, float po, float ei, float eo) {

  bool plausibel = true;
  // auf plausible werte prüfen
  if (pi < 0){
    Serial.print(" fehler: pi < 0: ");Serial.println(pi);
    plausibel = false;
  }
  if (pi > 50000){
    Serial.print("fehler: po > 50 kW: ");Serial.println(pi);
    plausibel = false;
  }
  if (po < 0){
    Serial.print(" fehler: po < 0: ");Serial.println(po);
    plausibel = false;
  }
  if (po > 50000){
    Serial.print(" fehler: po > 50 kW: ");Serial.println(po);
    plausibel = false;
  }
  // neustart arduino, noch kein zählerstand vorhanden
  if (teilnehmer[teilnehmerIndex].ei == 0) return plausibel;

  // zähler-werte
  int diffEi = ei - teilnehmer[teilnehmerIndex].ei;
  if (diffEi < 0){
    Serial.print(" fehler: diffEi < 0: ");Serial.println(diffEi);
    plausibel = false;
  }
  // zähler-werte
  if (diffEi > 10000){
    Serial.print(" fehler: diffEi > 10 kWh: ");Serial.println(diffEi);
    plausibel = false;
  }
  // zähler-werte
  int diffEo = eo - teilnehmer[teilnehmerIndex].eo ;

  if (diffEo < 0){
    Serial.print(" fehler: diffEo < 0: ");Serial.println(diffEo);
    plausibel = false;
  }
  // zähler-werte
  if (diffEo > 10000){
    Serial.print("fehler: diffEo > 10 kWh: ");Serial.println(diffEo);
    plausibel = false;
  }
  return plausibel;
}


// Hilfsfunktion: Teilnehmer speichern/aktualisieren
void updateTeilnehmerData(String id, float pi, float po, float ei, float eo) {

  // check auf plausible werte
  for (int i = 0; i < teilnehmerCount; i++) {
    if (teilnehmer[i].id == id) {
      unsigned long diffMillis = millis() - teilnehmer[i].lastSeen;
      if (diffMillis < 5000){
        Serial.print("Meldungsabstand zu klein: "); Serial.println(diffMillis);
        return;
      }
      bool plausibel = plausibleWerte(i, pi, po, ei, eo);
      if (plausibel) {
        teilnehmer[i].pi = pi;
        teilnehmer[i].po = po;      
        teilnehmer[i].ei = ei;
        teilnehmer[i].eo = eo;      
        teilnehmer[i].lastSeen = millis();
      }
      return;
    }
  }
  // Neu hinzufügen, falls Platz
  if (teilnehmerCount < maxTeilnehmers) {
    teilnehmer[teilnehmerCount].id = id;
    teilnehmer[teilnehmerCount].pi = pi;
    teilnehmer[teilnehmerCount].po = po;
    teilnehmer[teilnehmerCount].ei = ei;
    teilnehmer[teilnehmerCount].eo = eo;
    teilnehmer[teilnehmerCount].lastSeen = millis();
    teilnehmerCount++;
  }
}

// Hilfsfunktion: Gesamtsaldo berechnen
float calculateTotalBalance() {
  float sum = 0;
  for (int i = 0; i < teilnehmerCount; i++) {
    sum += teilnehmer[i].pi;
    sum -= teilnehmer[i].po;
  }
  return sum;
}