/*
 * ESP32 + BME688: temperature, humidity, pressure and gas resistance (I2C)
 *
 * Libraries (Arduino IDE > Library Manager):
 *   - "Adafruit BME680 Library" (also drives the BME688)
 *   - accept the prompt to install its dependencies
 *
 * Wiring (classic ESP32 DevKit):
 *   BME688 VCC/VIN -> 3V3
 *   BME688 GND     -> GND
 *   BME688 SDA/SDI -> GPIO 21
 *   BME688 SCL/SCK -> GPIO 22
 */

#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME680.h>

const int SDA_PIN = 21;
const int SCL_PIN = 22;
const unsigned long INTERVAL_MS = 3000;

Adafruit_BME680 bme(&Wire);
unsigned long lastRead = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(SDA_PIN, SCL_PIN);

  // Breakouts use either 0x76 or 0x77, so try both
  if (!bme.begin(0x77) && !bme.begin(0x76)) {
    Serial.println("BME688 not found. Check wiring and power.");
    while (true) delay(1000);
  }

  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setPressureOversampling(BME680_OS_4X);
  bme.setIIRFilterSize(BME680_FILTER_SIZE_3);
  bme.setGasHeater(320, 150);  // 320 C for 150 ms

  Serial.println("BME688 ready.");
}

void loop() {
  if (millis() - lastRead < INTERVAL_MS) return;
  lastRead = millis();

  if (!bme.performReading()) {
    Serial.println("Reading failed.");
    return;
  }

  Serial.printf("Temperature: %.2f C\n", bme.temperature);
  Serial.printf("Humidity:    %.2f %%\n", bme.humidity);
  Serial.printf("Pressure:    %.2f hPa\n", bme.pressure / 100.0);
  Serial.printf("Gas:         %.2f kOhm\n\n", bme.gas_resistance / 1000.0);
}