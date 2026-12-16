/*
 * Labelled data logger for ML: BME688 raw gas (3 heater temperatures)
 * plus SCD41 CO2, printed as CSV over serial.
 *
 * Libraries: "Adafruit BME680 Library", "Sensirion I2C SCD4x"
 * Wiring: both sensors on 3V3, GND, SDA->GPIO21, SCL->GPIO22
 *
 * Commands (send with Newline line ending):
 *   coffee,1   start logging with label "coffee", session 1
 *   stop       pause logging (sensors keep running)
 *
 * This sketch drives the BME688 heater itself, so it cannot run
 * together with BSEC. Upload the BSEC sketch again for IAQ.
 */
#include <Wire.h>
#include <Adafruit_BME680.h>
#include <SensirionI2cScd4x.h>

Adafruit_BME680 bme(&Wire);
SensirionI2cScd4x scd;

const int TEMPS[] = {200, 260, 320};  // gas heater temperatures, C
String tag = "stop";
uint16_t co2 = 0;
unsigned long lastPressure = 0;

void fail(const char *msg) {
  while (true) {
    Serial.println(msg);
    delay(3000);
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  if (!bme.begin(0x77) && !bme.begin(0x76)) fail("BME688 not found");
  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setPressureOversampling(BME680_OS_4X);
  bme.setIIRFilterSize(BME680_FILTER_SIZE_3);

  scd.begin(Wire, SCD41_I2C_ADDR_62);
  delay(30);
  scd.stopPeriodicMeasurement();
  if (scd.setAutomaticSelfCalibrationEnabled(0) != 0 ||
      scd.startPeriodicMeasurement() != 0) {
    fail("SCD41 not responding");
  }

  Serial.println("label,session,temp,hum,pres,co2,g200,g260,g320");
}

void loop() {
  if (Serial.available()) {
    tag = Serial.readStringUntil('\n');
    tag.trim();
  }

  // Latest CO2 (the SCD41 updates every 5 s)
  bool ready = false;
  if (scd.getDataReadyStatus(ready) == 0 && ready) {
    uint16_t ppm = 0;
    float t, rh;
    if (scd.readMeasurement(ppm, t, rh) == 0 && ppm > 0) co2 = ppm;
  }

  // One pass over the heater profile (about 1 s)
  float gas[3];
  for (int i = 0; i < 3; i++) {
    bme.setGasHeater(TEMPS[i], 150);
    if (!bme.performReading()) return;
    gas[i] = bme.gas_resistance;
  }

  // Pressure compensation for the SCD41, once a minute
  if (millis() - lastPressure > 60000) {
    if (scd.setAmbientPressure((uint32_t)bme.pressure) == 0) lastPressure = millis();
  }

  // Keep measuring while paused so the sensors stay warm
  if (tag.length() && tag != "stop") {
    Serial.printf("%s,%.2f,%.2f,%.2f,%u,%.0f,%.0f,%.0f\n", tag.c_str(),
                  bme.temperature, bme.humidity, bme.pressure / 100.0,
                  co2, gas[0], gas[1], gas[2]);
  }
}