//  Servos:
//
//  | \ ___   ________   ____/ |
//  |(2)___](0)      (1)[___(3)|
//  |__/    |   KAME   |    \__|
//          |          |
//  | \____ |          | ____/ |
//  |(6)___](4)______(5)[___(7)|
//  |__/                    \__|
//               / \
//                |
//           USB  |


#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <ArduinoNvs.h>
#include <cstring>
#include <kame.h>
#include <config.h>
#include <wifi_portal.h>

WebServer server(80);
int calibration[8] = {0, 0, 0, 0, 0, 0, 0, 0}; 
Kame robot;

static const char *WIFI_NVS_NS = "wifi";
static const char *WIFI_KEY_SSID = "ssid";
static const char *WIFI_KEY_PASS = "pass";
static const uint32_t WIFI_CONNECT_TIMEOUT_MS = 15000;
static const char *DEFAULT_HOSTNAME = "kame32";

static String json_escape(const String &in) {
    String out;
    out.reserve(in.length() + 8);
    for (size_t i = 0; i < in.length(); i++) {
        char c = in[i];
        if (c == '\"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else out += c;
    }
    return out;
}

static bool wifi_load_credentials(String &ssid, String &pass) {
    if (!NVS.begin(WIFI_NVS_NS)) return false;
    ssid = NVS.getString(WIFI_KEY_SSID, "");
    pass = NVS.getString(WIFI_KEY_PASS, "");
    NVS.close();
    return ssid.length() > 0;
}

static bool wifi_save_credentials(const String &ssid, const String &pass) {
    if (!NVS.begin(WIFI_NVS_NS)) return false;
    NVS.setString(WIFI_KEY_SSID, ssid);
    NVS.setString(WIFI_KEY_PASS, pass);
    NVS.close();
    return true;
}

static bool wifi_connect_sta(const String &ssid, const String &pass) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(HOSTNAME);
    WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_CONNECT_TIMEOUT_MS) {
        delay(250);
    }
    return WiFi.status() == WL_CONNECTED;
}

static void wifi_start_ap() {
    String ap_ssid = AP_SSID;
    if (strlen(HOSTNAME) > 0 && strcmp(HOSTNAME, DEFAULT_HOSTNAME) != 0) {
        ap_ssid = HOSTNAME;
    } else {
        uint64_t mac = ESP.getEfuseMac();
        uint32_t suffix = (uint32_t)(mac & 0xFFFFFF);
        char buf[32];
        snprintf(buf, sizeof(buf), "%s-%06X", AP_SSID, suffix);
        ap_ssid = buf;
    }
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(ap_ssid.c_str(), AP_PASSWORD);
}

static void handleWifiRoot() {
    server.send(200, "text/html", wifi_portal_html);
}

static void handleWifiScan() {
    int n = WiFi.scanNetworks();
    String json = "{\"networks\":[";
    for (int i = 0; i < n; i++) {
        if (i > 0) json += ",";
        bool secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
        json += "{\"ssid\":\"" + json_escape(WiFi.SSID(i)) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + ",\"secure\":" + String(secure ? "true" : "false") + "}";
    }
    json += "]}";
    server.send(200, "application/json", json);
    WiFi.scanDelete();
}

static void handleWifiStatus() {
    String mode = "off";
    wifi_mode_t m = WiFi.getMode();
    if (m == WIFI_STA) mode = "sta";
    else if (m == WIFI_AP) mode = "ap";
    else if (m == WIFI_AP_STA) mode = "ap_sta";

    String json = "{";
    json += "\"mode\":\"" + mode + "\",";
    json += "\"ssid\":\"" + json_escape(WiFi.SSID()) + "\",";
    json += "\"connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
    json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
    json += "\"ap_ip\":\"" + WiFi.softAPIP().toString() + "\",";
    json += "\"rssi\":" + String(WiFi.RSSI());
    json += "}";
    server.send(200, "application/json", json);
}

static void handleWifiSave() {
    if (!server.hasArg("ssid")) {
        server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing ssid\"}");
        return;
    }
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    wifi_save_credentials(ssid, pass);

    bool ok = wifi_connect_sta(ssid, pass);
    if (ok) {
        WiFi.softAPdisconnect(true);
    } else {
        wifi_start_ap();
    }

    String json = "{";
    json += "\"ok\":" + String(ok ? "true" : "false") + ",";
    json += "\"connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
    json += "\"ip\":\"" + WiFi.localIP().toString() + "\"";
    json += "}";
    server.send(200, "application/json", json);
}

static void wifi_setup() {
    String ssid;
    String pass;
    bool has_creds = wifi_load_credentials(ssid, pass);
    bool connected = false;
    if (has_creds) {
        connected = wifi_connect_sta(ssid, pass);
    }
    if (!connected) {
        wifi_start_ap();
    }
}

void handleRoot() {
    String html = R"rawliteral(
    <!DOCTYPE html>
    <html lang="es">
    <head>
        <title>Calibration</title>
        <style>
        body {
            background-color: #121212;
            color: #f0f0f0;
            font-family: Arial, sans-serif;
            padding: 20px;
            text-align: center;
        }
        h1 {
            color: #ff3535;
        }
        .servo-grid {
            display: grid;
            grid-template-columns: repeat(4, 1fr);
            gap: 20px;
            margin: 30px 0;
        }
        .servo-box {
            background: #1e1e1e;
            padding: 20px;
            border-radius: 12px;
            box-shadow: 0 4px 12px rgba(0,0,0,0.5);
        }
        .servo-title {
            margin-bottom: 10px;
            font-size: 1.1em;
        }
        .value {
            font-size: 1.5em;
            margin: 10px 0;
        }
        .btn {
            font-size: 1.5em;
            text-decoration: none;
            padding: 8px 14px;
            margin: 5px;
            background: #ff3535;
            color: white;
            border-radius: 8px;
            transition: background 0.3s;
            display: inline-block;
        }
        .btn:hover {
            background: #ff5959;
        }
        pre {
            background: #1e1e1e;
            padding: 10px;
            border-radius: 8px;
            color: #f0f0f0;
            font-size: 1.1em;
        }
        </style>
    </head>
    <body>
        <h1>Calibration</h1>
        <div class="servo-grid">
    )rawliteral";

    for (int i = 0; i < 8; i++) {
        html += "<div class='servo-box'>";
        html += "<div class='servo-title'>Servo " + String(i) + "</div>";
        html += "<a class='btn' href='/increase?i=" + String(i) + "'>&#9650;</a>";
        html += "<div class='value'>" + String(calibration[i]) + "</div>";
        html += "<a class='btn' href='/decrease?i=" + String(i) + "'>&#9660;</a>";
        html += "</div>";
    }

    html += "</div>";
    html += "<a class='btn' href='/load' style='width: 180px; margin: 0 10px;'>Load</a>";
    html += "<a class='btn' href='/save' style='width: 180px; margin: 0 10px;'>Save</a>";
    html += "<a class='btn' href='/wifi' style='width: 180px; margin: 0 10px;'>WiFi</a>";

    html += R"rawliteral(
        <h3 style="margin-top: 50px;">Generated calibration array</h3>
        <pre>int servo_calibration[8] = {)rawliteral";

    for (int i = 0; i < 8; i++) {
        html += String(calibration[i]);
        if (i < 7) html += ", ";
    }

    html += R"rawliteral(};</pre>
        </body>
        </html>
        )rawliteral";

    server.send(200, "text/html", html);
}

void updateServo(int i){
    if (i >= 0 && i < 8){
        robot.setCalibration(calibration); 
        robot.setServo(i, 90);
    }
}

void handleLoad(){
    if (NVS.begin()){
        for (int i = 0; i < 8; i++){
            calibration[i] = NVS.getInt("servo" + String(i), 0);
            updateServo(i);
        }
    }
    handleRoot();
}

void handleSave(){
    if (NVS.begin()){
        for (int i = 0; i < 8; i++){
            NVS.setInt("servo" + String(i), calibration[i]);
            updateServo(i);
        }
    }
    handleRoot();
}

void handleIncrease(){
    int i = server.arg("i").toInt();
    if (i >= 0 && i < 8){
        calibration[i]++;
        updateServo(i);
    }
    handleRoot();
}

void handleDecrease(){
    int i = server.arg("i").toInt();
    if (i >= 0 && i < 8){
        calibration[i]--;
        updateServo(i);
    }
    handleRoot();
}

void setup() {
    Serial.begin(115200);

    wifi_setup();
    MDNS.begin(HOSTNAME);
    ArduinoOTA.setHostname(HOSTNAME);
    if (strlen(OTA_PASSWORD) > 0) {
        ArduinoOTA.setPassword(OTA_PASSWORD);
    }
    ArduinoOTA.begin();

    robot.init();
    robot.setCalibration(calibration);

    server.on("/", handleRoot);
    server.on("/wifi", handleWifiRoot);
    server.on("/wifi/scan", handleWifiScan);
    server.on("/wifi/save", handleWifiSave);
    server.on("/wifi/status", handleWifiStatus);
    server.on("/increase", handleIncrease);
    server.on("/decrease", handleDecrease);
    server.on("/load", handleLoad);
    server.on("/save", handleSave);
    server.begin();
}

void loop() {
    ArduinoOTA.handle();
    server.handleClient();
}
