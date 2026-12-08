/**
 * BLDC motor test platform
 *   ESP32-S3 (N16R8 mini) + SimpleFOCMini v2.3 + AS5047P encoder + GC9A01 round LCD
 *   Motor: iPower GBM5208-12 (7 pole pairs)
 *
 * Control via the USB serial port (115200, newline terminated). Send "H" for help.
 */
#include <Arduino.h>
#include <SPI.h>
#include <SimpleFOC.h>

#include "Console.h"
#include "Display.h"
#include "Telemetry.h"
#include "config.h"

SPIClass encoderSPI(FSPI);
MagneticSensorSPI sensor(AS5047_SPI, PIN_ENC_CS, ENC_SPI_HZ);
BLDCMotor motor(MOTOR_POLE_PAIRS);
BLDCDriver3PWM driver(PIN_DRV_IN1, PIN_DRV_IN2, PIN_DRV_IN3, PIN_DRV_EN);
LowsideCurrentSense currentSense(CS_MV_PER_A, PIN_CS_A, PIN_CS_B);

static Telemetry tel;
static bool encoderFault = false;

static void publishState(SystemState s) {
  tel.state = s;
  telemetryPublish(tel);
}

static void fail(const char* msg) {
  if (*msg) Serial.println(msg);
  publishState(SystemState::Failed);
  motor.disable();
}

// Low-pass for the displayed currents (phase currents are noisy at ~5mA/LSB)
static float lpf(float prev, float in) { return prev + 0.1f * (in - prev); }

static void updateTelemetry() {
  static uint32_t lastMs = 0, loops = 0;
  static uint32_t rateMs = 0;
  loops++;

  uint32_t now = millis();
  if (now - rateMs >= 1000) {
    tel.loopHz = loops * 1000.0f / (now - rateMs);
    loops = 0;
    rateMs = now;
  }
  if (now - lastMs < 20) return;
  lastMs = now;

  tel.mode = motor.controller;
  tel.enabled = motor.enabled;
  tel.angleDeg = motor.shaft_angle * RAD_TO_DEG;
  tel.target = motor.target;
  tel.velocity = motor.shaft_velocity;
  tel.voltageQ = motor.voltage.q;

  if (tel.csValid) {
    DQCurrent_s c = currentSense.getFOCCurrents(motor.electrical_angle);
    tel.currentQ = lpf(tel.currentQ, c.q);
    tel.currentD = lpf(tel.currentD, c.d);
    tel.currentMag = sqrtf(tel.currentQ * tel.currentQ + tel.currentD * tel.currentD);
  }
  telemetryPublish(tel);
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // never block the FOC loop when no terminal is attached
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 2000) delay(10);

  displayBegin();
  publishState(SystemState::Boot);
  Serial.println(F("\nBLDC test platform starting..."));

  // --- encoder ---
  encoderSPI.begin(PIN_ENC_SCK, PIN_ENC_MISO, PIN_ENC_MOSI, -1);
  sensor.init(&encoderSPI);
  motor.linkSensor(&sensor);
  sensor.update();

  // Encoder self-test before anything moves: a dead/unpowered encoder reads a constant
  // 0 deg (MISO stuck low) or 360 deg (MISO stuck high).
  float aMin = 1e9f, aMax = -1e9f;
  for (int i = 0; i < 20; i++) {
    float a = sensor.getSensorAngle() * RAD_TO_DEG;
    aMin = min(aMin, a);
    aMax = max(aMax, a);
    delay(5);
  }
  Serial.printf("encoder angle: %.2f deg (spread %.3f deg)\n", sensor.getSensorAngle() * RAD_TO_DEG, aMax - aMin);
  if (aMin == aMax && (aMin < 0.01f || aMin > 359.9f)) {
    encoderFault = true;
    Serial.println(F("ERR: encoder not responding (constant 0/360 deg). Check: encoder 3V3 supply, GND shared with the ESP32,"));
    Serial.println(F("     CSn=IO6 CLK=IO44 MISO=IO46 MOSI=IO39. Motor stays off. Live angle follows; reset after fixing."));
    return fail("");
  }

  // --- driver ---
  driver.voltage_power_supply = SUPPLY_VOLTAGE;
  driver.voltage_limit = SUPPLY_VOLTAGE;
  driver.pwm_frequency = PWM_FREQUENCY_HZ;
  if (!driver.init()) return fail("ERR: driver init failed");
  motor.linkDriver(&driver);
  currentSense.linkDriver(&driver);

  // --- motor / controllers ---
  motor.foc_modulation = FOCModulationType::SpaceVectorPWM;
  motor.torque_controller = TorqueControlType::voltage;
  motor.controller = MotionControlType::angle;
  motor.voltage_sensor_align = ALIGN_VOLTAGE;
  motor.voltage_limit = VOLTAGE_LIMIT;
  motor.velocity_limit = VELOCITY_LIMIT;
  motor.PID_velocity.P = VEL_PID_P;
  motor.PID_velocity.I = VEL_PID_I;
  motor.LPF_velocity.Tf = VEL_LPF_TF;
  motor.P_angle.P = ANGLE_P;

  if (!motor.init()) return fail("ERR: motor init failed");

  // --- current sense ---
  tel.csValid = currentSense.init() == 1;
  if (tel.csValid) motor.linkCurrentSense(&currentSense);
  else Serial.println(F("WARN: current sense init failed, continuing without"));

  // --- FOC alignment (the shaft moves for ~2 s) ---
  publishState(SystemState::Aligning);
  Serial.println(F("Aligning sensor / current sense, the rotor will move..."));
  if (!motor.initFOC() && tel.csValid) {
    // most likely the current sense alignment failed - retry with pure voltage control
    Serial.println(F("WARN: current sense alignment failed (check CS1/CS2 wiring), running without it"));
    motor.linkCurrentSense(nullptr);
    if (!motor.initFOC()) return fail("ERR: FOC init failed (encoder / motor wiring?)");
    tel.csAligned = false;  // phase currents are still displayed, signs/channels may be off
  } else if (motor.motor_status != FOCMotorStatus::motor_ready) {
    return fail("ERR: FOC init failed (encoder / motor wiring?)");
  } else {
    tel.csAligned = tel.csValid;
  }

  // start by holding the current position
  motor.target = motor.shaft_angle;
  motor.enable();

  consoleBegin(motor);
  publishState(SystemState::Running);
  Serial.println(F("Ready. Send H for the command list. Example: A90"));
}

void loop() {
  if (tel.state != SystemState::Running) {
    if (encoderFault) {  // live raw angle for wiring debugging
      Serial.printf("raw encoder: %.2f deg\n", sensor.getSensorAngle() * RAD_TO_DEG);
      delay(500);
    }
    delay(10);
    return;
  }
  motor.loopFOC();
  motor.move();
  consoleRun();
  updateTelemetry();
}
