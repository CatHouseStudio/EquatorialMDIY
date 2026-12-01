#pragma once
#include "SerialMessage.hpp"
#include <esp_wifi.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include "SpiffsService.hpp"
void WiFi_AP_Init();
void WiFi_AP_Reboot(String ap_ssid, String ap_pwd);
void WiFi_AP_ScheduleReboot(const String &ap_ssid, const String &ap_pwd, uint32_t delayMs = 500);
void WiFi_STA_Init();

// Credential validation: SSID 1~32 chars; password empty (open AP) or 8~63 chars.
// Hard WPA2 requirement: APClass::create() returns false for 1~7 char passwords.
static bool AP_CredentialsValid(const String &ssid, const String &pwd)
{
    if (ssid.isEmpty() || ssid.length() > 32)
    {
        return false;
    }
    if (!pwd.isEmpty() && (pwd.length() < 8 || pwd.length() > 63))
    {
        return false;
    }
    return true;
}

// WiFi connection state machine driven periodically by WiFi_Poll() (non-blocking)
enum WiFiState
{
    WIFI_STATE_AP_ONLY, // No STA configured; stay in AP-only mode
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_BACKOFF
};

static const uint32_t WIFI_CONNECT_TIMEOUT_MS = 8000;
static const uint32_t WIFI_BACKOFF_BASE_MS = 2000;

static WiFiState wifi_state = WIFI_STATE_AP_ONLY;
static uint32_t wifi_last_attempt = 0;
static uint8_t wifi_attempt = 0;

// Deferred AP reboot state so HTTP responses can finish flushing before softAP resets
static volatile bool ap_reboot_pending = false;
static uint32_t ap_reboot_at_ms = 0;
static String ap_reboot_ssid;
static String ap_reboot_pwd;

void WiFi_Poll();

void WiFi_STA_Init()
{
    WiFi.mode(WIFI_AP_STA);
    // Only set mode and initial state; actual connection is handled by WiFi_Poll()
    wifi_state = (sta_ssid[0] == '\0') ? WIFI_STATE_AP_ONLY : WIFI_STATE_BACKOFF;
    wifi_attempt = 0;
    wifi_last_attempt = 0; // Trigger first connect attempt on the initial poll
    Serial0_Println("STA (Station) state machine armed");
}

void WiFi_AP_ScheduleReboot(const String &ap_ssid, const String &ap_pwd, uint32_t delayMs)
{
    ap_reboot_ssid = ap_ssid;
    ap_reboot_pwd = ap_pwd;
    ap_reboot_at_ms = millis() + delayMs;
    ap_reboot_pending = true;
}

// Called periodically from the web server task loop
void WiFi_Poll()
{
    const uint32_t now = millis();
    if (ap_reboot_pending && (int32_t)(now - ap_reboot_at_ms) >= 0)
    {
        ap_reboot_pending = false;
        WiFi_AP_Reboot(ap_reboot_ssid, ap_reboot_pwd);
    }

    switch (wifi_state)
    {
    case WIFI_STATE_AP_ONLY:
        break;

    case WIFI_STATE_CONNECTING:
        if (WiFi.status() == WL_CONNECTED)
        {
            wifi_attempt = 0;
            wifi_state = WIFI_STATE_CONNECTED;
            Serial0_Print("STA connected, IP: ");
            Serial0_Println(WiFi.localIP().toString());
        }
        else if (now - wifi_last_attempt > WIFI_CONNECT_TIMEOUT_MS)
        {
            Serial0_Println("STA connect timeout, backing off");
            wifi_last_attempt = now;
            wifi_state = WIFI_STATE_BACKOFF;
        }
        break;

    case WIFI_STATE_CONNECTED:
        if (WiFi.status() != WL_CONNECTED)
        {
            Serial0_Println("STA lost, reconnecting...");
            wifi_last_attempt = now;
            wifi_state = WIFI_STATE_BACKOFF;
        }
        break;

    case WIFI_STATE_BACKOFF:
    {
        const uint32_t backoff =
            WIFI_BACKOFF_BASE_MS << (wifi_attempt > 4 ? 4 : wifi_attempt); // 2,4,8,16,32 s
        if (now - wifi_last_attempt < backoff)
        {
            return;
        }
        WiFi.begin(sta_ssid, sta_passwd);
        wifi_last_attempt = now;
        if (wifi_attempt < 4)
        {
            ++wifi_attempt;
        }
        wifi_state = WIFI_STATE_CONNECTING;
        break;
    }
    }
}

void WiFi_AP_Init()
{
    WiFi.mode(WIFI_AP);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM); // Set Wifi Power Save, if connect not stable, delete this line.

    IPAddress localIP(192, 168, 4, 1);
    IPAddress gateway(192, 168, 4, 1);
    IPAddress subnet(255, 255, 255, 0);

    // Prefer saved config; fall back to defaults if missing or invalid
    String ap_ssid = default_ap_ssid;
    String ap_pwd = default_ap_password;
    JsonDocument configJson;
    if (ReadJsonFromFile(fs_path_config, configJson))
    {
        String s = configJson["ssid"] | "";
        String p = configJson["pwd"] | "";
        if (AP_CredentialsValid(s, p))
        {
            ap_ssid = s;
            ap_pwd = p;
            Serial0_Println("Using Customize configuration");
        }
        else
        {
            Serial0_Println("Invalid Json content, Using default configuration");
        }
    }
    else
    {
        Serial0_Println("JSON file error, Using default configuration");
    }

    Serial0_Println("Setting AP (Access Point)…");
    if (!WiFi.softAP(ap_ssid, ap_pwd))
    {
        Serial0_Println("AP start failed, fallback to default");
        WiFi.softAP(default_ap_ssid, default_ap_password);
    }
    WiFi.softAPConfig(localIP, gateway, subnet);
    Serial0_Print("AP IP address: ");
    Serial0_Println(WiFi.softAPIP().toString());
    vTaskDelay(100 / portTICK_PERIOD_MS);
    Serial0_Println("Set AP (Access Point) Finished!");
}

void WiFi_AP_Reboot(String ap_ssid, String ap_pwd)
{
    if (!AP_CredentialsValid(ap_ssid, ap_pwd))
    {
        Serial0_Println("Reject invalid AP credentials, keep current AP");
        return;
    }
    Serial0_Println("Resetting AP (Access Point)…");
    if (!WiFi.softAP(ap_ssid, ap_pwd))
    {
        Serial0_Println("AP restart failed, fallback to default");
        WiFi.softAP(default_ap_ssid, default_ap_password);
    }
}
