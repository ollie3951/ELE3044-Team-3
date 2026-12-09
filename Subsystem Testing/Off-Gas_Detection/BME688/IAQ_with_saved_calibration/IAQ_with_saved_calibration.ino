/*
 * ESP32 + BME688 air quality using Bosch BSEC2 (I2C)
 *
 * Install both libraries:
 *   - "BME68x Sensor library" (Bosch Sensortec)
 *   - "bsec2" (Bosch Sensortec)
 *
 * Wiring: VCC->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22
 */

#include <Wire.h>
#include <bsec2.h>
#include <Preferences.h>

Bsec2 envSensor;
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
        iaqAccuracy = out.accuracy;
        Serial.printf("IAQ:         %.0f (accuracy %d/3)\n", out.signal, out.accuracy);
        break;
      case BSEC_OUTPUT_CO2_EQUIVALENT:
        Serial.printf("CO2 equiv:   %.0f ppm\n", out.signal);
        break;
      case BSEC_OUTPUT_BREATH_VOC_EQUIVALENT:
        Serial.printf("bVOC equiv:  %.2f ppm\n", out.signal);
        break;
      case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE:
        Serial.printf("Temperature: %.2f C\n", out.signal);
        break;
      case BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY:
        Serial.printf("Humidity:    %.2f %%\n", out.signal);
        break;
    }
  }
  Serial.println();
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

  prefs.begin("bsec", false);
  loadState();

  bsecSensor outputs[] = {
    BSEC_OUTPUT_IAQ,
    BSEC_OUTPUT_CO2_EQUIVALENT,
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
}