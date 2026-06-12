#define USE_US_TIMER
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Servo.h>

// Wi-Fi settings
const char* WIFI_SSID     = "EdNet";
const char* WIFI_PASSWORD = "Huawei@123";

// MQTT settings
const char* MQTT_SERVER = "157.173.101.159";
const uint16_t MQTT_PORT = 1883;
const char* MQTT_TOPIC  = "vision/teamalpha/servo"; // private — isolated from other teams
char MQTT_CLIENT_ID[32];                             // built from chip ID in setup()

// Servo configuration
const uint8_t SERVO_PIN        = 14;  // D5
const int SERVO_MIN_ANGLE      = 0;
const int SERVO_MAX_ANGLE      = 180;
const int SERVO_CENTER_ANGLE   = 90;
const int TRACK_STEP           = 3;   // degrees per tick while tracking
const int SEARCH_STEP          = 4;   // degrees per tick while searching
const unsigned long TRACK_INTERVAL_MS  = 30;   // ms between tracking steps
const unsigned long SEARCH_INTERVAL_MS = 50;   // ms between search steps
const unsigned long COMMAND_TIMEOUT_MS = 600;  // idle if no command received

const bool REVERSE_SERVO = true;

// Reconnection timing
const unsigned long WIFI_RETRY_MS  = 20000;  // re-attempt WiFi every 20 s if down
const unsigned long MQTT_RETRY_MS  =  5000;  // re-attempt MQTT every 5 s if down

enum MovementCommand { CMD_IDLE, CMD_LEFT, CMD_RIGHT, CMD_CENTER, CMD_SEARCH };

WiFiClient   wifiClient;
PubSubClient mqttClient(wifiClient);
Servo        panServo;

MovementCommand currentCommand    = CMD_IDLE;
int             servoAngle        = SERVO_CENTER_ANGLE;
int             sweepDirection    = 1;
unsigned long   lastMoveAt        = 0;
unsigned long   lastMqttRetry     = 0;
unsigned long   lastWifiRetry     = 0;
unsigned long   lastCommandAt     = 0;

// ---------------------------------------------------------------
// Servo helpers
// ---------------------------------------------------------------
void setServoAngle(int angle) {
  angle = constrain(angle, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
  servoAngle = angle;
  panServo.write(servoAngle);
}

void applyTrackingStep(int logicalDirection) {
  int dir = REVERSE_SERVO ? -logicalDirection : logicalDirection;
  setServoAngle(servoAngle + dir * TRACK_STEP);
}

// ---------------------------------------------------------------
// Command parser — accepts all known vocabulary on the shared topic
// ---------------------------------------------------------------
MovementCommand parseCommand(const String& raw) {
  String msg = raw;
  msg.trim();
  msg.toUpperCase();
  if (msg.startsWith("CMD_")) msg = msg.substring(4);

  if (msg == "LEFT")                        return CMD_LEFT;
  if (msg == "RIGHT")                       return CMD_RIGHT;
  if (msg == "CENTER" || msg == "CENTERED") return CMD_CENTER;
  if (msg == "SEARCH" || msg == "SCAN")     return CMD_SEARCH;
  if (msg == "OUT_OF_FRAME")                return CMD_SEARCH;
  if (msg == "IDLE")                        return CMD_IDLE;
  return CMD_IDLE;  // truly unknown — treated as idle
}

// ---------------------------------------------------------------
// MQTT callback
// ---------------------------------------------------------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String message;
  message.reserve(length);
  for (unsigned int i = 0; i < length; i++) message += (char)payload[i];

  MovementCommand parsed = parseCommand(message);
  currentCommand = parsed;
  lastCommandAt  = millis();

  Serial.print("[MQTT] Received: ");
  Serial.println(message);
}

// ---------------------------------------------------------------
// Serial monitor manual override
// ---------------------------------------------------------------
void handleSerial() {
  if (!Serial.available()) return;
  String input = Serial.readStringUntil('\n');
  input.trim();
  if (input.length() == 0) return;

  MovementCommand cmd = parseCommand(input);
  currentCommand = cmd;
  lastCommandAt  = millis();
  Serial.print("[SERIAL] Executing: ");
  Serial.println(input);
}

// ---------------------------------------------------------------
// Non-blocking WiFi management
// ---------------------------------------------------------------
void manageWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  unsigned long now = millis();
  // Initiate a fresh connection attempt every WIFI_RETRY_MS
  if (now - lastWifiRetry < WIFI_RETRY_MS) return;
  lastWifiRetry = now;

  Serial.println("[WiFi] Reconnecting...");
  WiFi.disconnect(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

// ---------------------------------------------------------------
// Non-blocking MQTT management
// ---------------------------------------------------------------
void manageMQTT() {
  if (mqttClient.connected()) return;
  if (WiFi.status() != WL_CONNECTED) return;  // no point trying without WiFi

  unsigned long now = millis();
  if (now - lastMqttRetry < MQTT_RETRY_MS) return;
  lastMqttRetry = now;

  Serial.print("[MQTT] Connecting...");
  if (mqttClient.connect(MQTT_CLIENT_ID)) {
    Serial.println(" Connected");
    mqttClient.subscribe(MQTT_TOPIC, 1);  // QoS 1 for reliability
  } else {
    Serial.print(" Failed, rc=");
    Serial.println(mqttClient.state());
  }
}

// ---------------------------------------------------------------
// Servo state machine
// ---------------------------------------------------------------
void handleServo() {
  unsigned long now = millis();

  if ((now - lastCommandAt) > COMMAND_TIMEOUT_MS) {
    currentCommand = CMD_IDLE;
  }

  switch (currentCommand) {
    case CMD_CENTER:
      setServoAngle(SERVO_CENTER_ANGLE);
      currentCommand = CMD_IDLE;
      break;

    case CMD_SEARCH:
      if (now - lastMoveAt < SEARCH_INTERVAL_MS) break;
      lastMoveAt = now;
      setServoAngle(servoAngle + sweepDirection * SEARCH_STEP);
      if (servoAngle >= SERVO_MAX_ANGLE) sweepDirection = -1;
      if (servoAngle <= SERVO_MIN_ANGLE) sweepDirection =  1;
      break;

    case CMD_LEFT:
    case CMD_RIGHT:
      if (now - lastMoveAt < TRACK_INTERVAL_MS) break;
      lastMoveAt = now;
      if (currentCommand == CMD_LEFT)  applyTrackingStep(-1);
      else                             applyTrackingStep( 1);
      break;

    default:
      break;
  }
}

// ---------------------------------------------------------------
// Setup
// ---------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println("\n[SYS] Team Alpha Face-Servo Initializing...");

  // Unique client ID prevents broker kicking duplicate connections
  snprintf(MQTT_CLIENT_ID, sizeof(MQTT_CLIENT_ID), "alpha-servo-%08X", ESP.getChipId());
  Serial.print("[SYS] Client ID : ");
  Serial.println(MQTT_CLIENT_ID);
  Serial.print("[SYS] Topic     : ");
  Serial.println(MQTT_TOPIC);

  // WiFi — autoReconnect handles brief drops; persistent(false) avoids flash wear
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("[WiFi] Connecting");
  unsigned long t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 15000) {
    delay(400);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[WiFi] Connected — IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[WiFi] Initial connect failed — will retry in loop");
  }

  panServo.attach(SERVO_PIN);
  setServoAngle(SERVO_CENTER_ANGLE);

  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setKeepAlive(10);
  mqttClient.setSocketTimeout(5);
  mqttClient.setCallback(mqttCallback);

  lastCommandAt = millis();
  lastWifiRetry = millis();
  lastMqttRetry = 0;  // attempt MQTT immediately after setup
}

// ---------------------------------------------------------------
// Loop
// ---------------------------------------------------------------
void loop() {
  manageWiFi();
  manageMQTT();
  mqttClient.loop();
  handleSerial();
  handleServo();
  yield();
}
