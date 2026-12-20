#include "hotUpdate.h"
#include "influx.h"
#include <Arduino.h>
#include <WiFi.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "app_state.h"
#include "app_sync.h"
#include "esp_timer.h"
#include "app_monitor.h" 
#include "app_services.h"
#include "debugConsole.h"
#include "app_tasks.h"
#include "wlan.h"
#include "www.h"
#include "utils.h"
#include "energySource.h"
#if defined(FEATURE_MQTT) && defined(LOXONE_API)
#include "froniusMeter.h"
#endif
#ifdef LOXONE_API
#include "loxoneAsProvider.h"
#endif
/*

#include "app_services.h"

#include "debugConsole.h"

*/

// Das Signal-Bit: 1 = Internet da, 0 = Funkstille
#define WIFI_STA_CONNECTED_BIT BIT0 // Verbunden mit Router
#define WIFI_AP_ACTIVE_BIT BIT1     // ESP ist selbst ein Access Point
#define SYSTEM_CONFIG_MODE_BIT BIT2 // Wir sind im Einstellungs-Modus

static TaskHandle_t hTaskClock = NULL;
static TaskHandle_t hTaskNetwork = NULL;
static TaskHandle_t hTaskTemperature = NULL;
static TaskHandle_t hTaskEnergy = NULL;
#if defined(FEATURE_INFLUX) && FEATURE_INFLUX
static TaskHandle_t hTaskInflux = NULL;
#endif
static TaskHandle_t hTaskFroniusMeter = NULL;
static TaskHandle_t hTaskPid = NULL;
static TaskHandle_t hTaskWeb = NULL;
static TaskHandle_t hTaskMaintenance = NULL;
static TaskHandle_t hTaskWatchdog = NULL;
static TaskHandle_t hTaskWifi = NULL;
static TaskHandle_t hTaskPhasenSchnittBlink = NULL;
static TaskHandle_t hTaskErrorBlink = NULL;

EventGroupHandle_t wifi_event_group = NULL;
static QueueHandle_t setupQueue = nullptr;

/* extern "C"
{
    void vTaskList(char *buffer);
} */
extern "C" uint32_t ulGetRunTimeCounterValue(void)
{
    return (uint32_t)(esp_timer_get_time()); // µs
}

extern "C" void vConfigureTimerForRunTimeStats(void)
{
    // nothing needed for ESP32
}

static void taskClock(void* pvParameters)
{
    int wdId = watchdogRegister("Clock", TASK_CLOCK_INTERVAL * 2);
    uint32_t lastClock = 0;
    bool firstClock = true;

    for (;;)
    {
        watchdogKick(wdId);
        const uint32_t now = millis();
        if (firstClock || uint32_t(now - lastClock) >= TASK_CLOCK_INTERVAL) {
            serviceClock();
            lastClock = now;
            firstClock = false;
        }
        serviceMqtt();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static void taskPhasenSchnittBlink(void* pvParameters)
{
    int wdId = watchdogRegister("PhasenSchnittBlink", TASK_BLINK_INTERVALL * 2);

    for (;;)
    {
        watchdogKick(wdId);
        unsigned delayTime = servicePhasenSchnittBlink();
        vTaskDelay(pdMS_TO_TICKS(delayTime));
    }
}

static void taskErrorBlink(void* pvParameters)
{
    int wdId = watchdogRegister("ErrorBlink", TASK_BLINK_INTERVALL * 2);

    for (;;)
    {
        watchdogKick(wdId);
        uint8_t delayT = serviceErrorBlink();
        vTaskDelay(pdMS_TO_TICKS(delayT));
    }
}

static void taskNetwork(void* pvParameters)
{
    int wdId = watchdogRegister("Network", TASK_NETWORK_MONITOR_INTERVAL * 2);

    for (;;)
    {
        watchdogKick(wdId);

        EventBits_t uxBits = xEventGroupWaitBits(wifi_event_group, WIFI_STA_CONNECTED_BIT, pdFALSE, pdTRUE, pdMS_TO_TICKS(100));

        if ((uxBits & WIFI_STA_CONNECTED_BIT) != 0)
        {
            serviceNetworkSupervisor();
        }
        vTaskDelay(pdMS_TO_TICKS(TASK_NETWORK_MONITOR_INTERVAL));
    }
}

static void taskTemperature(void* pvParameters)
{
    int wdId = watchdogRegister("Temperature", TASK_TEMPERATURE_INTERVAL);

    for (;;)
    {
        watchdogKick(wdId);
        serviceTemperature();
        vTaskDelay(pdMS_TO_TICKS(TASK_TEMPERATURE_INTERVAL));
    }
}

static void taskEnergy(void* pvParameters)
{
    int wdId = watchdogRegister("Energy", TASK_MODBUS_AMISREADER_INTERVAL * 2);
    uint32_t lastAttempt = 0;
    bool attempted = false;
    bool wasNight = false;
    uint32_t configRevision = 0;
    for (;;)
    {
        watchdogKick(wdId);
        const uint32_t revision = setupAppliedRevision();
        if (revision != configRevision) { attempted = false; configRevision = revision; }
        serviceEnergySourceRegistration();
        const uint32_t interval = getAdaptiveEnergyInterval();
        if (interval == 0) {
            wasNight = true;
        } else {
            const uint32_t now = millis();
            if (wasNight) attempted = false; // fresh read immediately after night
            wasNight = false;
            bool mqttSamplePending = false;
#ifdef LOXONE_API
            EnergySource* source = g_activeSource.load();
            if (source && source->type() == EnergySourceType::SOURCE_LOXONE)
                mqttSamplePending = static_cast<LoxoneAsProvider*>(source)->hasPendingSample();
#endif
            if ((!attempted || uint32_t(now - lastAttempt) >= interval || mqttSamplePending) &&
                (xEventGroupGetBits(wifi_event_group) & WIFI_STA_CONNECTED_BIT)) {
                serviceEnergy();
                lastAttempt = millis();
                attempted = true;
                getAdaptiveEnergyInterval(); // apply the newly published sample
            }
        }
        // Keep watchdog and night transitions responsive even with 5-minute polling.
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

#if defined(FEATURE_INFLUX) && FEATURE_INFLUX
static void taskInflux(void* pvParameters)
{
    (void)pvParameters;
    const int wdId = watchdogRegister("Influx", 120000);
    for (;;) {
        watchdogKick(wdId);
        influx_service();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
#endif

#if defined(FEATURE_MQTT) && defined(LOXONE_API)
static void taskFroniusMeter(void *pvParameters)
{
    (void)pvParameters;
    const int wdId = watchdogRegister("FroniusMeter", 120000);
    constexpr uint32_t intervalMs = 60000;
    uint32_t lastPoll = 0;
    uint32_t lastRevision = 0;
    bool attempted = false;
    for (;;) {
        watchdogKick(wdId);
        const uint32_t now = millis();
        const uint32_t revision = setupAppliedRevision();
        if (!attempted || revision != lastRevision || uint32_t(now - lastPoll) >= intervalMs) {
            froniusMeterPoll();
            lastPoll = millis();
            lastRevision = revision;
            attempted = true;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
#endif

static void taskPid(void* pvParameters)
{

    int wdId = watchdogRegister("Pid", 10000);
    for (;;)
    {
        watchdogKick(wdId);
        servicePid();
        vTaskDelay(pdMS_TO_TICKS(TASK_PID_INTERVAL));
    }
}

static void taskWeb(void* pvParameters)
{
    int wdId = watchdogRegister("Web", TASK_WEBSOCKET_INTERVAL * 50);

    for (;;)
    {

        xEventGroupWaitBits(wifi_event_group, WIFI_STA_CONNECTED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
        bool heartbeatDue = false;
        bool activeStreaming = isStreamingAllowed(heartbeatDue);
        if (activeStreaming)
        {

            watchdogKick(wdId);
            serviceWeb();
        }
        else if (heartbeatDue)
        {
            // NACHT-MODUS (Heartbeat): Nur den allerneuesten Stand senden
            watchdogKick(wdId);
            serviceWeb();
        }
        else
        {
            LOG_DEBUG(TAG_APP_SERVICES, "Nachtmodus: Kein Streaming, kein Heartbeat fällig");
            vTaskDelay(pdMS_TO_TICKS(TASK_WEBSOCKET_INTERVAL));
        }
        // MQTT measurements arrive independently of the normal energy polling.
        // Stream their published values promptly without changing other sources.
        const EnergySource* source = g_activeSource.load();
        const uint32_t streamInterval = source && source->type() == EnergySourceType::SOURCE_LOXONE
            ? 2000U : TASK_WEBSOCKET_INTERVAL;
        vTaskDelay(pdMS_TO_TICKS(streamInterval));
    }
}

static void taskMaintenance(void* pvParameters)
{
    int wdId = watchdogRegister("Maintenance", 100000);
    for (;;)
    {
        watchdogKick(wdId);
        serviceMaintenance();
        vTaskDelay(pdMS_TO_TICKS(TASK_MAINTANANCE_INTERVAL));
    }
}

void appTasks_init(bool apMode)
{
    if (wifi_event_group == nullptr) wifi_event_group = xEventGroupCreate();

    if (wifi_event_group == NULL)
    {
        LOG_INFO(TAG_APP_TASKS, "app_task: Event Group konnte nicht erstellt werden! Zu wenig RAM?");
        while (1)
            ; // Stop hier, sonst Crash in den Tasks
    }
    if (apMode)
    {
        xEventGroupClearBits(wifi_event_group, WIFI_STA_CONNECTED_BIT | SYSTEM_CONFIG_MODE_BIT);
        xEventGroupSetBits(wifi_event_group, WIFI_AP_ACTIVE_BIT);
        LOG_INFO(TAG_APP_TASKS, "Starting in AP mode, no WiFi connection will be attempted");
        return;
    }

    LOG_INFO(TAG_APP_TASKS, "Starting in normal mode, waiting for WiFi connection...");
    xEventGroupClearBits(wifi_event_group, WIFI_AP_ACTIVE_BIT);
    xEventGroupSetBits(wifi_event_group, SYSTEM_CONFIG_MODE_BIT); // Alle Tasks laufen lassen, auch ohne WiFi
}

void appTask_setupAPMode()
{
    // WiFi.mode(WIFI_AP);
    // WiFi.softAP("ESP32-Config-Portal", "12345678");
    xEventGroupClearBits(wifi_event_group, WIFI_STA_CONNECTED_BIT);
    xEventGroupClearBits(wifi_event_group, SYSTEM_CONFIG_MODE_BIT);
    xEventGroupSetBits(wifi_event_group, WIFI_AP_ACTIVE_BIT);

    LOG_INFO(TAG_APP_TASKS, "appTask_setupAPMode: AP Mode aktiv: 192.168.4.1");
}
void appTask_setupWifoMode()
{
    xEventGroupClearBits(wifi_event_group, WIFI_AP_ACTIVE_BIT);
    xEventGroupClearBits(wifi_event_group, SYSTEM_CONFIG_MODE_BIT);
    xEventGroupSetBits(wifi_event_group, WIFI_STA_CONNECTED_BIT); //

    LOG_INFO(TAG_APP_TASKS, "appTask_setupWifoMode: Normaler Modus, WiFi-Verbindung wird aufgebaut");
}

void appTask_setupSystemConfigMode()
{
    xEventGroupClearBits(wifi_event_group, WIFI_STA_CONNECTED_BIT);
    xEventGroupClearBits(wifi_event_group, WIFI_AP_ACTIVE_BIT);
    xEventGroupSetBits(wifi_event_group, SYSTEM_CONFIG_MODE_BIT); // Alle Tasks laufen lassen, auch ohne WiFi
    LOG_INFO(TAG_APP_TASKS, "appTask_setupSystemConfigMode: System-Config Mode aktiv, Warte auf Setup-Daten");
}

class WiFiConnectionManager
{
  public:
    explicit WiFiConnectionManager(WifiCredentials *credentials)
        : creds(credentials)
    {
    }

    void run()
    {
        // int wdId = watchdogRegister("WiFi", 10000);

        LOG_INFO(TAG_APP_TASKS, "WiFi-Manager gestartet auf Core 0");

        while (1)
        {
            // In configuration mode WiFi.begin() would switch the radio away
            // from the AP and repeatedly reset the driver's connection state.
            if (!creds->hasStaCredentials)
            {
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
            if (WiFi.status() != WL_CONNECTED && !connect())
            {
                vTaskDelay(pdMS_TO_TICKS(10000));
                continue;
            }
            publishConnectedState();

            // Alle 5 Sekunden prüfen, wenn alles ok ist
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }

  private:
    bool connect()
    {
        xEventGroupClearBits(wifi_event_group, WIFI_STA_CONNECTED_BIT);
        LOG_INFO(TAG_APP_TASKS,
                 "WLAN attempt: SSID=%s status=%d (password hidden)",
                 creds->ssid, WiFi.status());
        // Only this task starts reconnect attempts; Arduino auto reconnect is
        // disabled.
        WiFi.begin(creds->ssid, creds->password);
        for (int retry = 0; WiFi.status() != WL_CONNECTED && retry < 30;
             ++retry)
            vTaskDelay(pdMS_TO_TICKS(500));
        if (WiFi.status() == WL_CONNECTED) return true;

        LOG_ERROR(TAG_APP_TASKS,
                  "WiFi Reconnect fehlgeschlagen. Neuer Versuch in 10s...");
        // Scan only after a finished attempt, at most once per five minutes.
        const uint32_t nowMs = millis();
        if (!lastScanMs || uint32_t(nowMs - lastScanMs) >= 300000)
        {
            wifi_scan_network(creds->ssid);
            lastScanMs = millis();
        }
        return false;
    }

    void publishConnectedState()
    {
        // Retire the setup AP when the station eventually connects.
        const bool wasStaReady = (xEventGroupGetBits(wifi_event_group) &
                                  WIFI_STA_CONNECTED_BIT) != 0;
        if (xEventGroupGetBits(wifi_event_group) & WIFI_AP_ACTIVE_BIT)
        {
            if (www_stopSetupAP() && WiFi.status() == WL_CONNECTED)
                appTask_setupWifoMode();
        }
        if (WiFi.status() == WL_CONNECTED && !wasStaReady)
        {
            wifi_logConnection("reconnect");
            xEventGroupSetBits(wifi_event_group, WIFI_STA_CONNECTED_BIT);
        }
        if (WiFi.status() != WL_CONNECTED) return;
        const String staIp = WiFi.localIP().toString();
        if (appLockConfig(100))
        {
            strlcpy(g_app.webSockData.setupData.currentIP, staIp.c_str(),
                    sizeof(g_app.webSockData.setupData.currentIP));
            appUnlockConfig();
        }
        if (appLockData(100))
        {
            g_app.webSockData.states.networkOK = true;
            appUnlockData();
        }
    }

    WifiCredentials *creds;
    uint32_t lastScanMs = 0;
};

static void taskWiFi(void *pvParameters)
{
    WiFiConnectionManager connection(
        static_cast<WifiCredentials *>(pvParameters));
    connection.run();
}
/*
            MONITORING-TASK: Zeigt alle 2 Sekunden die Task-Liste und den freien Heap an. Hilfreich für Debugging und Performance-Überwachung.
*/

bool appTask_epromWriter(std::unique_ptr<Setup> setup)
{
    if (setupQueue == nullptr)
    {
        LOG_ERROR(TAG_APP_SERVICES, "Setup Queue is not initialized!");
        return false;
    }
    if (!setup)
    {
        LOG_ERROR(TAG_APP_SERVICES, "Setup pointer is null.");
        return false;
    }
    Setup* rawPtr = setup.release();
    if (xQueueSend(setupQueue, (const void*)rawPtr, pdMS_TO_TICKS(5000)) != pdPASS)
    {
        LOG_ERROR(TAG_APP_SERVICES, "Failed to send setup to queue");
        delete rawPtr;
        return false;
    }
    return true;
}

static void taskEpromWriter(void* pv)
{
    // er lokale Puffer, in den die Queue schreibt. Er wird dann in der Queue empfangen und in den Eprom geschrieben. So muss nicht die ganze Struktur in die Queue, sondern nur ein Zeiger auf den lokalen Puffer.
    LOG_INFO(TAG_APP_SERVICES, "app_services::serviceEpromStore - started");
    Setup* receivedPtr;
    while (true)
    {

        if (xQueueReceive(setupQueue, &receivedPtr, portMAX_DELAY))
        {
            serviceEpromStore(receivedPtr);

            LOG_INFO(TAG_AJAX, "Setup stored async");
        }
    }
}

static void taskSimpleMonitor(void* pv)
{
    for (;;)
    {
        LOG_INFO("MON", "----- STACK MONITOR -----");

        /* for (int i = 0; i < getRegisteredTaskCount(); i++)
        {
            TaskEntry &entry = getTaskHandle(i);
            TaskHandle_t h = entry.handle;

            if (h != NULL)
            {
                if (entry.name == NULL || entry.name[0] == '\0')
                {
                    LOG_ERROR("MON", "Task %d hat keinen Namen!", i);

                }
                else
                {
                    LOG_DEBUG("MON", "Checking task: %s", entry.name);
                    uint32_t stack = uxTaskGetStackHighWaterMark(h) * 4;


                    if (stack < 300)
                    {
                        LOG_ERROR("MON", "%s STACK CRITICAL!", entry.name);
                    }
                }
            }
            else
            {
                LOG_ERROR("MON", "%s NOT RUNNING", entry.name);
            }
        } */

        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}

// KR-2: Reliable task creation helper with retry + fallback
static bool createTask(const char* name, TaskFunction_t func, const char* taskName,
                      uint32_t stackSize, void* params, UBaseType_t priority,
                      TaskHandle_t* handle, BaseType_t coreID, bool critical = true)
{
    for (int attempt = 1; attempt <= 3; attempt++)
    {
        if (xTaskCreatePinnedToCore(func, taskName, stackSize, params, priority, handle, coreID) == pdPASS)
        {
            if (handle) registerTask(name, *handle);
            LOG_INFO(TAG_APP_TASKS, "  [OK] %s created (%s core %d)", taskName, name, (int)coreID);
            return true;
        }
        LOG_WARNING(TAG_APP_TASKS, "  [Retry %d/3] %s creation failed — %d bytes free heap",
                    attempt, taskName, (int)esp_get_free_heap_size());
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    LOG_ERROR(TAG_APP_TASKS, "FATAL: %s (%s) could not be created after 3 attempts — heap: %d bytes",
              taskName, name, (int)esp_get_free_heap_size());
    if (critical)
    {
        LOG_ERROR(TAG_APP_TASKS, "System restart scheduled ...");
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_restart();
    }
    return false;
}

void createAppTasks(WifiCredentials& credentials)
{
    // Initialisierung der Gruppe

    if (wifi_event_group == NULL)
    {
        wifi_event_group = xEventGroupCreate();
    }
    if (setupQueue == nullptr)
    {
        setupQueue = xQueueCreate(2, sizeof(Setup*));
        if (!setupQueue)
        {
            LOG_ERROR(TAG_APP_SERVICES, "Queue creation failed");
            return;
        }

        /// wdMutex = xSemaphoreCreateMutex();

        LOG_INFO(TAG_APP_TASKS, "main:: Creating App Tasks, but waiting 3 seconds for setup to be done");
        vTaskDelay(pdMS_TO_TICKS(3000));
        // WARTEN, bis setup() fertig ist
        LOG_INFO(TAG_APP_TASKS, "main:: Creating App Tasks");

        // ── CORE 0 ────────────────────────────────────────────────────────
        createTask("Web",           taskWeb,                "taskWeb",               16384, nullptr, 1, &hTaskWeb, 0);
        createTask("Maintenance",   taskMaintenance,        "taskMaintenance",         8192, nullptr, 1, &hTaskMaintenance, 0);
        createTask("WiFi",          taskWiFi,               "taskWiFi",                8192, (void*)(&credentials), 2, &hTaskWifi, 0);
        createTask("Watchdog",      taskWatchdog,           "taskWatchdog",            6144, nullptr, 1, &hTaskWatchdog, 0);

        // ── CORE 1 ────────────────────────────────────────────────────────
        createTask("Clock",         taskClock,              "taskClock",               8192, nullptr, 1, &hTaskClock, 1);
        createTask("Network",       taskNetwork,            "taskNetwork",             8192, nullptr, 2, &hTaskNetwork, 0);
        createTask("Temperature",   taskTemperature,        "taskTemperature",         6144, nullptr, 2, &hTaskTemperature, 1);
        createTask("Energy",        taskEnergy,             "taskEnergy",              8192, nullptr, 2, &hTaskEnergy, 1);
#if defined(FEATURE_INFLUX) && FEATURE_INFLUX
        createTask("Influx",        taskInflux,             "taskInflux",              8192, nullptr, 1, &hTaskInflux, 1);
#endif
#if defined(FEATURE_MQTT) && defined(LOXONE_API)
        createTask("FroniusMeter", taskFroniusMeter, "taskFroniusMeter", 8192, nullptr, 1, &hTaskFroniusMeter, 1);
#endif
        createTask("PID",           taskPid,                "taskPid",                16384, nullptr, 2, &hTaskPid, 1);

        // ── Blink-Tasks ───────────────────────────────────────────────────
        createTask("PhasenSchnitt", taskPhasenSchnittBlink,  "taskPhasenSchnittBlink", 8192, nullptr, 2, &hTaskPhasenSchnittBlink, 1);
        createTask("ErrorBlink",    taskErrorBlink,          "taskErrorBlink",          8192, nullptr, 2, &hTaskErrorBlink, 1);

        // ── Support-Tasks (non-critical) ──────────────────────────────────
        createTask("EpromWriter",   taskEpromWriter,         "taskEpromWriter",         4096, nullptr, 1, nullptr, tskNO_AFFINITY, false);
        createTask("RuntimeMon",    taskSimpleMonitor,       "taskRuntimeMon",          8192, nullptr, 1, nullptr, tskNO_AFFINITY, false);
    }
}
