#include <Arduino.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <SPI.h>
#include "esp32-hal-log.h"
#include "esp_heap_trace.h"
#include "esp_wifi.h"
#include "LittleFS.h"

#include "debugConsole.h"
#include "wlan.h"
#include "energySource.h"
#ifdef FRONIUS_IV
#include "modbusReader.h"
#include "froniusSolarAPI.h"
#include "froniusHTTP.h"
#endif
#ifdef AMIS_READER_DEV
#include "amisREST.h"
#endif
#ifdef HUAWEI_MODBUS
#include "huaweiModbus.h"
#endif
#ifdef LOXONE_API

#endif
#ifdef CARD_READER
#include "cardRW.h"
#endif
#include "utils.h"
#include "tft.h"
#include "eprom.h"
#include "pinManager.h"
#include "pin_config.h"
#include "www.h"
#include "temp.h"
#include "curTime.h"
#include "gridLoads.h"
#include "webSockets.h"
#include "weather.h"
#include "ledHandler.h"
#include "logReader.h"
#ifdef FEATURE_MQTT
#include "mqtt.h"
#endif

#ifdef FEATURE_INFLUX
#include "influx.h"
#endif
#ifdef AMIS_READER_DEV
#include "amisReader.h"
#endif
#include "energieManager.h"
#include "hotUpdate.h"
#include "shelly.h"
#include "system.h"

#include "app_sync.h"
#include "app_state.h"
#include "app_tasks.h"
#include "data/WebSockDataAccess.h"
// #include "app_tasksfroniusSolarAPI.h"

static RTC_DATA_ATTR int bootCount = 0;
static bool g_otaConfigured = false;
static bool g_otaRunning = false;

WEBSOCK_DATA& getDataForWebSocket()
{
    return g_app.webSockData;
}

bool& setSetupChanged(bool didSetupChanged)
{
    ws_setSetupChanged(didSetupChanged);
    return g_app.webSockData.setupData.setupChanged;
}

void logging_init()
{
    DBGf("main::logging_init() - log level: %d", LOG_LEVEL_ESP);

    esp_log_level_set("*", ESP_LOG_DEBUG);

    /*  esp_log_level_set(TAG_WLAN, ESP_LOG_DEBUG);
     esp_log_level_set(TAG_TEMP, ESP_LOG_DEBUG) */
    esp_log_level_set(TAG_PID, ESP_LOG_DEBUG);
    esp_log_level_set(TAG_MQTT, ESP_LOG_DEBUG);
    esp_log_level_set(TAG_APP_SERVICES, ESP_LOG_DEBUG);
    esp_log_level_set(TAG_WEB_SOCKETS, ESP_LOG_DEBUG);
    /*    esp_log_level_set(TAG_WEB, ESP_LOG_DEBUG);
       esp_log_level_set(TAG_APP_TASKS, ESP_LOG_DEBUG);
       esp_log_level_set(TAG_SHELLY, ESP_LOG_DEBUG);
       esp_log_level_set(TAG_CARD, ESP_LOG_DEBUG);
       esp_log_level_set(TAG_MODBUS, ESP_LOG_DEBUG); */
    esp_log_level_set(TAG_FRONIUS, ESP_LOG_DEBUG);
    esp_log_level_set(TAG_AMIS, ESP_LOG_DEBUG);/*
    esp_log_level_set(TAG_WEATHER, ESP_LOG_DEBUG);
    esp_log_level_set(TAG_INFLUX, ESP_LOG_DEBUG); */
    esp_log_level_set(TAG_LOXONE, ESP_LOG_DEBUG);

    debugConsole_initNetwork();
}

void setup()
{
    vTaskDelay(500 / portTICK_PERIOD_MS);
    DBGbgn(115200);
    btStop();
    logging_init();

    appSyncInit();
    appStateInit();

    bootCount++;
    LOG_INFO(TAG_MAIN, "Boot number: %d", bootCount);
    LOG_INFO(TAG_MAIN, "Reset reason: %d", static_cast<int>(esp_reset_reason()));

    ledHandler_init();
    tft_init();
    tft_printSetup();

      //eprom_test_write_Eprom("FRITZ!Box 7530 YK", "reitinger");
    //eprom_test_write_Eprom("Milchbehaelter", "47754775");
    // FIX A: NVS nur lesen — nicht bei jedem Boot überschreiben!
    if (!eprom_getSetup(g_app.webSockData.setupData))
    {
        // NVS leer oder korrupt → Defaults + Magic-Flag anlegen
        LOG_WARNING(TAG_MAIN, "main: NVS setup block missing/corrupt — loading defaults");
        // eprom_getSetup already supplies safe AP defaults. Preserve the stored
        // bytes for recovery; only an explicit setup save replaces them.
    }

    if (g_app.webSockData.setupData.ssid[0] == '\0' ||
        strcmp(g_app.webSockData.setupData.ssid, EMPTY_VALUE_IN_SETUP) == 0)
    {
        // AP mode
        g_app.networkCredentialsInEEprom = false;
        LOG_DEBUG(TAG_MAIN, "main:: No network credentials in eeprom, starting in AP mode");
        g_app.networkCredentialsInEEprom = false;
        g_app.webSockData.states.networkOK = false;
        g_app.networkCredentialsInEEprom = false;
        appTasks_init(true);
        www_init(g_app.webSockData.setupData, NULL, NULL, getDataForWebSocket, setSetupChanged);
    }
    else
    {
        LOG_DEBUG(TAG_MAIN, "main:: Network credentials in eeprom, trying to connect to wifi");
        g_app.networkCredentialsInEEprom = true;
        appTasks_init(false); // ap-mode false, because wifi found
    } 

    if (g_app.networkCredentialsInEEprom)
    {
        // network, password in eeprom, try to connect to wifi
        LOG_DEBUG(TAG_MAIN, "main:: wifi init");
        // appTask_setupSystemConfigMode(); // Set the system to configuration mode
        if (!wifi_init(g_app.webSockData.setupData))
        {
            tft_clearScreen();
            wifi_scan_network(g_app.webSockData.setupData.ssid);
            appTasks_init(true); // AP mode, because wifi connection failed
            LOG_DEBUG(TAG_MAIN, "main:: www_init ");
            www_init(g_app.webSockData.setupData, NULL, NULL, getDataForWebSocket, setSetupChanged);
            g_app.webSockData.states.networkOK = false;
        }
        else
        {
            char* pBuf = g_app.globalStringBuffer;

            LOG_DEBUG(TAG_MAIN, "main:: set app task to normal mode, because wifi connected");
            wifi_getLocalIP(&pBuf);
            appTask_setupWifoMode();
            LOG_DEBUG(TAG_MAIN, "main:: set app task to normal mode done");
            tft_drawNetworkInfo(g_app.globalStringBuffer, g_app.webSockData.setupData.ssid);
            LOG_INFO(TAG_MAIN, "main:: www_init for network %s mode with IP: %s", g_app.webSockData.setupData.ssid, g_app.globalStringBuffer);
            g_app.webSockData.states.flashOK = www_init(
                g_app.webSockData.setupData,
                pBuf,
                g_app.webSockData.setupData.ssid,
                getDataForWebSocket,
                setSetupChanged);
            g_app.webSockData.states.networkOK = true;
        }
        LOG_DEBUG(TAG_MAIN, "main:: time_init");
        g_app.webSockData.states.timeServer = time_init();
        if (g_app.webSockData.states.timeServer)
        {
            g_app.secondsCounter = time_getOffset();
        }
        // g_app.webSockData.states.modbusOK = false;
#ifdef FRONIUS_IV
        // g_app.webSockData.states.modbusOK = mb_init(g_app.webSockData.setupData);
#endif
#ifdef FEATURE_MQTT
        g_app.webSockData.states.mqtt = mqtt_init();
        if (!gridLoadsInit()) LOG_ERROR(TAG_MQTT, "External load MQTT receiver registration failed");
#endif

#ifdef CARD_READER
        g_app.webSockData.states.cardWriterOK = cardRW_setup(false, false);
#endif

        g_app.webSockData.states.tempSensorOK = temp_init();
       
        



        // Energy adapters are initialized by the Energy task after startup.

        g_app.pinManager.config(
            g_app.webSockData,
            RELAY_L1,
            RELAY_L2,
            PWM_FOR_PID);

        //g_app.pinManager.testPins(RELAY_L1, RELAY_L2, PWM_FOR_PID);

#ifdef FEATURE_INFLUX
        g_app.webSockData.states.influx = influx_init(getDataForWebSocket);
#endif

#ifdef SHELLY
        if (g_app.webSockData.states.networkOK)
        {
            shelly_init(&g_app.webSockData.shellyObj[0]);
        }
#endif
    }
    static WifiCredentials credentials;
    strlcpy(credentials.ssid, g_app.webSockData.setupData.ssid, sizeof(credentials.ssid));
    strlcpy(credentials.password, g_app.webSockData.setupData.passwd, sizeof(credentials.password));
    credentials.hasStaCredentials = g_app.networkCredentialsInEEprom;
    // Reuse the stored WiFi password for OTA authentication; no secret is
    // checked into platformio.ini. An empty password disables OTA.
    g_otaConfigured = credentials.hasStaCredentials && credentials.password[0] != '\0';
    if (g_otaConfigured)
    {
        ArduinoOTA.setPassword(credentials.password);
        ArduinoOTA.setMdnsEnabled(false);
        ArduinoOTA.onStart([]() {
            LOG_INFO(TAG_MAIN, "OTA update started");
                if (ArduinoOTA.getCommand() == U_FLASH)
            {
                LOG_INFO(TAG_MAIN, "OTA firmware update started");
            }
            else // U_SPIFFS (wird von ArduinoOTA auch für LittleFS genutzt!)
            {
                LOG_INFO(TAG_MAIN, "OTA filesystem update started - unmounting FS");
                LittleFS.end(); // Falls du SPIFFS nutzt: SPIFFS.end();
            }
        });
        ArduinoOTA.onError([](ota_error_t error) {
            const char *reason = "unknown";
            switch (error)
            {
            case OTA_AUTH_ERROR: reason = "authentication"; break;
            case OTA_BEGIN_ERROR: reason = "partition/update begin"; break;
            case OTA_CONNECT_ERROR: reason = "TCP connection to uploader"; break;
            case OTA_RECEIVE_ERROR: reason = "receive timeout"; break;
            case OTA_END_ERROR: reason = "update finalization"; break;
            }
            if (error == OTA_BEGIN_ERROR)
                LOG_ERROR(TAG_MAIN, "OTA update failed: %s (%u): %s", reason,
                          static_cast<unsigned>(error), Update.errorString());
            else
                LOG_ERROR(TAG_MAIN, "OTA update failed: %s (%u)", reason,
                          static_cast<unsigned>(error));
        });
    }
    logReader_init();

    if (g_app.webSockData.states.networkOK)
    {

        HEAP_SIZE heapSize[2];

        heapSize[1].heapSize = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        heapSize[1].heapSizeMax = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        LOG_DEBUG(TAG_MAIN, "Free heap previous: %d largest block previous: %d,Free heap : %d largest block : %d", heapSize[0].heapSize, heapSize[0].heapSizeMax, heapSize[1].heapSize, heapSize[1].heapSizeMax);

        LOG_INFO(TAG_MAIN, " -------- States ---------------");
        LOG_INFO(TAG_MAIN, "Network: %c", g_app.webSockData.states.networkOK == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "IP-Address: %s", g_app.webSockData.setupData.currentIP);
        LOG_INFO(TAG_MAIN, "EnergySource: initialization pending in Energy task");
         LOG_INFO(TAG_MAIN, "EnergySource Initialized: %d",
                 (g_app.webSockData.states.device == true ? 1 : 0));
        
        LOG_INFO(TAG_MAIN, "IP-Address WRichter/AmisR: %s", g_app.webSockData.setupData.inverter);
        LOG_INFO(TAG_MAIN, "CardWrite: %c", g_app.webSockData.states.cardWriterOK == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "FlashFS: %c", g_app.webSockData.states.flashOK == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "Influx: %c", g_app.webSockData.states.influx == true ? 'y' : 'n');
        // LOG_INFO(TAG_MAIN, "Modbus: %c", g_app.webSockData.states.modbusOK == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "MqTT: %c", g_app.webSockData.states.mqtt == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "TempSensor: %c", g_app.webSockData.states.tempSensorOK == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "TimeServer(NTP): %c", g_app.webSockData.states.timeServer == true ? 'y' : 'n');
        LOG_INFO(TAG_MAIN, "ForceHeating: %d", g_app.webSockData.setupData.forceHeating);
        LOG_INFO(TAG_MAIN, "LogReader: y");
        LOG_INFO(TAG_MAIN, "HeapSizeDiff after Initializing: %d", heapSize[1].heapSize - heapSize[0].heapSize);

        tft_clearScreen();
        vTaskDelay(pdMS_TO_TICKS(5000));
    }


    createAppTasks(credentials);

    LOG_INFO(TAG_MAIN, "Setup done - RTOS tasks started");
    // void appTask_setupSystemConfigMode();
}

void loop()
{
    const bool wifiConnected = WiFi.status() == WL_CONNECTED;
    if (g_otaConfigured && wifiConnected && !g_otaRunning)
    {
        ArduinoOTA.begin();
        g_otaRunning = true;
        LOG_INFO(TAG_MAIN, "OTA ready at %s:3232", WiFi.localIP().toString().c_str());
    }
    else if (g_otaRunning && !wifiConnected)
    {
        ArduinoOTA.end();
        g_otaRunning = false;
    }
    if (g_otaRunning) ArduinoOTA.handle();
    debugConsole_serviceNetwork();

    static uint32_t lastStatusLog = 0;
    const uint32_t now = millis();
    if (now - lastStatusLog >= 10000)
    {
        lastStatusLog = now;
        LOG_INFO(TAG_MAIN, "Current IP: %s", g_app.webSockData.setupData.currentIP);
        LOG_INFO(TAG_MAIN, "Free Heap: %u | Max Alloc: %u | Connects: %d | Free Stack: %d bytes",
            ESP.getFreeHeap(),
            ESP.getMaxAllocHeap(),
            WiFi.softAPgetStationNum(),
            uxTaskGetStackHighWaterMark(NULL)); // Falls im AP Modus
    }
    vTaskDelay(pdMS_TO_TICKS(20));
}
