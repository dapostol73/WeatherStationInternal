#ifndef _NETWORK_MANAGER_H_
#define _NETWORK_MANAGER_H_

#include <WiFiEspAT.h>

#include "ApplicationSettings.h"

//#define RESET_ESPAT_MODULE

class NetworkManager
{
    private:
        // 42 bytes each, on the stack during a scan
        static const uint8_t SCAN_MAX_RESULTS = 10;

        bool findStrongestAccessPoint(const char* ssid, uint8_t* bssid);
        bool joinAccessPoint(const WiFiConnection &wiFiConnection, const uint8_t* bssid);

    public:
        NetworkManager();
        bool init();
        bool isConnected();
        int scanSettingsID(ApplicationSettings* aSettings, uint16_t nSettings);
        bool connectWiFi(WiFiConnection wiFiConnection, uint16_t retryAttempts = 5, uint16_t retryDelay = 60);
        String sendATcommand(const char *atCommand, unsigned long milliseconds = 1000UL);
        String getLocalIP();
};

#endif