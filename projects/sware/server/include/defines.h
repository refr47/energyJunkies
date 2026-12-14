#pragma once
#include <Arduino.h>
#include "energyPolling.h"
#include "gridDemandAspect.h"
#include "gridLoads.h"
#include "heatingPlan.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <WiFi.h>
#include <arpa/inet.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>

// influx, curTime:
#define NtpServer1 "pool.ntp.org"
#define NtpServer2 "time.nist.gov"
#define EUROPE_VIENNA_TZ "CET-1CEST,M3.5.0,M10.5.0/3" // https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv
#define NET_HOSTNAME "E-Junkies.at"

#define LEN_WLAN 30
#define MODBUS_PORT "502"   
#define LEN_INVERTER 16

#define AMIS_KEY_LEN 35
#define AMIS_HOST_LEN 50
#define MQTT_HOST_LEN 50
#define MQTT_USER_LEN 25
#define MQTT_PASS_LEN 25
#define INFLUX_HOST_LEN 50
#define INFLUX_TOKEN_LEN 95
#define INFLUX_ORG_LEN 30
#define INFLUX_BUCKET_LEN 30

#define HEATING_OFF 10
#define HEATING_ON_PHASE_1 1
#define HEATING_ON_PHASE_1_2 2
#define HEATING_ON_PHASE_1_2_3 3
#define HEATING_AUTOMATIC 0

#define AKKU_PRIORITY_PRIMARY '1'
#define AKKU_PRIORITY_SUBORDINATED '2'


#define EMPTY_VALUE_IN_SETUP "---"

#define JSON_OBJECT_SETUP_LEN 1024 /// www.cpp,

/* ── Legacy-Defines (MB_CONTAINER entfaellt, EnergyState direkt) ──
   INVERTER_DATA, METER_DATA, AKKU_STATE, AKKU_STRG sind entfaellt.
   Direkt: g_app.webSockData.energyState.p_grid, .p_pv, .soc, .p_akku  ── */
   // #define FRONIUS webSockData.fronius_SOLAR_POWERFLOW

   /* ****************** SOCKETS *****************/
   // length of ip address string
#define IP_LENGTH 64
// host name length
#define HOSTNAME_LENGTH 64
// length of the resource identifier
#define RESOURCE_LENGTH 64
// HTTP rest API request length
#define REQUEST_LENGTH 64
// length of json object key
#define KEY_LENGTH 32
#define TARGET_NAME_LEN 24
/*  shelly*/
#define SHELLY_MAC_ADDR_LEN 13
#define SHELLY_MAX_DEVICE_NAME_LENGTH 40
#define SHELLY_METHODE_LEN 64
#define SHELLY_ERROR_CONTAINER_LEN 128

/*    sock*/
#define REST_TARGET_COUNT 2
#define AMIS_READER_INDEX 0
#define FRONIUS_SOLAR_API_INDEX 1
#define AMIS_VALUE_COUNT 3
#define FRONIUS_VALUE_COUNT 6

// esp logging system
#ifndef TAG
#define TAG "E-JUNKIES"
#endif
#define LOG_LEVEL ESP_LOG_INFO
#define MY_ESP_LOG_LEVEL ESP_DEBUG

#include "debugConsole.h"
#include "modbusRegister.h"

#define DEFAULT_IP_ACCESS_POINT "192.168.4.1"

enum ControlMode
{
    MODE_OFF,        // Alles aus (Max Temp erreicht)
    MODE_LEGIONELLA, // Vollgas (Legionellen-Programm)
    MODE_MIN_TEMP,   // Vollgas (Frostschutz / Min-Temp)
    MODE_MANUAL,     // Manuelle Steuerung
    MODE_AUTO,       // RL / PID Controller übernimmt
    MODE_PLAN        // Tagesplan mit begrenzter Leistung
};

#define UDP_LOCAL_PORT 5683
#define UDP_SHELLY_DEFAULT_PORT 5683
/* shelly*/
#ifdef SHELLY
#define SHELLY_ERROR_CONTAINER_LEN 128
#define SHELLY_SHELLY_METHODE_LEN 64

#define TROCKNER_shellyIndex 0
#define POOL_PUMPE_shellyIndex 1
#define POOL_WPUMPE_shellyIndex 2

#define TROCKNER_SHELLY_ID 10
#define POOL_PUMPE_SHELLY_ID 11
#define POOL_WPUMPE_SHELLY_ID 12

#define SHELLY_DEVICES POOL_WPUMPE_shellyIndex + 1
#endif
#define TEMPERATURE_SIZE 100
#define SUNDAY_LIGHT_SIZE 100
#define DAILY_VALUES_SIZE 100

#define LOG_BUFFER_SIZE 60
// #defin


typedef struct {
    char influxHost[INFLUX_HOST_LEN + 1];
    char influxToken[INFLUX_TOKEN_LEN + 1];
    char influxOrg[INFLUX_ORG_LEN + 1];
    char influxBucket[INFLUX_BUCKET_LEN + 1];
} INFLUX_SETUP;


typedef struct {
    char mqttHost[MQTT_HOST_LEN + 1];
    char mqttUser[MQTT_USER_LEN + 1];
    char mqttPass[MQTT_PASS_LEN + 1];
} MQTT_SETUP;


typedef struct
{
    char ssid[LEN_WLAN + 1];
    char passwd[LEN_WLAN + 1];

    unsigned int heizstab_leistung_in_watt;
    unsigned int phasen_leistung_in_watt; // heizstab_leistung_in_watt  pre calculation #define LOG_BUFFER_SIZE 256@see: eprom_getSetup
    unsigned int tempMaxAllowedInGrad;
    unsigned int tempMinInGrad;
    // unsigned int ipInverter;
    char inverter[INET_ADDRSTRLEN + 1];
    char currentIP[INET_ADDRSTRLEN + 1];

    bool akku;
    short akkuPriori; // 0=Heizpatrone zuerst, 1=Akku zuerst; keine Akkuentladung
    // unsigned int pid_min_time_without_contoller_inMS;
    unsigned int legionellenDelta;
    unsigned int legionellenMaxTemp;

    INFLUX_SETUP influxSetup;
    MQTT_SETUP mqttSetup;
    // unsigned int pid_powerWhichNeedNotConsumed; // Wieviel müss übrig bleiben
    //  bool pidChanged;
    //  unsigned int ipAmisReaderHost;
    char amisKey[AMIS_KEY_LEN + 1];
    char amisReaderHost[INET_ADDRSTRLEN + 1];

    //char loxoneHost[INET_ADDRSTRLEN + 1];




    double epsilonML_PinManager;
    int forceHeating;
    short forceHeatingStop;
    unsigned int wattSetupForTest;
    bool setupChanged;
    bool mqttEnabled;
    unsigned short mqttPort;
    bool influxEnabled;
    EnergyPollingConfig energyPolling;
    GridDemandConfig gridDemand;
    HeatingPlanConfig heatingPlan;

} Setup;

typedef struct
{
    bool alarm;
    int sensor1;
    int sensor2;
} TEMPERATURE;

typedef struct energyState
{
    double p_grid;       // Netz (W), neg = Einspeisung, pos = Bezug
    double p_load;       // Hauslast (W), neg = Verbrauch
    double p_pv;         // PV-Ertrag (W)
    double soc;          // Batterie SoC (%)
    double p_akku;       // Batterieleistung (W), neg = laden
    bool valid = false; // false on read failure, expiry or night pause
    bool saving = false; // automatic heating limited to minimum temperature
    bool night = false;
    uint32_t sampledAt = 0; // millis(), last successful measurement
    uint32_t sampleSequence = 0; // 0 = no successful measurement yet
    int heaterPowerAtSample = 0; // Applied heater output when sample was received
} ENERGY_STATE;

// ── MB_CONTAINER: nur fuer Modbus-Infrastruktur (mb_readInverter)
//     Der aktive Pfad (PID/WebSocket/Influx/TFT) nutzt ENERGY_STATE.
//     MB_CONTAINER bleibt als Modbus-Interface, wird aber nicht mehr
//     in WEBSOCK_DATA eingebettet.
// ────────────────────────────────────────────────────────────────────
typedef struct mbContainer
{
    INVERTER_SUM_VALUE_t inverterSumValues;
    METER_VALUE_t meterValues;
    AKKU_STATE_VALUE_t akkuState;
    AKKU_STRG_VALUE_t akkuStr;
} MB_CONTAINER;

typedef struct pidContaienr
{

    double mCurrentPower;
    int mAnalogOut;
    int powerNotUseable; // power, die nicht verbraucht werden darf
    int PID_PIN1;
    int PID_PIN2;

    // ── Wetter-Prediction (immer vorhanden, Dummy-Werte wenn WEATHER_API aus) ──
    int weatherBonus;        // Preheat-Bonus in °C (0..WEATHER_PREHEAT_MAX_BONUS)
    float weatherPvRatio;    // heute/morgen PV-Verhältnis [0..2]
    float weatherCloudAvg;   // Wolken-Mittelwert [0..1]  (0=klar, 1=bedeckt)
    float weatherOutTemp;    // Aussentemperatur [°C]
    int forecastTodayWh;
    int forecastRemainingTodayWh;
    int forecastTomorrowWh;
    int forecastDayAfterTomorrowWh;
    bool forecastValid;
    int64_t forecastValidUntil;
    int availableHeatingPowerW;
#ifdef TINYNN_ENABLE
    float tinyNN_preheat_score;  // NN Preheat-Wahrscheinlichkeit [0.0..1.0] 
    float tinyNN_buffer_pct;     // NN Energiebudget-Füllung [0.0..1.0]
#endif
} PID_CONTAINER;

typedef struct _LIFE_DATA
{
    long tempLimitReached; // timestamp
    long heatingLastTime;

} LIFE_DATA;

typedef struct _STATES
{
    bool cardWriterOK;
    bool networkOK;
    bool modbusOK;
    bool flashOK;
    bool tempSensorOK;
    bool tempUnderflow;
    bool device;
    bool loxone;
    bool timeServer;
    bool influx;
    bool mqtt;
    bool boilerHeating; // on or off
    //unsigned int heating;
    bool wattBiasForTest; // only for testing, overrides available watt in PinManager::preCheck
} STATES;

typedef struct _FRONIUS_SOLAR_POWERFLOW
{
    double p_akku;            // Site: Lade/Entladeleistung Akku (W), - = laden, + = entladen
    double p_grid;            // Site: Netzleistung (W)
    double p_load;            // Site: Hauslast (W)
    double p_pv;              // Site: PV-Leistung (W)
    double soc;               // Inverter[1].SOC: Ladezustand Batterie (%)   
    double e_day;             // Inverter[1].E_Day: Tagesertrag (Wh)
    double e_total;           // Inverter[1].E_Total: Gesamtertrag (Wh)
    unsigned int rel_Autonomy;
    unsigned int rel_SelfConsumption;
} FRONIUS_SOLAR_POWERFLOW;

typedef struct _AMIS_READER
{
    long absolutImportInkWh;
    long absolutExportInkWh;
    long consumptionInWatt;
    long exportInWatt;
    long saldo;

} AMIS_READER;
/* shelly */
typedef struct
{
    bool wasOn;
} SHELLY_SWITCH;
typedef struct
{
    bool errorHappend;
    unsigned int id;
    char usedMethod[SHELLY_METHODE_LEN];
    char errorMessage[SHELLY_ERROR_CONTAINER_LEN];
} ERROR_CONTAINER;

typedef struct
{
    double currentConsumption;
    double currentAmpere;
    double collectedConsumption;
} SHELLY_STATUS;

typedef union
{
    SHELLY_STATUS status;
    SHELLY_SWITCH switchStatus;
} SHELLY_RESPONSE;

typedef struct
{
    char ip[INET_ADDRSTRLEN];
    char mac[SHELLY_MAC_ADDR_LEN];
    char name[SHELLY_MAX_DEVICE_NAME_LENGTH];
    unsigned int port;
} SHELLY_DEVICE;

#define SHELLY_DEVICE_LEN sizeof(SHELLY_DEVICE)

typedef struct
{
    unsigned int id;
    char ip[INET_ADDRSTRLEN];
    bool sent, received;
    long long timestamp64Sent;
    ERROR_CONTAINER* errorContainer;
    SHELLY_DEVICE shellyDevice;
    SHELLY_RESPONSE response;
} SHELLY_OBJ;

typedef struct
{
    SHELLY_DEVICE* shellyDevice;
    ERROR_CONTAINER* errorContainer;
    bool valid;
} ALL_SHELLY_DEVICES;

struct __attribute__((packed)) LogEntry
{
    uint32_t ts;
    uint8_t state;
    int16_t power;
    uint8_t pwm;
    int16_t temp;
};

struct RingBuffer
{
    LogEntry buffer[LOG_BUFFER_SIZE];

    volatile uint16_t writeIndex = 0;
    volatile uint16_t readIndex = 0;
    // Speicher für den letzten Zustand, der TATSÄCHLICH in den Buffer geschrieben wurde
    LogEntry lastAddedEntry;
    uint32_t lastAddedTime = 0;
    bool firstEntryMade = false;

    volatile bool active = true;
    SemaphoreHandle_t mutex; // Mutex für thread-sicheren Zugriff
};

typedef struct _WEBSOCK
{
    ENERGY_STATE energyState;
    GridDemandState gridDemand;
    GridLoadsState gridLoads;
    HeatingPlanState heatingPlan;
    // Setup setup;
    TEMPERATURE temperature;
    PID_CONTAINER pidContainer;
    STATES states;
    Setup setupData;

    FRONIUS_SOLAR_POWERFLOW fronius_SOLAR_POWERFLOW;
    RingBuffer logBuffer;
    AMIS_READER amisReader;
#ifdef SHELLY
    SHELLY_OBJ shellyObj[SHELLY_DEVICES];
#endif

} WEBSOCK_DATA;

typedef WEBSOCK_DATA& (*CALLBACK_GET_DATA)();
typedef bool& (*CALLBACK_SET_SETUP_CHANGED)(bool);

typedef struct
{
    // (start) index of source register
    char key[KEY_LENGTH];
    // index of destination field element
    int valueIndex;
} KEY_VALUE_MAP_t;

typedef struct
{
    // rest API target name
    char text[TARGET_NAME_LEN];
    // host name of the rest API target
    char hostname[HOSTNAME_LENGTH];
    // server details
    struct sockaddr_in serverAddr;
    // rest API port
    uint16_t port;
    // rest API resource identifier
    char resource[RESOURCE_LENGTH];
    // complete rest API HTTP request
    char request[REQUEST_LENGTH];
    // file descriptor of connection socket
    int socketFd;
    // number of values to build from json object
    int valueCount;
    // json object key to values mapping array
    KEY_VALUE_MAP_t* mapping;

    WiFiClient localClient;
} HTTP_REST_TARGET_t;

typedef void (*GET_JSON_DATA)(HTTP_REST_TARGET_t*, char*, WEBSOCK_DATA&);

#ifdef WEATHER_API
typedef struct _WHEATER_DATA
{
    double temperature[TEMPERATURE_SIZE];
    double daylight[SUNDAY_LIGHT_SIZE];
    time_t sunrise[DAILY_VALUES_SIZE];
    time_t sunset[DAILY_VALUES_SIZE];
    double uvIndex[DAILY_VALUES_SIZE];
} WHEATER_DATA;
#endif
