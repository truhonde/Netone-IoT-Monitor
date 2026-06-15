/*
 * ============================================================
 * IoT-Based Environmental and Safety Monitoring & Control System
 * NetOne Cellular (Pvt) Ltd - Harare, Zimbabwe
 * Author: Tinashe Ruhonde (R231643Y)
 * Platform: ESP32-WROOM-32
 * Framework: Arduino / PlatformIO
 * ============================================================
 *
 * HARDWARE CONNECTIONS:
 * DHT22        -> GPIO 4
 * MQ-2         -> GPIO 34 (ADC)
 * MQ-6         -> GPIO 35 (ADC)
 * Flame Sensor -> GPIO 27
 * Cooling Fan  -> GPIO 26 (via NPN transistor)
 * Exhaust Fan  -> GPIO 25 (via NPN transistor)
 * Buzzer/Alarm -> GPIO 33 (via NPN transistor)
 * Green LED    -> GPIO 32
 * Amber LED    -> GPIO 19
 * Red LED      -> GPIO 18
 * ============================================================
 */

#define BLYNK_TEMPLATE_ID "TMPL2oN79Uz6d"
#define BLYNK_TEMPLATE_NAME "NetOne IoT Monitor"
#define BLYNK_AUTH_TOKEN "IyfvAbBaIHOZnkQOwKpIhw7LpI8qZ9RH"

#define BLYNK_PRINT Serial
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <DHT.h>

char ssid[] = "Fashionforward";
char pass[] = "28455inaa";

#define DHT_PIN        4
#define DHT_TYPE       DHT22
#define MQ2_PIN        34
#define MQ6_PIN        35
#define FLAME_PIN      27
#define COOLING_FAN    26
#define EXHAUST_FAN    25
#define BUZZER         33
#define LED_GREEN      32
#define LED_AMBER      19
#define LED_RED        18

#define V_TEMP         V0
#define V_HUMIDITY     V1
#define V_MQ2          V2
#define V_MQ6          V3
#define V_FLAME        V4
#define V_COOLING_FAN  V5
#define V_EXHAUST_FAN  V6
#define V_ALARM        V7
#define V_ALERT_MSG    V8

#define TEMP_WARNING       35.0
#define TEMP_CRITICAL      45.0
#define HUMIDITY_WARNING   70.0
#define HUMIDITY_CRITICAL  85.0
#define MQ2_WARNING        400
#define MQ2_CRITICAL       700
#define MQ6_WARNING        400
#define MQ6_CRITICAL       700

#define SENSOR_INTERVAL    2000
#define LEVEL2_DELAY       300000
#define LEVEL3_DELAY       600000

DHT dht(DHT_PIN, DHT_TYPE);
BlynkTimer timer;

float temperature   = 0;
float humidity      = 0;
int   mq2Value      = 0;
int   mq6Value      = 0;
bool  flameDetected = false;

bool  alertActive   = false;
bool  level1Sent    = false;
bool  level2Sent    = false;
bool  level3Sent    = false;
unsigned long alertStartTime = 0;

bool  manualCoolingFan = false;
bool  manualExhaustFan = false;
bool  manualAlarm      = false;

bool  mqWarmedUp = false;
unsigned long startTime;

BLYNK_WRITE(V_COOLING_FAN) {
  manualCoolingFan = param.asInt();
  if (manualCoolingFan) {
    digitalWrite(COOLING_FAN, HIGH);
  } else {
    digitalWrite(COOLING_FAN, LOW);
  }
}

BLYNK_WRITE(V_EXHAUST_FAN) {
  manualExhaustFan = param.asInt();
  if (manualExhaustFan) {
    digitalWrite(EXHAUST_FAN, HIGH);
  } else {
    digitalWrite(EXHAUST_FAN, LOW);
  }
}

BLYNK_WRITE(V_ALARM) {
  manualAlarm = param.asInt();
  if (manualAlarm) {
    digitalWrite(BUZZER, HIGH);
  } else {
    digitalWrite(BUZZER, LOW);
    alertActive = false;
    level1Sent  = false;
    level2Sent  = false;
    level3Sent  = false;
  }
}

void readSensors() {
  if (!mqWarmedUp) {
    if (millis() - startTime >= 120000) {
      mqWarmedUp = true;
      Serial.println("MQ sensors warmed up!");
    } else {
      Serial.println("Warming up MQ sensors...");
      return;
    }
  }

  float newTemp = dht.readTemperature();
  float newHum  = dht.readHumidity();

  if (!isnan(newTemp)) temperature = newTemp;
  if (!isnan(newHum))  humidity    = newHum;

  mq2Value      = map(analogRead(MQ2_PIN),  0, 4095, 0, 1000);
  mq6Value      = map(analogRead(MQ6_PIN),  0, 4095, 0, 1000);
  flameDetected = (digitalRead(FLAME_PIN) == LOW);

  Serial.println("=== Sensor Readings ===");
  Serial.print("Temp: ");     Serial.print(temperature); Serial.println(" C");
  Serial.print("Humidity: "); Serial.print(humidity);    Serial.println(" %");
  Serial.print("MQ-2: ");     Serial.print(mq2Value);    Serial.println(" ppm");
  Serial.print("MQ-6 LPG: "); Serial.print(mq6Value);    Serial.println(" ppm");
  Serial.print("Flame: ");    Serial.println(flameDetected ? "DETECTED" : "None");
}

void evaluateThresholds() {
  bool coolingNeeded  = false;
  bool exhaustNeeded  = false;
  bool alarmNeeded    = false;
  bool newAlert       = false;
  String alertMessage = "";

  // Temperature
  if (temperature >= TEMP_CRITICAL) {
    coolingNeeded = true; alarmNeeded = true;
    newAlert = true; alertMessage = "CRITICAL: Temperature " + String(temperature) + "C";
  } else if (temperature >= TEMP_WARNING) {
    coolingNeeded = true;
    newAlert = true; alertMessage = "WARNING: Temperature " + String(temperature) + "C";
  }

  // Humidity
  if (humidity >= HUMIDITY_CRITICAL) {
    newAlert = true; alertMessage = "CRITICAL: Humidity " + String(humidity) + "%";
  } else if (humidity >= HUMIDITY_WARNING) {
    newAlert = true; alertMessage = "WARNING: Humidity " + String(humidity) + "%";
  }

  // MQ-2 Smoke/Gas
  if (mq2Value >= MQ2_CRITICAL) {
    exhaustNeeded = true; alarmNeeded = true;
    newAlert = true; alertMessage = "CRITICAL: Smoke/Gas " + String(mq2Value) + "ppm";
  } else if (mq2Value >= MQ2_WARNING) {
    exhaustNeeded = true;
    newAlert = true; alertMessage = "WARNING: Smoke/Gas " + String(mq2Value) + "ppm";
  }

  // MQ-6 LPG
  if (mq6Value >= MQ6_CRITICAL) {
    exhaustNeeded = true; alarmNeeded = true;
    newAlert = true; alertMessage = "CRITICAL: LPG Gas " + String(mq6Value) + "ppm";
  } else if (mq6Value >= MQ6_WARNING) {
    exhaustNeeded = true;
    newAlert = true; alertMessage = "WARNING: LPG Gas " + String(mq6Value) + "ppm";
  }

  // Flame
  if (flameDetected) {
    alarmNeeded = true;
    newAlert = true; alertMessage = "CRITICAL: Flame detected!";
  }

  // Actuator control
  if (!manualCoolingFan) {
    digitalWrite(COOLING_FAN, coolingNeeded ? HIGH : LOW);
    Blynk.virtualWrite(V_COOLING_FAN, coolingNeeded ? 1 : 0);
  }
]
  if (!manualExhaustFan) {
    digitalWrite(EXHAUST_FAN, exhaustNeeded ? HIGH : LOW);
    Blynk.virtualWrite(V_EXHAUST_FAN, exhaustNeeded ? 1 : 0);
  }

  if (!manualAlarm) {
    digitalWrite(BUZZER, alarmNeeded ? HIGH : LOW);
   Blynk.virtualWrite(V_ALARM, alarmNeeded ? 1 : 0);
  }

  // LED indicators
  if (alarmNeeded) {
    digitalWrite(LED_RED, HIGH); digitalWrite(LED_AMBER, LOW); digitalWrite(LED_GREEN, LOW);
  } else if (newAlert) {
    digitalWrite(LED_RED, LOW); digitalWrite(LED_AMBER, HIGH); digitalWrite(LED_GREEN, LOW);
  } else {
    digitalWrite(LED_RED, LOW); digitalWrite(LED_AMBER, LOW); digitalWrite(LED_GREEN, HIGH);
  }

  // Escalation logic
  if (newAlert && !alertActive) {
    alertActive    = true;
    alertStartTime = millis();
    level1Sent     = false;
    level2Sent     = false;
    level3Sent     = false;
  }

  if (alertActive) {
    unsigned long elapsed = millis() - alertStartTime;

    if (!level1Sent) {
      Blynk.logEvent("hazard_alert", alertMessage);
      Blynk.virtualWrite(V_ALERT_MSG, "ALERT: " + alertMessage);
      Serial.println("LEVEL 1 ALERT: " + alertMessage);
      level1Sent = true;
    }

    if (!level2Sent && elapsed >= LEVEL2_DELAY) {
      Blynk.logEvent("escalation_level2", "UNACKNOWLEDGED: " + alertMessage);
      Blynk.virtualWrite(V_ALERT_MSG, "ESCALATION L2: " + alertMessage);
      Serial.println("LEVEL 2 ESCALATION: " + alertMessage);
      level2Sent = true;
    }

    if (!level3Sent && elapsed >= LEVEL3_DELAY) {
      Blynk.logEvent("escalation_level3", "URGENT: " + alertMessage);
      Blynk.virtualWrite(V_ALERT_MSG, "ESCALATION L3 URGENT: " + alertMessage);
      Serial.println("LEVEL 3 ESCALATION: " + alertMessage);
      level3Sent = true;
    }
  }

  if (!newAlert && alertActive) {
    alertActive = false;
    level1Sent  = false;
    level2Sent  = false;
    level3Sent  = false;
    Blynk.virtualWrite(V_ALERT_MSG, "All clear - conditions normal");
    Serial.println("All clear - alert reset");
  }
}

void sendToBlynk() {
  Blynk.virtualWrite(V_TEMP,     temperature);
  Blynk.virtualWrite(V_HUMIDITY, humidity);
  Blynk.virtualWrite(V_MQ2,      mq2Value);
  Blynk.virtualWrite(V_MQ6,      mq6Value);
  Blynk.virtualWrite(V_FLAME,    flameDetected ? 1 : 0);
}

void monitoringLoop() {
  readSensors();
  evaluateThresholds();
  sendToBlynk();
}

void setup() {
  Serial.begin(115200);
  startTime = millis();

  pinMode(FLAME_PIN,   INPUT);
  pinMode(COOLING_FAN, OUTPUT);
  pinMode(EXHAUST_FAN, OUTPUT);
  pinMode(BUZZER,      OUTPUT);
  pinMode(LED_GREEN,   OUTPUT);
  pinMode(LED_AMBER,   OUTPUT);
  pinMode(LED_RED,     OUTPUT);

  digitalWrite(COOLING_FAN, LOW);
  digitalWrite(EXHAUST_FAN, LOW);
  digitalWrite(BUZZER,      LOW);
  digitalWrite(LED_GREEN,   LOW);
  digitalWrite(LED_AMBER,   LOW);
  digitalWrite(LED_RED,     LOW);

  dht.begin();
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  digitalWrite(LED_GREEN, HIGH);
  timer.setInterval(SENSOR_INTERVAL, monitoringLoop);

  Serial.println("System initialised - warming up MQ sensors...");
 

}

void loop() {
  Blynk.run();
  timer.run();
}


