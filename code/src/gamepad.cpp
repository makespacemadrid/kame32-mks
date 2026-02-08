#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <ArduinoNvs.h>
#include <cstring>
#include <config.h>
#include <kame.h>
#include <gamepad.h>
#include <wifi_portal.h>


Kame robot;
WebServer server(80);

int joy_x = 0;
int joy_y = 0;

float progress = 0;
float period = 450;
float leg_spread = 20;
float body_height = 10;
float body_shift = 0;
float step_amplitude = 0;
float step_height = 20;

float phase_linear[] =  {90,  90,  270, 90,  270, 270, 90,  270};
float phase_angular[] = {90,  270, 270, 90,  270, 90,  90,  270};
float phase[] =         {0,   0,   0,   0,   0,   0,   0,   0};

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
    server.send(200, "text/html", gamepad_html);
}

void handleJoystick() {
    if (server.hasArg("x") && server.hasArg("y")) {
        joy_x = server.arg("x").toInt();
        joy_y = server.arg("y").toInt();
        server.send(200, "text/plain", "OK");
    } else {
        server.send(400, "text/plain", "Missing x or y");
    }
}

void handleButton() {
    if (server.hasArg("label")) {
        String label = server.arg("label");
        Serial.println(label);
        if (label == "A") {
            robot.hello();
        } else if (label == "B") {
            robot.jump();
        } else if (label == "C") {
            robot.pushUp(4, 1000);
        } else if (label == "X") {
            robot.dance(2, 1000);
        } else if (label == "Y") {
            robot.moonwalkL(2, 2000);
        } else if (label == "Z") {
            robot.frontBack(2, 1000);
        } else if (label == "Start") {
            robot.arm();
        } else if (label == "Stop") {
            robot.disarm();
        } else {
            Serial.println("Unknown button: " + label);
        }
        server.send(200, "text/plain", "Button OK");
    } else {
        server.send(400, "text/plain", "Missing label");
    }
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
    robot.home();

    server.on("/", handleRoot);
    server.on("/wifi", handleWifiRoot);
    server.on("/wifi/scan", handleWifiScan);
    server.on("/wifi/save", handleWifiSave);
    server.on("/wifi/status", handleWifiStatus);
    server.on("/joystick", handleJoystick);
    server.on("/button", handleButton);
    server.begin();
}

void loop() {
    ArduinoOTA.handle();
    server.handleClient();

    progress += robot.oscillator[0].getPhaseProgress();
    while (progress > 360)
        progress -= 360;

    if (abs(joy_x) > 0.0 || abs(joy_y) > 0.0) {
        if (abs(joy_y) >= abs(joy_x)) {
            // Linear movement
            step_amplitude = joy_y * 0.25;
            body_shift = step_amplitude * 0.8;

            phase[0] = phase_linear[0] + progress;
            phase[1] = phase_linear[1] + progress;
            phase[2] = phase_linear[2] + 2 * progress;
            phase[3] = phase_linear[3] + 2 * progress;
            phase[4] = phase_linear[4] + progress;
            phase[5] = phase_linear[5] + progress;
            phase[6] = phase_linear[6] + 2 * progress;
            phase[7] = phase_linear[7] + 2 * progress;
        } else {
            // Angular movement
            step_amplitude = joy_x * 0.25;
            body_shift = 0.0;

            phase[0] = phase_angular[0] + progress;
            phase[1] = phase_angular[1] + progress;
            phase[2] = phase_angular[2] + 2 * progress;
            phase[3] = phase_angular[3] + 2 * progress;
            phase[4] = phase_angular[4] + progress;
            phase[5] = phase_angular[5] + progress;
            phase[6] = phase_angular[6] + 2 * progress;
            phase[7] = phase_angular[7] + 2 * progress;
        }

        for (int i = 0; i < 8; i++) {
            robot.oscillator[i].setPhase(phase[i]);
            robot.oscillator[i].reset();
        }

        robot.oscillator[0].setAmplitude(step_amplitude);
        robot.oscillator[1].setAmplitude(step_amplitude);
        robot.oscillator[4].setAmplitude(step_amplitude);
        robot.oscillator[5].setAmplitude(step_amplitude);

        robot.oscillator[2].setAmplitude(step_height);
        robot.oscillator[3].setAmplitude(step_height);
        robot.oscillator[6].setAmplitude(step_height);
        robot.oscillator[7].setAmplitude(step_height);

        robot.oscillator[0].setOffset(90 + leg_spread - body_shift);
        robot.oscillator[1].setOffset(90 - leg_spread + body_shift);
        robot.oscillator[4].setOffset(90 - leg_spread - body_shift);
        robot.oscillator[5].setOffset(90 + leg_spread + body_shift);

        robot.oscillator[2].setOffset(90 - body_height);
        robot.oscillator[3].setOffset(90 + body_height);
        robot.oscillator[6].setOffset(90 + body_height);
        robot.oscillator[7].setOffset(90 - body_height);

        robot.oscillator[0].setPeriod(period);
        robot.oscillator[1].setPeriod(period);
        robot.oscillator[4].setPeriod(period);
        robot.oscillator[5].setPeriod(period);

        robot.oscillator[2].setPeriod(period / 2);
        robot.oscillator[3].setPeriod(period / 2);
        robot.oscillator[6].setPeriod(period / 2);
        robot.oscillator[7].setPeriod(period / 2);

        robot.setServo(0, robot.oscillator[0].refresh());
        robot.setServo(1, robot.oscillator[1].refresh());
        robot.setServo(4, robot.oscillator[4].refresh());
        robot.setServo(5, robot.oscillator[5].refresh());

        if (progress < 180) {
            robot.setServo(3, robot.oscillator[3].refresh());
            robot.setServo(6, robot.oscillator[6].refresh());
        } else {
            robot.setServo(2, robot.oscillator[2].refresh());
            robot.setServo(7, robot.oscillator[7].refresh());
        }
    }
    else{
        robot.home();
    }
}
