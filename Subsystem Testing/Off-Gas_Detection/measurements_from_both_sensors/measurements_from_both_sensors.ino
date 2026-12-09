/*
 * ESP32 + BME688 (BSEC2 air quality) + SCD41 (CO2), shared I2C bus
 *
 * Libraries: "bsec2", "BME68x Sensor library",
 *            "Sensirion I2C SCD4x" (+ Sensirion Core)
 *
 * Wire BOTH sensors in parallel:
 *   VCC->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22
 */

#include <Wire.h>
#include <bsec2.h>
#include <Preferences.h>
#include <SensirionI2cScd4x.h>

Bsec2 envSensor;
SensirionI2cScd4x scd;

// Latest readings from both sensors
float iaq = 0, bvoc = 0, temperature = 0, humidity = 0, scdTemp = 0, scdHum = 0;
uint16_t co2 = 0;
bool haveBme = false, haveScd = false;
unsigned long lastPoll = 0, lastPrint = 0;
float pressurePa = 0;
unsigned long lastPressure = 0;
unsigned long scdStarted = 0;
Preferences prefs;

const unsigned long SAVE_EVERY_MS = 6UL * 60 * 60 * 1000;  // 6 hours
uint8_t state[BSEC_MAX_STATE_BLOB_SIZE];
uint8_t iaqAccuracy = 0;
unsigned long lastSave = 0;
bool saved = false;

void loadState() {
  if (prefs.getBytesLength("state") != sizeof(state)) {
    Serial.println("No saved calibration.");
    return;
  }
  prefs.getBytes("state", state, sizeof(state));
  if (envSensor.setState(state)) Serial.println("Calibration restored.");
  else Serial.printf("Restore failed (BSEC %d)\n", (int)envSensor.status);
}

// Save when accuracy first reaches 3, then every 6 hours while it is 3
void saveStateIfDue() {
  if (iaqAccuracy < 3) return;
  if (saved && millis() - lastSave < SAVE_EVERY_MS) return;
  if (envSensor.getState(state) &&
      prefs.putBytes("state", state, sizeof(state)) == sizeof(state)) {
    saved = true;
    lastSave = millis();
    Serial.println("Calibration saved.");
  }
}

void newData(const bme68xData data, const bsecOutputs outputs, Bsec2 bsec) {
  if (!outputs.nOutputs) return;

  for (uint8_t i = 0; i < outputs.nOutputs; i++) {
    const bsecData out = outputs.output[i];
    switch (out.sensor_id) {
      case BSEC_OUTPUT_IAQ:
        iaq = out.signal;
        iaqAccuracy = out.accuracy;
        break;
      case BSEC_OUTPUT_BREATH_VOC_EQUIVALENT:
        bvoc = out.signal;
        break;
      case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE:
        temperature = out.signal;
        break;
      case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY:
        humidity = out.signal;
        break;
    }
  }
  pressurePa = data.pressure;  // raw BME688 reading, in Pa
  haveBme = true;
}

// Give the SCD41 the current air pressure, at most once a minute
void updatePressure() {
  if (pressurePa < 70000 || pressurePa > 120000) return;
  if (lastPressure != 0 && millis() - lastPressure < 60000) return;
  if (scd.setAmbientPressure((uint32_t)pressurePa) == 0) {
    lastPressure = millis();
    Serial.printf("SCD41 pressure set to %.1f hPa\n", pressurePa / 100.0);
  }
}

void readScd() {
  if (millis() - lastPoll < 500) return;
  lastPoll = millis();

  bool ready = false;
  if (scd.getDataReadyStatus(ready) != 0 || !ready) return;  // new data ~5 s

  uint16_t ppm = 0;
  float t = 0, rh = 0;
  if (scd.readMeasurement(ppm, t, rh) != 0 || ppm == 0) return;
  co2 = ppm;
  scdTemp = t;
  scdHum = rh;
  haveScd = true;
}

void printReadings() {
  if (millis() - lastPrint < 5000) return;
  lastPrint = millis();
  if (haveBme) {
    Serial.printf("BME688: IAQ %.0f (acc %d/3), bVOC %.2f ppm, %.2f C, %.2f %%\n",
                  iaq, iaqAccuracy, bvoc, temperature, humidity);
  }
  if (haveScd) {
    Serial.printf("SCD41:  CO2 %u ppm, %.2f C, %.2f %%\n\n", co2, scdTemp, scdHum);
  }
}

// Type e.g.  frc 430  after 3+ minutes in air with that CO2 level (ppm)
void handleCommand() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (!cmd.startsWith("frc ")) return;

  int ref = cmd.substring(4).toInt();
  if (ref < 400 || ref > 2000) {
    Serial.println("FRC: give a reference from 400 to 2000 ppm.");
    return;
  }
  if (millis() - scdStarted < 180000UL) {
    Serial.println("FRC: wait until the SCD41 has run for 3 minutes.");
    return;
  }

  uint16_t raw = 0xFFFF;  // 0xFFFF means the recalibration failed
  int16_t err = scd.stopPeriodicMeasurement();
  if (err == 0) err = scd.performForcedRecalibration((uint16_t)ref, raw);
  if (err == 0 && raw != 0xFFFF) {
    Serial.printf("FRC done, correction %d ppm\n", (int)raw - 0x8000);
  } else {
    Serial.println("FRC FAILED.");
  }

  if (scd.startPeriodicMeasurement() != 0) Serial.println("SCD41 restart failed.");
  scdStarted = millis();
  haveScd = false;
  lastPressure = 0;  // send the pressure again
}

void halt(const char *msg) {
  while (true) {
    Serial.printf("%s (BSEC %d, sensor %d)\n", msg,
                  (int)envSensor.status, (int)envSensor.sensor.status);
    delay(3000);
  }
}

// Negative codes are errors, positive codes are only warnings
void check(const char *where) {
  if (envSensor.status < BSEC_OK || envSensor.sensor.status < BME68X_OK) {
    halt(where);
  }
  Serial.printf("%s warning (BSEC %d, sensor %d)\n", where,
                (int)envSensor.status, (int)envSensor.sensor.status);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(21, 22);

  if (!envSensor.begin(BME68X_I2C_ADDR_HIGH, Wire) &&   // 0x77
      !envSensor.begin(BME68X_I2C_ADDR_LOW, Wire)) {    // 0x76
    halt("Sensor start failed");
  }

  scd.begin(Wire, SCD41_I2C_ADDR_62);
  delay(30);
  scd.stopPeriodicMeasurement();  // in case it kept running through a reset
  // automatic self-calibration OFF, then start measuring
  if (scd.setAutomaticSelfCalibrationEnabled(0) != 0 ||
      scd.startPeriodicMeasurement() != 0) {
    while (true) {
      Serial.println("SCD41 not responding. Check wiring.");
      delay(3000);
    }
  }

  scdStarted = millis();

  prefs.begin("bsec", false);
  loadState();

  bsecSensor outputs[] = {
    BSEC_OUTPUT_IAQ,
    BSEC_OUTPUT_RAW_PRESSURE,
    BSEC_OUTPUT_BREATH_VOC_EQUIVALENT,
    BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE,
    BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY
  };

  // LP mode: one sample every 3 seconds
  if (!envSensor.updateSubscription(outputs, ARRAY_LEN(outputs), BSEC_SAMPLE_RATE_LP)) {
    check("Subscription");
  }

  envSensor.attachCallback(newData);
  Serial.println("Running...");
}

void loop() {
  // Call often and avoid long delays: BSEC controls the sample timing
  if (!envSensor.run()) {
    check("Run");
  }
  saveStateIfDue();
  handleCommand();
  updatePressure();
  readScd();
  printReadings();
}