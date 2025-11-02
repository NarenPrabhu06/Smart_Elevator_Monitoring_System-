#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <HX711.h>
#include <WiFi.h>
#include <WebServer.h>

// === LCD ===
LiquidCrystal_I2C lcd(0x27, 16, 2);

// === PINS ===
#define TRIG_PIN    5
#define ECHO_PIN    18
#define MQ135_PIN   34
#define HX711_DOUT  15
#define HX711_SCK   2
#define IR_PIN      19
#define DHT_PIN     14
#define BUZZER_PIN  25  // +ve to GPIO25, -ve to GND

// === SENSORS ===
DHT dht(DHT_PIN, DHT22);
HX711 scale;

// === CALIBRATION FACTOR ===
const float CALIBRATION_FACTOR = 420.0;

// === Wi-Fi Credentials ===
const char* ssid = "sundar";
const char* password = "12345678";

// === VARIABLES ===
float distanceVal = 0, temperature = 0, weight = 0;
int airQuality = 0;
bool doorOpen = false;
String floorLabel = "Unknown";

// === WEB SERVER ===
WebServer server(80);

// === Function Prototypes ===
float readUltrasonic();
bool initHX711();
void updateLCD();
void handleRoot();
void checkAlertConditions();

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.backlight();
  lcd.print("Initializing...");
  delay(1000);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(IR_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  dht.begin();
  initHX711();

  lcd.clear();
  lcd.print("WiFi Connecting");
  WiFi.begin(ssid, password);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500);
    lcd.print(".");
    retry++;
  }

  lcd.clear();
  if (WiFi.status() == WL_CONNECTED) {
    lcd.print("WiFi Connected");
    Serial.print("ESP32 IP: ");
    Serial.println(WiFi.localIP());
  } else {
    lcd.print("WiFi Failed");
  }

  delay(1000);
  lcd.clear();

  server.on("/", handleRoot);
  server.begin();
}

void loop() {
  static unsigned long lastRead = 0;
  static unsigned long lastLCD = 0;

  server.handleClient();

  if (millis() - lastRead > 2000) {
    lastRead = millis();

    distanceVal = readUltrasonic();
    airQuality = analogRead(MQ135_PIN);
    weight = (scale.is_ready()) ? scale.get_units(5) : 0.0;
    doorOpen = (digitalRead(IR_PIN) == HIGH);
    temperature = dht.readTemperature();

    if (distanceVal <= 33) floorLabel = "G Floor";
    else if (distanceVal <= 67) floorLabel = "1st Floor";
    else floorLabel = "2nd Floor";

    checkAlertConditions();
  }

  if (millis() - lastLCD > 2500) {
    lastLCD = millis();
    updateLCD();
  }
}

bool initHX711() {
  scale.begin(HX711_DOUT, HX711_SCK);
  unsigned long start = millis();
  while (!scale.is_ready()) {
    if (millis() - start > 3000) {
      Serial.println("[HX711] Not Ready!");
      return false;
    }
    delay(10);
  }
  scale.set_scale(CALIBRATION_FACTOR);
  scale.tare();
  Serial.println("[HX711] Ready!");
  return true;
}

float readUltrasonic() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  return (duration > 0) ? duration * 0.034 / 2.0 : 0.0;
}

void checkAlertConditions() {
  bool tempAlert = temperature >= 50;
  bool airAlert = airQuality > 1500;

  if (tempAlert || airAlert) {
    digitalWrite(BUZZER_PIN, HIGH);
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// === HTML DASHBOARD ===
void handleRoot() {
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html>
  <head>
    <title>I-Li Smart Monitor</title>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <style>
      body {
        font-family: 'Poppins', sans-serif;
        text-align: center;
        background: linear-gradient(to right, #e0f7fa, #f1f8e9);
        color: #002b5c;
        margin: 0;
      }
      h1 {
        background: #0056b3;
        color: white;
        padding: 15px;
        margin: 0;
      }
      .grid {
        display: flex;
        flex-wrap: wrap;
        justify-content: center;
        gap: 20px;
        margin-top: 20px;
      }
      .card {
        background: white;
        border-radius: 15px;
        box-shadow: 0 4px 15px rgba(0,0,0,0.1);
        padding: 15px;
        width: 180px;
        transition: 0.3s;
      }
      .label { font-size: 14px; color: #444; }
      .value { font-size: 22px; font-weight: bold; color: #007bff; }
      #alertBox {
        margin-top: 15px;
        padding: 10px;
        font-weight: bold;
        font-size: 18px;
        border-radius: 8px;
        width: 80%;
        margin-left: auto;
        margin-right: auto;
      }
      .arrow-box {
        position: relative;
        height: 15px;
        width: 100%;
        background: linear-gradient(to right, green, yellow, orange, red);
        border-radius: 10px;
      }
      .arrow {
        position: absolute;
        top: -5px;
        width: 0;
        height: 0;
        border-left: 6px solid transparent;
        border-right: 6px solid transparent;
        border-bottom: 10px solid black;
        transition: left 0.5s ease;
      }
      #tempBar {
        height: 15px;
        width: 100%;
        border-radius: 10px;
        background: linear-gradient(to right, green, yellow, orange, red);
      }
      #tempIndicator {
        height: 15px;
        width: 0%;
        background: rgba(0,0,0,0.2);
        border-radius: 10px;
      }
      #last { margin-top: 20px; font-size: 13px; color: #333; }
    </style>
  </head>
  <body>
    <h1>I-Li Smart Monitor Dashboard</h1>
    <div id='alertBox'></div>

    <div class='grid'>
      <div class='card'><div class='label'>Distance</div><div class='value'>%DIST%</div></div>

      <div class='card'>
        <div class='label'>Air Quality</div>
        <div class='value' id='airText'>%AIR%</div>
        <div class='arrow-box'><div class='arrow' id='airArrow'></div></div>
      </div>

      <div class='card'><div class='label'>Weight</div><div class='value'>%WEIGHT%</div></div>

      <div class='card'>
        <div class='label'>Temperature</div>
        <div class='value' id='tempText'>%TEMP%</div>
        <div id='tempBar'><div id='tempIndicator'></div></div>
      </div>

      <div class='card'><div class='label'>Door</div><div class='value'>%DOOR%</div></div>
      <div class='card'><div class='label'>Floor</div><div class='value'>%FLOOR%</div></div>
    </div>

    <div id='last'>Last Updated: %TIME%</div>

    <script>
      const airValue = parseFloat("%AIR%");
      const tempValue = parseFloat("%TEMP%");
      let airStatus = '';
      let tempStatus = '';
      let alertBox = document.getElementById('alertBox');

      if (airValue < 1000) airStatus = 'Good';
      else if (airValue < 1500) airStatus = 'Medium';
      else airStatus = 'Hazardous';

      if (tempValue >= 50) tempStatus = 'Danger Overheat';
      else tempStatus = 'Normal';

      const airArrow = document.getElementById('airArrow');
      const airPos = Math.min(100, airValue / 20);
      airArrow.style.left = airPos + '%';

      const tempIndicator = document.getElementById('tempIndicator');
      const tempPercent = Math.min(100, (tempValue / 100) * 100);
      tempIndicator.style.width = tempPercent + '%';

      document.getElementById('airText').innerHTML = airValue + ' (' + airStatus + ')';
      document.getElementById('tempText').innerHTML = tempValue + ' C (' + tempStatus + ')';

      if (airStatus === 'Hazardous' || tempStatus === 'Danger Overheat') {
        alertBox.style.background = '#ff4d4d';
        alertBox.style.color = 'white';
        alertBox.innerHTML = 'ALERT: Unsafe condition detected!';
      } else {
        alertBox.style.background = '#4CAF50';
        alertBox.style.color = 'white';
        alertBox.innerHTML = 'All systems normal';
      }

      setTimeout(()=>{location.reload()},2000);
    </script>
  </body>
  </html>
  )rawliteral";

  html.replace("%DIST%", String(distanceVal, 1) + " cm");
  html.replace("%AIR%", String(airQuality));
  html.replace("%WEIGHT%", String(weight, 2) + " kg");
  html.replace("%TEMP%", String(temperature, 1));
  html.replace("%DOOR%", doorOpen ? "OPEN" : "CLOSED");
  html.replace("%FLOOR%", floorLabel);
  html.replace("%TIME%", String(millis() / 1000) + "s");

  server.send(200, "text/html", html);
}

void updateLCD() {
  static int screen = 0;
  lcd.clear();
  lcd.setCursor(0, 0);

  switch (screen) {
    case 0:
      lcd.print("Dist:");
      lcd.print(distanceVal, 1);
      lcd.print("cm");
      lcd.setCursor(0, 1);
      lcd.print(floorLabel);
      break;
    case 1:
      lcd.print("Air:");
      lcd.print(airQuality);
      lcd.setCursor(0, 1);
      lcd.print("Temp:");
      lcd.print(temperature, 1);
      lcd.print("C");
      break;
    case 2:
      lcd.print("Wt:");
      lcd.print(weight, 2);
      lcd.setCursor(0, 1);
      lcd.print("Door:");
      lcd.print(doorOpen ? "OPEN" : "CLOSED");
      break;
    case 3:
      lcd.print("WiFi:");
      lcd.setCursor(0, 1);
      lcd.print(WiFi.localIP());
      break;
  }

  screen = (screen + 1) % 4;
}



