#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

Preferences prefs;
WebServer server(80);

// Relay/watchdog settings
const uint8_t relayPin = 16;
const uint8_t resetButtonPin = 22; 
const uint8_t ledPin = 23; 

// pin 23 also connected to onboard Red LED.


uint8_t maxDailyResets = 3;
uint8_t maxFailures = 3;
uint16_t relayDelay = 5000;
uint32_t checkInterval = 30000;


uint8_t failCount = 0, resetCount = 0;
unsigned long* lastResetTimes = nullptr;
const unsigned long resetWindow = 86400000UL; // 24h
bool shutdown = false;
unsigned long lastCheckTime = 0;


// Config values
String ssid, password, host;
uint16_t port;

void loadSettings() {
  prefs.begin("settings", true);
  ssid = prefs.getString("ssid", "default");
  password = prefs.getString("pass", "default");
  host = prefs.getString("host", "192.168.1.1");
  port = prefs.getInt("port", 80);
  checkInterval = prefs.getULong("checkInterval", 30000);
  maxFailures = prefs.getUChar("maxFailures", 3);
  relayDelay = prefs.getUShort("relayDelay", 5000);
  maxDailyResets = prefs.getUChar("maxDailyResets", 3);
  prefs.end();

  Serial.println("Loaded settings:");
  Serial.printf("  SSID: %s\n", ssid.c_str());
  Serial.printf("  Server IP: %s\n", host.c_str());
  Serial.printf("  Port: %u\n", port);
  Serial.printf("  Check Interval: %lu ms\n", checkInterval);
  Serial.printf("  Max Failures: %u\n", maxFailures);
  Serial.printf("  Relay Delay: %u ms\n", relayDelay);
  Serial.printf("  Max Daily Resets: %u\n", maxDailyResets);
}

bool connectWiFi() {
  // Ensure the ESP is in Station mode
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), password.c_str());

  Serial.printf("Connecting to Wi-Fi SSID: %s", ssid.c_str());

  for (int i = 0; i < 30; i++) {  // Retry for 15 seconds
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\nWi-Fi connected.");
      Serial.print("IP Address: ");
      Serial.println(WiFi.localIP());
      return true;
    }
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWi-Fi connection failed.");
  return false;
}

void startWebPortal() {
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP("TCP-WatchdogRelay");
  WiFi.softAPsetHostname("WatchdogRelay");
  IPAddress ip = WiFi.softAPIP();
  Serial.print("AP mode active at http://");
  Serial.println(ip);
  server.on("/", HTTP_GET, []() {
    String html = "<form action=\"/save\" method=\"POST\">";
    html += "SSID: <input name=\"ssid\" value=\"" + ssid + "\"><br>";
    html += "Password: <input name=\"pass\" type=\"password\"><br>";
    html += "Server IP: <input name=\"host\" value=\"" + host + "\"><br>";
    html += "Port: <input name=\"port\" type=\"number\" value=\"" + String(port) + "\"><br>";
    html += "Check Interval (ms): <input name=\"checkInterval\" type=\"number\" value=\"" + String(checkInterval) + "\"><br>";
    html += "Max Failures: <input name=\"maxFailures\" type=\"number\" value=\"" + String(maxFailures) + "\"><br>";
    html += "Relay Delay (ms): <input name=\"relayDelay\" type=\"number\" value=\"" + String(relayDelay) + "\"><br>";
    html += "Max Daily Resets: <input name=\"maxDailyResets\" type=\"number\" value=\"" + String(maxDailyResets) + "\"><br>";
    html += "<input type=\"submit\" value=\"Save\">";
    html += "</form>";

    server.send(200, "text/html", html);
  });

  server.on("/save", HTTP_POST, []() {
    prefs.begin("settings", false);
    prefs.putString("ssid", server.arg("ssid"));
    prefs.putString("pass", server.arg("pass"));
    prefs.putString("host", server.arg("host"));
    prefs.putInt("port", server.arg("port").toInt());
    prefs.putULong("checkInterval", server.arg("checkInterval").toInt());
    prefs.putUChar("maxFailures", server.arg("maxFailures").toInt());
    prefs.putUChar("relayDelay", server.arg("relayDelay").toInt());
    prefs.putUChar("maxDailyResets", server.arg("maxDailyResets").toInt());
    prefs.end();
    server.send(200, "text/plain", "Saved. Rebooting...");
    delay(1000);
    ESP.restart();
  });

  server.begin();
}

void checkFactoryResetButton() {
  pinMode(resetButtonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);  // LED off by default

  if (digitalRead(resetButtonPin) == LOW) {
    Serial.println("Hold button to reset settings...");
    unsigned long pressedStart = millis();

    // Start countdown loop with LED flashing
    while (digitalRead(resetButtonPin) == LOW) {
      unsigned long heldDuration = millis() - pressedStart;

      // Flash LED every 250ms
      digitalWrite(ledPin, (heldDuration / 250) % 2);

      if (heldDuration >= 5000) {
        Serial.println("Reset triggered!");

        // Turn LED on solid to indicate action
        digitalWrite(ledPin, HIGH);

        prefs.begin("settings", false);
        prefs.clear();
        prefs.end();

        delay(1000);
        ESP.restart();
      }

      delay(10);
    }

    Serial.println("Button press too short. Ignored.");
    digitalWrite(ledPin, LOW);  // Turn off LED when done
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(relayPin, OUTPUT);
  digitalWrite(relayPin, LOW);
  Serial.println("Relay OFF at boot");

  checkFactoryResetButton();

  loadSettings();

  if (lastResetTimes) {
    delete[] lastResetTimes;
  }

  lastResetTimes = new unsigned long[maxDailyResets];
  for (int i = 0; i < maxDailyResets; i++) {
    lastResetTimes[i] = 0;
  }
  
  if (!connectWiFi()) {
    startWebPortal();
  }
}

void handleRelayWatchdog() {
  WiFiClient client;
  Serial.printf("Checking %s:%d ... ", host.c_str(), port);

  if (client.connect(host.c_str(), port)) {
    Serial.println("OK");
    failCount = 0;
    client.stop();
  } else {
    failCount++;
    Serial.printf("FAILED (%d/%d)\n", failCount, maxFailures);

    if (failCount >= maxFailures) {
      failCount = 0;
      unsigned long now = millis();

      // Expire old reset timestamps
      for (int i = 0; i < maxDailyResets; i++) {
        if (lastResetTimes[i] != 0 && (now - lastResetTimes[i]) > resetWindow) {
          lastResetTimes[i] = 0;
          resetCount--;
        }
      }

      if (resetCount >= maxDailyResets) {
        Serial.println("MAX DAILY RESETS REACHED. PERMANENT SHUTDOWN.");
        shutdown = true;
        digitalWrite(relayPin, HIGH);
        return;
      }

      // Trigger relay reset
      Serial.println("Triggering relay reset...");
      digitalWrite(relayPin, HIGH);
      delay(relayDelay);
      digitalWrite(relayPin, LOW);
      Serial.println("Relay restored");

      for (int i = 0; i < maxDailyResets; i++) {
        if (lastResetTimes[i] == 0) {
          lastResetTimes[i] = now;
          resetCount++;
          break;
        }
      }
    }
  }
}

void printWiFiStatus() {
  wl_status_t status = WiFi.status();

  Serial.print("WiFi Status: ");
  switch (status) {
    case WL_IDLE_STATUS:
      Serial.println("IDLE");
      break;
    case WL_NO_SSID_AVAIL:
      Serial.println("NO SSID AVAILABLE");
      break;
    case WL_SCAN_COMPLETED:
      Serial.println("SCAN COMPLETED");
      break;
    case WL_CONNECTED:
      Serial.println("CONNECTED");
      break;
    case WL_CONNECT_FAILED:
      Serial.println("CONNECT FAILED");
      break;
    case WL_CONNECTION_LOST:
      Serial.println("CONNECTION LOST");
      break;
    case WL_DISCONNECTED:
      Serial.println("DISCONNECTED");
      break;
    default:
      Serial.println("UNKNOWN");
      break;
  }
}

void printWiFiMode() {
  wifi_mode_t mode = WiFi.getMode();
  Serial.print("WiFi Mode: ");
  switch (mode) {
    case WIFI_OFF:
      Serial.println("WIFI_OFF");
      break;
    case WIFI_STA:
      Serial.println("WIFI_STA (Station mode)");
      break;
    case WIFI_AP:
      Serial.println("WIFI_AP (Access Point mode)");
      break;
    case WIFI_AP_STA:
      Serial.println("WIFI_AP_STA (Both AP + Station)");
      break;
    default:
      Serial.println("UNKNOWN MODE");
      break;
  }
}

void loop() {
  server.handleClient();

  // printWiFiStatus();
  // printWiFiMode();

  // Skip watchdog entirely if SoftAP is active or shutdown
  if (WiFi.getMode() == WIFI_AP || shutdown) {
    delay(10);
    return;
  }

  if (WiFi.getMode() == WIFI_AP) {
    Serial.printf("Clients connected: %d\n", WiFi.softAPgetStationNum());
  }

  // Optional: reconnect logic — only if Wi-Fi was connected before
  if (WiFi.status() != WL_CONNECTED && WiFi.getMode() != WIFI_AP) {
    Serial.println("Wi-Fi disconnected. Attempting to reconnect...");
    WiFi.disconnect();
    WiFi.begin(ssid.c_str(), password.c_str());

    for (int i = 0; i < 10; i++) {
      if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Reconnected to Wi-Fi.");
        break;
      }
      delay(500);
    }

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Reconnection failed.");
      delay(1000);
      return;
    }
  }

  // Still double-check before watchdog, in case status changed mid-loop
  if (WiFi.getMode() == WIFI_AP || WiFi.status() != WL_CONNECTED || shutdown) {
    delay(10);
    return;
  }

  // Run watchdog only if everything is good
  unsigned long now = millis();
  if (now - lastCheckTime >= checkInterval) {
    lastCheckTime = now;
    handleRelayWatchdog();
  }
}
