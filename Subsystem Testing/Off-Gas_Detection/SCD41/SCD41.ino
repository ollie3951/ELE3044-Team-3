#include <Wire.h> // arduino's I2C library
#include <SensirionI2cScd4x.h> // Sensirion's driver for the SCD41

SensirionI2cScd4x scd4x; // create a sensor object

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);          // starts the I2C bus controleller, SDA P21, SCL P22
  scd4x.begin(Wire, 0x62); // Tells the microcontroller to talk to the SCD41 at address 0x62

  // Make sure it's not mid-measurement from a previous run
  scd4x.stopPeriodicMeasurement();
  delay(500);

  // ASC OFF: sensor keeps its factory calibration and never self-adjusts
  uint16_t error = scd4x.setAutomaticSelfCalibrationEnabled(false);
  if (error) Serial.println("Failed to disable ASC");

  // Read it back to confirm (0 = off)
  uint16_t ascState = 1;
  if (!scd4x.getAutomaticSelfCalibrationEnabled(ascState)) {
    Serial.printf("ASC is %s\n", ascState ? "ON (unexpected!)" : "OFF");
  }

  scd4x.startPeriodicMeasurement(); // start the sensor taking a measurement every 5 seconds
  Serial.println("Waiting for first measurement (about 5 s)...");
}

void loop() {
  delay(5000);                 // a new reading is ready every 5 seconds

  bool dataReady = false;
  uint16_t error = scd4x.getDataReadyStatus(dataReady); // ask if a new measurement is ready, if it is, error=0
  if (error || !dataReady) return; // exit loop early if communication failed or no new data exists

  // variable to hold the measurement results
  uint16_t co2 = 0;
  float temperature = 0, humidity = 0;
  
  error = scd4x.readMeasurement(co2, temperature, humidity); // fill variables with measurement from SCD41. Reading also resets dataReady to zero until next measurement occurs

  if (error) { // if there was an I2C communication error, report it
    Serial.println("Read error");
  } else if (co2 == 0) { // 0 ppm CO2 is an invalid reading
    Serial.println("Invalid sample, skipping");
  } else {
    Serial.printf("CO2: %u ppm  Temp: %.1f C  RH: %.1f %%\n", co2, temperature, humidity);
  }
}