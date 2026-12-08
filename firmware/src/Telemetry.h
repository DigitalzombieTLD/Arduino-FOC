#pragma once
#include <Arduino.h>

// Snapshot of the motor state, written by the FOC loop (core 1) and read by the
// LCD task (core 0).
enum class SystemState : uint8_t { Boot, Aligning, Running, Failed };

struct Telemetry {
  SystemState state = SystemState::Boot;
  uint8_t mode = 0;          // MotionControlType
  bool enabled = false;
  bool csValid = false;      // current sense initialised
  bool csAligned = false;    // current sense linked to the FOC (alignment ok)
  float angleDeg = 0;        // multi-turn shaft angle [deg]
  float target = 0;          // native unit of the mode (rad, rad/s or V)
  float velocity = 0;        // [rad/s]
  float voltageQ = 0;        // [V]
  float currentQ = 0;        // [A]
  float currentD = 0;        // [A]
  float currentMag = 0;      // [A]
  float loopHz = 0;
};

void telemetryPublish(const Telemetry& t);
Telemetry telemetryRead();
