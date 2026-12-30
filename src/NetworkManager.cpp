#include "NetworkManager.h"


NetworkManager::NetworkManager()
{
}

bool NetworkManager::init()
{
	#ifdef SERIAL_LOGGING
	Serial.println(F("Intializing WiFi module."));
	#endif

	WiFi.init(&Serial3);
	delay(1000);

	// On inital firmware flash, ESP AT module 
	// may need to be reset to factory defaults.
	#ifdef RESET_ESPAT_MODULE
		#ifdef SERIAL_LOGGING
		Serial.println(F("Resetting ESP AT module to factory defaults."));
		#endif
		sendATcommand("AT", 2000);
		sendATcommand("AT+RESTORE", 2000);
		sendATcommand("AT+RST", 2000);
		sendATcommand("AT+CWMODE=1", 2000);
		sendATcommand("AT+RST", 2000);
		sendATcommand("AT+GMR", 2000);
	#endif

	WiFi.sleepMode(WIFI_NONE_SLEEP);
	WiFi.setAutoConnect(true);

	if (WiFi.status() == WL_NO_SHIELD)
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Communication with WiFi module failed!"));
		#endif
		// don't continue
		return false;
	}

	return true;
}

bool NetworkManager::isConnected()
{
	return (WiFi.status() == WL_CONNECTED);
}

int NetworkManager::scanSettingsID(ApplicationSettings* appSettings, uint16_t numOfSettings)
{
	#ifdef SERIAL_LOGGING
	Serial.println(F("Scanning for WiFi SSID."));
	#endif
	uint8_t id = 0;

	if (numOfSettings < 2)
	{

		if (numOfSettings == 1)
		{
			appSettings[id].WifiSettings.Avialable = true;
			#ifdef SERIAL_LOGGING
			Serial.println(F("Only one WiFi settings, assume it is avialable."));
			#endif
		}
		else
		{
			#ifdef SERIAL_LOGGING
			Serial.println(F("No WiFi settings found, skipping network setup."));
			#endif
		}
		return id;
	}

	// Only needed here, the list inside the library would use RAM all the time
	WiFiApData accessPoints[SCAN_MAX_RESULTS];
	int8_t numNetworks = WiFi.scanNetworks(accessPoints, SCAN_MAX_RESULTS);
	#ifdef SERIAL_LOGGING
	Serial.print(F("Number of networks found: "));
	Serial.println(numNetworks);
	#endif

	if (numNetworks == 0)
	{
		delay(2500);
		numNetworks = WiFi.scanNetworks(accessPoints, SCAN_MAX_RESULTS);
	}

	for (uint8_t i=0; i<numNetworks; i++)
	{
		String ssid = WiFi.SSID(i);
		#ifdef SERIAL_LOGGING
		Serial.println(ssid + " (" + String(WiFi.RSSI(i)) + ")");
		#endif
		for (uint8_t j=0; j < numOfSettings; j++)
		{
			const char* appSsid = appSettings[j].WifiSettings.SSID;
			#ifdef SERIAL_LOGGING
			Serial.print(F("Checking: "));
			Serial.println(appSsid);
			#endif
			if (strcasecmp(appSsid, ssid.c_str()) == 0)
			{
				#ifdef SERIAL_LOGGING
				Serial.print(F("Found: "));
				Serial.println(ssid);
				#endif
				appSettings[j].WifiSettings.Avialable = true;
				// The same SSID can be listed once per access point, keep the strongest
				appSettings[j].WifiSettings.Strength = max(appSettings[j].WifiSettings.Strength, (int16_t)WiFi.RSSI(i));

				if (appSettings[j].WifiSettings.Strength > appSettings[id].WifiSettings.Strength)
				{
					id = j;
				}
			}
		}
	}

	#ifdef SERIAL_LOGGING
	Serial.print(F("Using WiFi "));
	Serial.println(appSettings[id].WifiSettings.SSID);
	#endif
	WiFi.disconnect();
	return id;
}

/// @brief Scan for the access point with the best signal, when several share the same SSID.
///        Only looks at the SCAN_MAX_RESULTS strongest of all networks in range.
/// @param ssid network to look for
/// @param bssid 6 bytes, set to the address of the access point
/// @return true if the network was found
bool NetworkManager::findStrongestAccessPoint(const char* ssid, uint8_t* bssid)
{
	WiFiApData accessPoints[SCAN_MAX_RESULTS];
	int8_t numNetworks = WiFi.scanNetworks(accessPoints, SCAN_MAX_RESULTS);
	int8_t strongest = -1;
	for (int8_t i=0; i<numNetworks; i++)
	{
		if (strcmp(WiFi.SSID(i), ssid) == 0 && (strongest < 0 || WiFi.RSSI(i) > WiFi.RSSI(strongest)))
		{
			strongest = i;
		}
	}

	if (strongest < 0)
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Access point not found in scan."));
		#endif
		return false;
	}

	WiFi.BSSID(strongest, bssid);
	#ifdef SERIAL_LOGGING
	char info[56] = "";
	snprintf_P(info, sizeof(info), PSTR("Strongest access point %02x:%02x:%02x:%02x:%02x:%02x (%d)"),
		bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5], (int)WiFi.RSSI(strongest));
	Serial.println(info);
	#endif
	return true;
}

/// @brief Join one specific access point.
/// @return true if joined
bool NetworkManager::joinAccessPoint(const WiFiConnection &wiFiConnection, const uint8_t* bssid)
{
	// WiFi.begin() has a bssid parameter, but WiFiEspAT 2.0.0 sends it malformed (AABB:CC:DD:EE:FF:).
	// It puts the password between quotes, so add the bssid there: "password","aa:bb:cc:dd:ee:ff"
	char passwordAndBssid[64 + 3 + 17 + 1];
	int length = snprintf_P(passwordAndBssid, sizeof(passwordAndBssid), PSTR("%s\",\"%02x:%02x:%02x:%02x:%02x:%02x"),
		wiFiConnection.Password, bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
	if (length >= (int)sizeof(passwordAndBssid))
	{
		return false;
	}
	return WiFi.begin(wiFiConnection.SSID, passwordAndBssid) == WL_CONNECTED;
}

/// @brief Used for connecting to WiFi first time, by default will try 15 times every 20 seonds
/// @param wiFiConnection connection to use
/// @param retryAttempts attempts to connect 15
/// @param retryDelay how many seconds to delay between attempts (min 5 sec)
/// @return true if connection was successful
bool NetworkManager::connectWiFi(WiFiConnection wiFiConnection, uint16_t retryAttempts, uint16_t retryDelay)
{
	if (!wiFiConnection.Avialable)
	{
		#ifdef SERIAL_LOGGING
		char connectErr[48] = "";
		sprintf(connectErr, "No WiFi connections found for %s!", wiFiConnection.SSID);
		Serial.println(connectErr);
		#endif
		return false;
	}

	// Scan on every attempt, the strongest access point can change. The module can't scan while it is joining.
	uint8_t bssid[6];
	WiFi.disconnect();
	if (!findStrongestAccessPoint(wiFiConnection.SSID, bssid) || !joinAccessPoint(wiFiConnection, bssid))
	{
		// Let the module choose the access point
		WiFi.begin(wiFiConnection.SSID, wiFiConnection.Password);
	}
	#ifdef SERIAL_LOGGING
	Serial.println(F("Waiting for connection to WiFi"));
	#endif

	// Give it 5 seconds to establish connection.
	uint8_t attempts = 0;
	uint8_t attemptMax = max(retryDelay*2, 10);
	while (WiFi.status() != WL_CONNECTED && attempts < attemptMax)
	{
		delay(500);
		#ifdef SERIAL_LOGGING
		Serial.print('.');
		#endif
		++attempts;
	}
	#ifdef SERIAL_LOGGING
	Serial.println();
	#endif

	uint8_t retry = 0;
	while(WiFi.status() != WL_CONNECTED && retry < retryAttempts)
	{
		WiFi.disconnect();
		delay(500);
		connectWiFi(wiFiConnection, 0, retryDelay);
		retry++;
		#ifdef SERIAL_LOGGING
		char connectInfo[96] = "";
		sprintf(connectInfo, "Reconnect attempt %i of %i returned status %i for %s!", retry, retryAttempts, WiFi.status(), wiFiConnection.SSID);
		Serial.println(connectInfo);
		#endif
	}

	return isConnected();
}

String NetworkManager::sendATcommand(const char *atCommand, unsigned long milliseconds)
{
	String result;
	#ifdef SERIAL_LOGGING
	Serial.print(F("Sending: "));
	Serial.println(atCommand);
	#endif
	Serial3.println(atCommand);
	unsigned long startTime = millis();
	#ifdef SERIAL_LOGGING
	Serial.print(F("Received: "));
	#endif

	while (millis() - startTime < milliseconds)
	{
		if (Serial3.available())
		{
			char c = Serial3.read();
			#ifdef SERIAL_LOGGING
			Serial.write(c);
			#endif
			result += c;  // append to the result string
		}
	}

	#ifdef SERIAL_LOGGING
	Serial.println();  // new line after timeout.
	#endif
	return result;
}

String NetworkManager::getLocalIP()
{
	IPAddress ip = WiFi.localIP();
	char ipInfo[20] = "";
	sprintf(ipInfo, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
	return ipInfo;
}
