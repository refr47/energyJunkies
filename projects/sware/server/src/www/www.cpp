#define __ACCESS_POINT_CPP

#include <WiFi.h>
#include <LittleFS.h>
#include <mdns.h>
#include <Update.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>

#include "tft.h"
#include "eprom.h"
#include "utils.h"
#include "ajaxCalls.h"
#include "www.h"
#include "webSockets.h"
#include "logReader.h"

// --- Web-Login-Credentials (in Produktivbetrieb aendern!) ---
#ifndef HTTP_WEB_USER
#define HTTP_WEB_USER "admin"
#endif
#ifndef HTTP_WEB_PASS
#define HTTP_WEB_PASS "password"
#endif

/* You only need to format SPIFFS the first time you run a
   test or else use the SPIFFS plugin to create a partition
   https://github.com/me−no−dev/arduino−esp32fs−plugin */

/*
 ***********************  DEFINES
 */

#define FORMAT_SPIFFS_IF_FAILED true

#define SSID_FOR_ACCESS_POINT "EnergieJunkies"
/*
 ***********************  prototypes


/*
 ***********************  local variables
 */

static AsyncWebServer server(80);

// Flag to check if the user is authenticated
static bool isAuthenticated = false;
static std::atomic<bool> isAPModus{false}; // only in APModus a reboot is required

// The request destructor frees _tempObject, including on disconnect.
static constexpr size_t STORE_SETUP_MAX_BODY = 16384;
struct StoreSetupBody
{
    size_t expected;
    size_t received;
    bool invalid;
};

static void collectStoreSetupBody(AsyncWebServerRequest *request, uint8_t *data,
                                  size_t len, size_t index, size_t total)
{
    if (index == 0 && total > 0 && total <= STORE_SETUP_MAX_BODY && !request->_tempObject)
    {
        auto *body = static_cast<StoreSetupBody *>(malloc(sizeof(StoreSetupBody) + total));
        if (!body)
            return;
        body->expected = total;
        body->received = 0;
        body->invalid = false;
        request->_tempObject = body;
    }
    auto *body = static_cast<StoreSetupBody *>(request->_tempObject);
    if (!body || body->invalid)
        return;
    if (total != body->expected || index != body->received || len > body->expected - body->received)
    {
        body->invalid = true;
        return;
    }
    memcpy(reinterpret_cast<char *>(body + 1) + index, data, len);
    body->received += len;
}

static void handleStoreSetupRequest(AsyncWebServerRequest *request)
{
    LOG_INFO(TAG_WEB, "storeSetup phase=request bodyBytes=%u heap=%u",
             (unsigned)request->contentLength(), (unsigned)ESP.getFreeHeap());
    if (request->contentLength() > STORE_SETUP_MAX_BODY)
    {
        request->send(413, "application/json", "{\"done\":0,\"error\":\"body too large\"}");
        return;
    }
    auto *body = static_cast<StoreSetupBody *>(request->_tempObject);
    if (!body)
    {
        const bool empty = request->contentLength() == 0;
        request->send(empty ? 400 : 500, "application/json",
                      empty ? "{\"done\":0,\"error\":\"empty or unsupported body\"}"
                            : "{\"done\":0,\"error\":\"out of memory\"}");
        return;
    }
    if (body->invalid || body->received != body->expected)
    {
        request->send(400, "application/json", "{\"done\":0,\"error\":\"incomplete or invalid body\"}");
        return;
    }
    JsonDocument doc;
    // Const input makes ArduinoJson own its strings before the buffer is freed.
    const char *json = reinterpret_cast<const char *>(body + 1);
    DeserializationError error = deserializeJson(doc, json, body->received);
    free(body);
    request->_tempObject = nullptr;
    if (error)
    {
        request->send(error == DeserializationError::NoMemory ? 500 : 400,
                      "application/json", "{\"done\":0,\"error\":\"cannot parse JSON\"}");
        return;
    }
    LOG_INFO(TAG_WEB, "storeSetup phase=jsonParsed heap=%u", (unsigned)ESP.getFreeHeap());
    ajaxCalls_handleStoreSetup(doc, request, isAPModus.load());
}

static void handleLogin(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
{

    LOG_INFO(TAG_WEB, "handleLogin::begin");
    JsonDocument doc;
    deserializeJson(doc, data, len);

    // Check if the request method is POST

    const char *user = doc["user"] | "";
    const char *pass = doc["password"] | "";
    // LOG_INFO(TAG_WEB, "handleLogin::user: %s, pass: %s", user, pass);
    //  Check if the POST data matches the expected username and password
    if (strcmp(user, HTTP_WEB_USER) == 0 && strcmp(pass, HTTP_WEB_PASS) == 0)
    {
        isAuthenticated = true;
        request->send(200, "application/json", "{\"authenticated\":true}");
        LOG_INFO(TAG_WEB, "handleLogin::authenticated");
    }
    else
    {
        request->send(401, "application/json", "{\"error\":\"Benutzername oder Passwort falsch\"}");
        LOG_INFO(TAG_WEB, "handleLogin::authentication failed");
    }
}

static void handleRoot(AsyncWebServerRequest *request)
{
    // Check if the user is authenticated

    if (isAuthenticated)
        request->send(LittleFS, "/index.html", String(), false);
    else
        request->send(LittleFS, "/login.html", "text/html", false);
}

static void handleSetup(AsyncWebServerRequest *request)
{
    // Check if the user is authenticated
    if (isAuthenticated)
        request->send(LittleFS, "/setupData.html", "text/html", false);
    else
        request->send(LittleFS, "/login.html", "text/html", false);
}

static inline bool helperForWWW()
{
    if (!LittleFS.begin(FORMAT_SPIFFS_IF_FAILED))
    {
        LOG_ERROR(TAG_WEB, "www_init::LITTLEFS Mount Failed");
        return false;
    }
    // In deiner helperForWWW Funktion oder dort, wo du iterierst:
    /*   File root = LittleFS.open("/");
      File entry = root.openNextFile();

      while (entry)
      {
          if (entry.isDirectory())
          {
              // Überspringe Ordner, da sie keine "Dateien" im herkömmlichen Sinne sind
              entry = root.openNextFile();
              continue;
          }

          // Nur wenn es KEIN Directory ist, darfst du auf Name/Size zugreifen
          Serial.printf("Datei: %s, Größe: %u\n", entry.name(), entry.size());

          entry = root.openNextFile();
      }
      root.close(); */
    return true;
}

static void inline doCORS()
{
#ifdef CORS_DEBUG
    // CORS Header global aktivieren
    DefaultHeaders::Instance().addHeader("Access-Control-Allow-Origin", "*");
    DefaultHeaders::Instance().addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    DefaultHeaders::Instance().addHeader("Access-Control-Allow-Headers", "Content-Type");
#endif
}

bool www_init(Setup &setupData, char *ipAddr, char *wlanAsClientSSID, CALLBACK_GET_DATA webSockData, CALLBACK_SET_SETUP_CHANGED setupChanged)
{
    // 1. LITTLEFS Initialisierung
    LOG_INFO(TAG_WEB, "www_init::begin");
    if (!helperForWWW())
    {
        return false;
    }

    // 2. Netzwerk-Modus (AP oder Client)
    if (ipAddr == NULL)
    {
        isAPModus = true;
        // Keep STA available when valid credentials exist but the initial
        // connection timed out. taskWiFi can reconnect while setup stays reachable.
        WiFi.mode(setupData.ssid[0] && strcmp(setupData.ssid, EMPTY_VALUE_IN_SETUP) != 0
                      ? WIFI_AP_STA : WIFI_AP);
        if (!WiFi.softAP(SSID_FOR_ACCESS_POINT, DEFAULT_IP_ACCESS_POINT))
            LOG_ERROR(TAG_WEB, "Setup AP could not be started");
        else
            LOG_INFO(TAG_WEB, "Setup AP active: SSID=%s IP=%s", SSID_FOR_ACCESS_POINT, DEFAULT_IP_ACCESS_POINT);
        ipAddr = (char *)DEFAULT_IP_ACCESS_POINT;
        strcpy(setupData.currentIP, ipAddr);
    }
    else
    { 
        isAPModus = false;
    }
    doCORS();
    /// AJAX & API Endpoints
    server.on("/login", HTTP_OPTIONS, [](AsyncWebServerRequest *request)
              { request->send(200); });
    server.on("/login", HTTP_POST, [](AsyncWebServerRequest *request) {}, NULL, handleLogin);
    server.on("/getSetup", HTTP_GET, ajaxCalls_handleGetSetup);
    server.on("/clearLogs", HTTP_POST, ajaxCalls_handleClearLogs);
    server.on("/storeSetup", HTTP_POST, handleStoreSetupRequest, nullptr, collectStoreSetupBody);
#ifdef SHELLY
    server.on("/shelly/scan", HTTP_POST, [](AsyncWebServerRequest *request)
              {
                  if (ajaxCalls_triggerShellyScan())
                      request->send(202, "application/json", "{\"done\":0,\"error\":\"scan running\",\"DATA\":[]}");
                  else
                      ajaxCalls_handleBuildAndGetShelly(request);
              });
    server.on("/shelly/scan", HTTP_GET, ajaxCalls_handleBuildAndGetShelly);
#endif

    // --- API-Handler VOR serveStatic registrieren! ---
    // ESPAsyncWebServer evaluiert Routen in Registrierungsreihenfolge.
    // serveStatic("/", ...) ist ein Catch-All und matched ALLE Pfade mit "/".
    // WebSocket-Handler vor der statischen Catch-All-Route registrieren.
    server.addHandler(webSockets_init(webSockData));
    ajaxCalls_init(webSockData, setupChanged);

    // --- Statische Dateien (LittleFS) ---
    server.serveStatic("/assets/", LittleFS, "/assets/")
        .setCacheControl("max-age=600");

    // Falls du Bilder direkt im /img/ Ordner hast:
    server.serveStatic("/img/", LittleFS, "/img/")
        .setCacheControl("max-age=3600");

    // WICHTIG: Die Root-Datei (index.html)
    server.serveStatic("/", LittleFS, "/")
        .setDefaultFile("index.html");

    // --- FEHLER-HANDLING & AUTHENTIFIZIERUNG ---
    server.onNotFound([](AsyncWebServerRequest *request)
                      {
    if (request->method() == HTTP_GET) {
        request->send(LittleFS, "/index.html", "text/html");
    } else {
        request->send(404);
    } });

    server.begin();

    LOG_INFO(TAG_WEB, "WebServer started. Free Heap: %u", ESP.getFreeHeap());
    return true;
}

void www_run()
{
}

bool www_stopSetupAP()
{
    if (!isAPModus.load()) return true;
    if (!WiFi.softAPdisconnect(true)) {
        LOG_ERROR(TAG_WEB, "Setup AP could not be stopped after STA connection");
        return false;
    }
    isAPModus.store(false);
    LOG_INFO(TAG_WEB, "Setup AP stopped; web server remains available on STA");
    return true;
}
