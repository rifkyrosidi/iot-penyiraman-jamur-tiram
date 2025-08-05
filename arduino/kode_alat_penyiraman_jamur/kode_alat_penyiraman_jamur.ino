#include <WiFiManager.h>
#include <DHT.h>
#include <time.h>
#include <WebServer.h>
#include <Firebase_ESP_Client.h>

// Firebase setup
#define API_KEY "AIzaSyCtV4taj9jDIY31GtedIWmS9z5zP8JPmmY"
#define DATABASE_URL "https://rifky-ea47a-default-rtdb.firebaseio.com/"

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// DHT22 setup
#define DHTPIN 23
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// Relay pin
const int fanRelayPin = 32;
const int pumpRelayPin = 33;

// Ambang suhu untuk kipas
float humThreshold = 70.0;

// Jadwal pompa
const int pumpStartHour1 =17;
const int pumpStartMinute1 = 42;
const int pumpEndMinute1 = 43;
const int pumpStartHour2 = 16;
const int pumpStartMinute2 = 17;
const int pumpEndMinute2 = 21;

// Web Server
WebServer server(80);

// Variabel
bool pumpShouldRun = false;
float temperature = 0.0;
float humidity = 0.0;

void handleRoot() {
  struct tm timeinfo;
  getLocalTime(&timeinfo);

  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1'><title>ESP32 Monitor</title></head><body>";
  html += "<h2>ESP32 Environment Monitor</h2>";
  html += "<p><strong>Time:</strong> " + String(timeinfo.tm_hour) + ":" + String(timeinfo.tm_min) + "</p>";
  html += "<p><strong>Temperature:</strong> " + String(temperature) + " &deg;C</p>";
  html += "<p><strong>Humidity:</strong> " + String(humidity) + " %</p>";
  html += "<p><strong>Fan Status:</strong> " + String(digitalRead(fanRelayPin) == LOW ? "ON" : "OFF") + "</p>";
  html += "<p><strong>Pump Status:</strong> " + String(digitalRead(pumpRelayPin) == LOW ? "ON" : "OFF") + "</p>";
  html += "</body></html>";
  server.send(200, "text/html", html);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Setup pin relay
  pinMode(fanRelayPin, OUTPUT);
  pinMode(pumpRelayPin, OUTPUT);
  digitalWrite(fanRelayPin, HIGH);
  digitalWrite(pumpRelayPin, HIGH);

  dht.begin();

  // WiFiManager
  WiFiManager wm;
  bool res = wm.autoConnect("ESP32-Setup"); // AP SSID: ESP32-Setup

  if (!res) {
    Serial.println("Failed to connect to WiFi. Rebooting...");
    ESP.restart();
  }

  Serial.println("WiFi connected: " + WiFi.localIP().toString());

  // NTP waktu (WIB)
  configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");
  struct tm timeinfo;
  while (!getLocalTime(&timeinfo)) {
    Serial.print(".");
    delay(1000);
  }
  Serial.println("NTP time synced!");

  // Firebase
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

    // Start anonymous sign-in
  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase anonymous sign-in successful");
  } else {
    Serial.printf("Firebase sign-up error: %s\n", config.signer.signupError.message.c_str());
  }
  
  // Web server
  server.on("/", handleRoot);
  server.begin();
}

void loop() {
  server.handleClient();

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    Serial.println("Waktu gagal diambil");
    return;
  }

  int currentHour = timeinfo.tm_hour;
  int currentMinute = timeinfo.tm_min;
  int currentMinutes = currentHour * 60 + currentMinute;

  temperature = dht.readTemperature();
  humidity = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("Gagal baca DHT");
    return;
  }

  Serial.printf("Time: %02d:%02d | Temp: %.1f°C | Humidity: %.1f%%\n", currentHour, currentMinute, temperature, humidity);

  if (Firebase.RTDB.getString(&fbdo, "/Fan")) {
    String fan = fbdo.stringData();
    if (fan == "ON" && digitalRead(pumpRelayPin) == HIGH) {
      digitalWrite(fanRelayPin, LOW); 
      Firebase.RTDB.setString(&fbdo, "/statusFan", "ON");
      Serial.println("Fan dinyalakan melalui Firebase");
    }
  // Kipas otomatis
  if (humidity < humThreshold && digitalRead(fanRelayPin) == HIGH) {
    digitalWrite(fanRelayPin, LOW); // ON
    Firebase.RTDB.setString(&fbdo, "/statusFan", "ON");
    Serial.println("Kipas ON");
  } else if (humidity >= humThreshold && fan == "OFF") {
    digitalWrite(fanRelayPin, HIGH); // OFF
    Firebase.RTDB.setString(&fbdo, "/statusFan", "OFF");
    Serial.println("Kipas OFF");
  }
  }
  // Jadwal pompa
  int start1 = pumpStartHour1 * 60 + pumpStartMinute1;
  int end1 = pumpStartHour1 * 60 + pumpEndMinute1;
  int start2 = pumpStartHour2 * 60 + pumpStartMinute2;
  int end2 = pumpStartHour2 * 60 + pumpEndMinute2;

  pumpShouldRun = (currentMinutes >= start1 && currentMinutes < end1) ||
                  (currentMinutes >= start2 && currentMinutes < end2);
// Membaca nilai dari Firebase
  if (Firebase.RTDB.getString(&fbdo, "/Pump")) {
    String pumpStatus = fbdo.stringData();
    if (pumpStatus == "ON" && digitalRead(pumpRelayPin) == HIGH) {
      digitalWrite(pumpRelayPin, LOW); // Menyalakan pompa
      Firebase.RTDB.setString(&fbdo, "/statusPompa", "ON");
      Serial.println("Pompa dinyalakan melalui Firebase");
    }
  if (pumpShouldRun) {
    digitalWrite(pumpRelayPin, LOW);
    Firebase.RTDB.setString(&fbdo, "/statusPompa", "ON");
    Serial.println("Pompa ON by schedule");
    } else if (!pumpShouldRun && pumpStatus == "OFF" ) {
      digitalWrite(pumpRelayPin, HIGH);
      Firebase.RTDB.setString(&fbdo, "/statusPompa", "OFF");
      Serial.println("Pompa OFF");
    } else {
      Serial.print("Gagal membaca status pompa: ");
      Serial.println(fbdo.errorReason());
    }
  }
  // Kirim ke Firebase dengan cek
  if (Firebase.RTDB.setFloat(&fbdo, "/Temperature", temperature)) {
    Serial.println("Suhu terkirim ke Firebase");
  } else {
    Serial.print("Gagal kirim Suhu: ");
    Serial.println(fbdo.errorReason());
  }

  if (Firebase.RTDB.setFloat(&fbdo, "/Humidity", humidity)) {
    Serial.println("Kelembapan terkirim ke Firebase");
  } else {
    Serial.print("Gagal kirim Kelembapan: ");
    Serial.println(fbdo.errorReason());
  }

  delay(2000);
}