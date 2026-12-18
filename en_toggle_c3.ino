// Soil probe power controller, ESP32-C3 Super Mini.
// GPIO10 drives EN on the boost/buck converter that powers the RS485 soil probes.
// Last state is kept in flash; first boot (or no saved state) = ON so the probes keep reading.
// Home Assistant: MQTT discovery -> device "Soil probe power" (switch + Wi-Fi signal).
//   soil_power/set     ON | OFF        (command)
//   soil_power/state   ON | OFF        (retained)
//   soil_power/status  online | offline (LWT, retained)
// WiFi:   http://en-toggle.local/  (buttons)   /on  /off  /state  (plain text)
// Serial (115200):  1 / 0  set EN on / off    a  auto toggle every 3 s    s  stop    i  status
// WIFI_* and MQTT_* come from secrets.h (not in this repo; see secrets.h.example).
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <PubSubClient.h>
#include <Preferences.h>
#include "secrets.h"

#define MQTT_HOST "192.168.1.40"
#define TOPIC_SET    "soil_power/set"
#define TOPIC_STATE  "soil_power/state"
#define TOPIC_STATUS "soil_power/status"
#define TOPIC_RSSI   "soil_power/rssi"

const int EN_PIN = 10;
const char *HOSTNAME = "en-toggle";

WebServer server(80);
WiFiClient net;
PubSubClient mqtt(net);
Preferences prefs;
bool autoToggle = false;
bool level = true;
unsigned long lastFlip = 0;
unsigned long lastMqttTry = 0;
unsigned long lastRssi = 0;
unsigned long wifiDownSince = 0;

void publishState() {
  if (mqtt.connected()) mqtt.publish(TOPIC_STATE, level ? "ON" : "OFF", true);
}

void setLevel(bool on, bool save = true) {
  level = on;
  digitalWrite(EN_PIN, on ? HIGH : LOW);
  Serial.printf("GPIO%d %s\n", EN_PIN, on ? "HIGH (EN on)" : "LOW (EN off)");
  // Auto toggle is a bench test, so it doesn't wear the flash or move the saved state.
  if (save && prefs.getBool("on", true) != on) prefs.putBool("on", on);
  publishState();
}

const char *stateText() { return level ? "on" : "off"; }

void discovery() {
  const char *dev =
    "\"device\":{\"identifiers\":[\"soil_power\"],\"name\":\"Soil probe power\","
    "\"model\":\"ESP32-C3 Super Mini + boost/buck EN\",\"manufacturer\":\"DIY garden\"}";
  char body[600];
  snprintf(body, sizeof body,
    "{\"name\":\"Power\",\"unique_id\":\"soil_power_en\",\"object_id\":\"soil_probe_power\","
    "\"command_topic\":\"" TOPIC_SET "\",\"state_topic\":\"" TOPIC_STATE "\","
    "\"availability_topic\":\"" TOPIC_STATUS "\",\"icon\":\"mdi:flash\",%s}", dev);
  mqtt.publish("homeassistant/switch/soil_power/en/config", body, true);
  snprintf(body, sizeof body,
    "{\"name\":\"Wi-Fi signal\",\"unique_id\":\"soil_power_rssi\",\"object_id\":\"soil_probe_power_wifi_signal\","
    "\"state_topic\":\"" TOPIC_RSSI "\",\"unit_of_measurement\":\"dBm\",\"device_class\":\"signal_strength\","
    "\"state_class\":\"measurement\",\"entity_category\":\"diagnostic\","
    "\"availability_topic\":\"" TOPIC_STATUS "\",%s}", dev);
  mqtt.publish("homeassistant/sensor/soil_power/rssi/config", body, true);
}

void onMqtt(char *topic, byte *payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim();
  msg.toUpperCase();
  Serial.printf("MQTT %s = %s\n", topic, msg.c_str());
  if (msg == "ON") { autoToggle = false; setLevel(true); }
  else if (msg == "OFF") { autoToggle = false; setLevel(false); }
}

void connectMqtt() {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  if (millis() - lastMqttTry < 5000 && lastMqttTry != 0) return;
  lastMqttTry = millis();
  if (mqtt.connect("soil-power", MQTT_USER, MQTT_PASSWORD, TOPIC_STATUS, 0, true, "offline")) {
    mqtt.publish(TOPIC_STATUS, "online", true);
    discovery();
    mqtt.subscribe(TOPIC_SET);
    publishState();
    Serial.println("MQTT connected");
  } else {
    Serial.printf("MQTT connect failed (%d)\n", mqtt.state());
  }
}

void handleRoot() {
  String page =
    "<!doctype html><meta name=viewport content='width=device-width'>"
    "<title>Soil probe power</title><body style='font-family:sans-serif;text-align:center'>"
    "<h2>Soil probe power: " + String(stateText()) + "</h2>"
    "<form method=post action=/on style='display:inline'><button style='font-size:2em'>On</button></form> "
    "<form method=post action=/off style='display:inline'><button style='font-size:2em'>Off</button></form>"
    "</body>";
  server.send(200, "text/html", page);
}

void handleSet(bool on) {
  autoToggle = false;
  setLevel(on);
  // Browser form posts go back to the page; curl gets plain text.
  if (server.method() == HTTP_POST && server.hasHeader("Referer")) {
    server.sendHeader("Location", "/");
    server.send(303);
  } else {
    server.send(200, "text/plain", stateText());
  }
}

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("WiFi connecting");
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWiFi OK  ip=%s  rssi=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else {
    Serial.printf("\nWiFi FAILED (status %d), will keep retrying\n", WiFi.status());
  }
}

void setup() {
  prefs.begin("soilpower", false);
  level = prefs.getBool("on", true);
  pinMode(EN_PIN, OUTPUT);
  digitalWrite(EN_PIN, level ? HIGH : LOW);
  Serial.begin(115200);
  delay(1500);
  Serial.printf("soil probe power starting, EN %s (saved state)\n", stateText());

  connectWifi();
  WiFi.setAutoReconnect(true);
  MDNS.begin(HOSTNAME);
  MDNS.addService("http", "tcp", 80);

  mqtt.setServer(MQTT_HOST, 1883);
  mqtt.setBufferSize(1024);
  mqtt.setCallback(onMqtt);
  connectMqtt();

  const char *headers[] = {"Referer"};
  server.collectHeaders(headers, 1);
  server.on("/", handleRoot);
  server.on("/on", [] { handleSet(true); });
  server.on("/off", [] { handleSet(false); });
  server.on("/state", [] { server.send(200, "text/plain", stateText()); });
  server.begin();
  Serial.println("ready: http://en-toggle.local/  serial: 1, 0, a, s, i");
}

void loop() {
  server.handleClient();
  connectMqtt();
  mqtt.loop();

  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "1") { autoToggle = false; setLevel(true); }
    else if (cmd == "0") { autoToggle = false; setLevel(false); }
    else if (cmd == "a") { autoToggle = true; lastFlip = millis(); Serial.println("auto toggle on"); }
    else if (cmd == "s") { autoToggle = false; Serial.println("auto toggle off"); }
    else if (cmd == "i") {
      Serial.printf("wifi=%s ip=%s rssi=%d mqtt=%s en=%s\n",
                    WiFi.status() == WL_CONNECTED ? "up" : "down",
                    WiFi.localIP().toString().c_str(), WiFi.RSSI(),
                    mqtt.connected() ? "up" : "down", stateText());
    }
  }

  if (autoToggle && millis() - lastFlip >= 3000) {
    lastFlip = millis();
    setLevel(!level, false);
  }

  // Auto-reconnect only covers drops after a successful join, so restart the join
  // ourselves every 30 s while Wi-Fi is down.
  if (WiFi.status() == WL_CONNECTED) {
    wifiDownSince = 0;
  } else if (wifiDownSince == 0) {
    wifiDownSince = millis();
  } else if (millis() - wifiDownSince >= 30000) {
    Serial.printf("WiFi down (status %d), rejoining\n", WiFi.status());
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    wifiDownSince = millis();
  }

  if (mqtt.connected() && millis() - lastRssi >= 60000) {
    lastRssi = millis();
    mqtt.publish(TOPIC_RSSI, String(WiFi.RSSI()).c_str(), true);
  }
}
