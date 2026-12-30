#include "ApplicationSensor.h"
#include "ApplicationHelper.h"

WiFiClient client;

#ifdef SHT_3X
	// SHTSensor SHT3X (0x44) or SHT3X_ALT (0x45)
	Adafruit_SHT31 sht3x;
	// Sensor Home: -5.6
	// Sensor Whistler: -4.6
	#define SHT_TEMPOFFSET -5.6
	// Sensor Home: 10.0
	// Sensor Whistler: 12.0
	#define SHT_HMDOFFSET 10.0
#endif
#ifdef BME_280
	const float SEALEVELPRESSURE_HPA = 1021.1;
	Adafruit_BME280 bme280;
	// The BME sensor temp offset as tested. 
	// Sensor(S) 1: -1.5
	// Sensor(s) 2: -2.2
	#define BME_TEMPOFFSET -8.1
	// Sensor: 1 Low: 31.1 High: 84.6
	// Sensor: 2 Low: 31.7 High: 78.0
	#define BME_HMDOFFSET 11.5
	//#define BME_HMDLOW_T 32.0
	//#define BME_HMDHIGH_T 84.0
	//#define BME_HMDLOW_S 20.0
	//#define BME_HMDHIGH_S 78.0
#endif
#ifdef DHT_22
	//******************************//
	// Internal DHT Settings        //
	//******************************//
	#define DHTPIN 13     // Digital pin connected to the DHT sensor 
	// Uncomment the type of sensor in use:
	//#define DHTTYPE    DHT11     // DHT 11
	#define DHTTYPE    DHT22     // DHT 22 (AM2302)
	//#define DHTTYPE    DHT21     // DHT 21 (AM2301)
	DHT_Unified dht22(DHTPIN, DHTTYPE);
	// The DHT sensor temp offset as tested. 
	// Sensor(S) 1: -5.0
	// Sensor(s) 2: -6.1
	#define DHT_TEMPOFFSET -6.1
	// define the DHT mapping for target(T) low 32% and high 84% 
	// Sensor(S) 1: Low 35.4, High 85.9
	// Sensor(s) 2: Low 34.9, High 87.4
	#define DHT_HMDLOW_T 32.0
	#define DHT_HMDHIGH_T 84.0
	#define DHT_HMDLOW_S 34.9
	#define DHT_HMDHIGH_S 97.4
#endif

void initSensors()
{
	#ifdef SHT_3X
		if (!sht3x.begin())
		{
			#ifdef SERIAL_LOGGING
			Serial.println(F("Could not find SHT3X-DIS sensor"));
			#endif
		}
		else
		{
			#ifdef SERIAL_LOGGING
			Serial.println(F("Connect to SHT3X-DIS sensor at 0x44"));
			#endif
		}
	#endif
	#ifdef BME_280
		if (!bme280.begin(BME280_ADDRESS_ALTERNATE))
		{
			#ifdef SERIAL_LOGGING
			Serial.println(F("Could not find BME280 sensor at 0x76"));
			#endif
		}
		else
		{
			#ifdef SERIAL_LOGGING
			Serial.println(F("Connect to BME280 sensor at 0x76"));
			#endif
		}
	#endif
	#ifdef DHT_22
		dht22.begin();
	#endif
}

float roundUpDecimal(float value, uint8_t decimals = 1) 
{
	float multiplier = powf(10.0, decimals);
	value = roundf(value * multiplier) / multiplier;
	return value;
}

float map(float x, float in_min, float in_max, float out_min, float out_max)
{
	return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

#ifdef THINGSPEAK_SENSOR
/// @brief Read the first fields of the last entry in a public ThingSpeak channel, with one request.
///        The ThingSpeak library is not used, it times out (-304) with WiFiEspAT: it waits until available()
///        covers the whole value, but available() only counts the current 64 byte piece of the response.
/// @param fields set to the values, a field without a value is left as it is
/// @return HTTP status code, 0 if there was no response
int readThingSpeakFields(unsigned long channelID, float *fields, uint8_t count)
{
	if (!client.connect("api.thingspeak.com", 80))
	{
		return 0;
	}

	client.print(F("GET /channels/"));
	client.print(channelID);
	client.println(F("/feeds/last.json HTTP/1.1"));
	client.println(F("Host: api.thingspeak.com"));
	client.println();
	client.flush();

	int statusCode = 0;
	client.setTimeout(5000);
	if (client.find((char*)"HTTP/1.1"))
	{
		statusCode = client.parseInt();
	}

	if (statusCode == 200 && client.find((char*)"\r\n\r\n"))
	{
		// {"created_at":"2026-12-30T00:44:24Z","entry_id":1,"field1":"21.3","field2":null}
		client.setTimeout(1000);
		char name[12];
		char value[16];
		for (uint8_t i = 0; i < count; i++)
		{
			snprintf_P(name, sizeof(name), PSTR("\"field%u\":"), i + 1);
			if (!client.find(name))
			{
				break;
			}
			// a value is in quotes, otherwise it is null
			if (client.readBytes(value, 1) == 1 && value[0] == '"')
			{
				size_t length = client.readBytesUntil('"', value, sizeof(value) - 1);
				value[length] = 0;
				if (length > 0)
				{
					fields[i] = atof(value);
				}
			}
		}
	}
	client.stop();
	return statusCode;
}

void readExternalSensorsData(unsigned long channelID, SensorData *sensorData)
{
	// Read the last entry of the public channel
	// 1: Temperature °C, 2: Humidity %, 3: Light lux, 4: Atmosphere hPa, 5: Altitude M
	float fields[5] = { NAN, NAN, NAN, NAN, NAN };
	int statusCode = readThingSpeakFields(channelID, fields, 5);
	if(statusCode == 200 && !isnan(fields[0]) && !isnan(fields[1]))
	{
		sensorData->Temp = fields[0];
		sensorData->Hmd = fields[1];
		sensorData->Lux = isnan(fields[2]) ? 0 : fields[2];
		sensorData->HPa = isnan(fields[3]) ? 0 : fields[3];
		sensorData->Alt = isnan(fields[4]) ? 0 : fields[4];
		sensorData->IsUpdated = true;
		#ifdef SERIAL_LOGGING
		Serial.print(F("Reading from ThinkSpeak "));
		Serial.println(channelID);
		Serial.print(F("Temperature: "));
		Serial.print(sensorData->Temp);
		Serial.println(F(" °C"));
		Serial.print(F("Humidity: "));
		Serial.print(sensorData->Hmd);
		Serial.println(F(" %"));
		Serial.print(F("Light: "));
		Serial.print(sensorData->Lux);
		Serial.println(F(" lux"));
		Serial.print(F("Atmosphere: "));
		Serial.print(sensorData->HPa);
		Serial.println(F(" hPa"));
		Serial.print(F("Altitude: "));
		Serial.print(sensorData->Alt);
		Serial.println(F(" m"));
		#endif
	}
	else
	{
		sensorData->IsUpdated = false;
		#ifdef SERIAL_LOGGING
		Serial.print(F("Problem reading channel. HTTP error code "));
		Serial.println(statusCode);
		#endif
	}
}
#endif

#ifdef SHT_3X
void readInternalSensors(SensorData *sensorData)
{
	float temperature = sht3x.readTemperature();
	float humidity = sht3x.readHumidity();
	sensorData->IsUpdated = !isnan(temperature) && !isnan(humidity);
	if (!sensorData->IsUpdated)
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Error reading SHT3X sensor!"));
		#endif
		return;
	}

	sensorData->Temp = roundUpDecimal(temperature + SHT_TEMPOFFSET);
	sensorData->Hmd = clampPercent(roundUpDecimal(humidity + SHT_HMDOFFSET));

	#ifdef SERIAL_LOGGING
	Serial.println(F("Updated Internal Sensor Data"));
	Serial.print(F("Temperature: "));
	Serial.print(sensorData->Temp);
	Serial.println(F(" °C"));
	Serial.print(F("Humidity: "));
	Serial.print(sensorData->Hmd);
	Serial.println(F(" %"));
	#endif
}
#endif
#ifdef BME_280
void readInternalSensors(SensorData *sensorData)
{
	// BME simple read, saves 48 bytes RAM and 1,440 bytes of Flash
	//sensorData->Temp = roundUpDecimal(bme280.readTemperature() + BME_TEMPOFFSET);
	//sensorData->Hmd = map(bme280.readHumidity(), BME_HMDLOW_S, BME_HMDHIGH_S, BME_HMDLOW_T, BME_HMDHIGH_T);
	//sensorData->Hmd = roundUpDecimal(sensorData->Hmd);
	//sensorData->HPa = roundUpDecimal(bme280.readPressure() / 100.0F);
	//sensorData->Alt = roundUpDecimal(bme280.readAltitude(SEALEVELPRESSURE_HPA));
	// approx low from https://vancouver.weatherstats.ca/charts/pressure_sea-hourly.html

	// cleared below if any reading fails
	sensorData->IsUpdated = true;

	sensors_event_t event;
	bme280.getTemperatureSensor()->getEvent(&event);
	if (isnan(event.temperature))
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Error reading temperature!"));
		#endif
		sensorData->IsUpdated = false;		
	}
	else
	{
		sensorData->Temp = roundUpDecimal(event.temperature + BME_TEMPOFFSET);
		#ifdef SERIAL_LOGGING
		Serial.print(F("Temperature: "));
		Serial.print(sensorData->Temp);
		Serial.println(F("°C"));
		#endif
	}

  	bme280.getHumiditySensor()->getEvent(&event);
	if (isnan(event.relative_humidity))
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Error reading humidity!"));
		#endif
		sensorData->IsUpdated = false;
	}
	else
	{
		//sensorData->Hmd = map(event.relative_humidity, BME_HMDLOW_S, BME_HMDHIGH_S, BME_HMDLOW_T, BME_HMDHIGH_T);
		//sensorData->Hmd = roundUpDecimal(sensorData->Hmd);
		sensorData->Hmd = clampPercent(roundUpDecimal(event.relative_humidity + BME_HMDOFFSET));
		#ifdef SERIAL_LOGGING
		Serial.print(F("Humidity: "));
		Serial.print(sensorData->Hmd);
		Serial.println(F("%"));
		#endif
	}

	bme280.getPressureSensor()->getEvent(&event);
	if (isnan(event.pressure))
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Error reading pressure!"));
		#endif
		sensorData->IsUpdated = false;
	}
	else
	{
		sensorData->HPa = roundUpDecimal(event.pressure / 100.0F);
		// approx low from https://vancouver.weatherstats.ca/charts/pressure_sea-hourly.html
		sensorData->Alt = roundUpDecimal(bme280.readAltitude(SEALEVELPRESSURE_HPA));
		#ifdef SERIAL_LOGGING
		Serial.print(F("Pressure: "));
		Serial.print(sensorData->HPa);
		Serial.println(F(" HPa"));
		#endif
	}
}
#endif
#ifdef DHT_22
void readInternalSensors(SensorData *sensorData)
{
	// cleared below if any reading fails
	sensorData->IsUpdated = true;

	sensors_event_t event;
	dht22.temperature().getEvent(&event);
	if (isnan(event.temperature))
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Error reading temperature!"));
		#endif
		sensorData->IsUpdated = false;
	}
	else
	{
		sensorData->Temp = roundUpDecimal(event.temperature + DHT_TEMPOFFSET);
		#ifdef SERIAL_LOGGING
		Serial.print(F("Temperature: "));
		Serial.print(sensorData->Temp);
		Serial.println(F("°C"));
		#endif
	}

	dht22.humidity().getEvent(&event);
	if (isnan(event.relative_humidity))
	{
		#ifdef SERIAL_LOGGING
		Serial.println(F("Error reading humidity!"));
		#endif
		sensorData->IsUpdated = false;
	}
	else
	{
		sensorData->Hmd = map(event.relative_humidity, DHT_HMDLOW_S, DHT_HMDHIGH_S, DHT_HMDLOW_T, DHT_HMDHIGH_T);
		sensorData->Hmd = clampPercent(roundUpDecimal(sensorData->Hmd));
		#ifdef SERIAL_LOGGING
		Serial.print(F("Humidity: "));
		Serial.print(sensorData->Hmd);
		Serial.println(F("%"));
		#endif
	}
}
#endif