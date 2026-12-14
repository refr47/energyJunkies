#pragma once

#include <WiFi.h>
#include "defines.h"

struct WifiDiagnostics {
    uint32_t disconnectCount;
    uint32_t apFallbackCount;
    int lastDisconnectReason;
};

bool wifi_init(Setup &setup);
void wifi_logConnection(const char *source);
void wifi_recordApFallback();
WifiDiagnostics wifi_getDiagnostics();
void wifi_scan_network(const char *configuredSsid = nullptr);
void wifi_getLocalIP(char **pBuffer16);
bool wifi_isStillConnected();

// bool wifi_tryToReconnect(char **);
