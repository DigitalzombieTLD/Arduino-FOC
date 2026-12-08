#include "Console.h"
#include "Telemetry.h"

static BLDCMotor* m = nullptr;
static Commander command = Commander(Serial);
static uint32_t streamIntervalMs = 0;
static uint32_t lastStreamMs = 0;

static const char* modeName(uint8_t mode) {
  switch (mode) {
    case MotionControlType::torque:            return "torque";
    case MotionControlType::velocity:          return "velocity";
    case MotionControlType::angle:             return "angle";
    case MotionControlType::velocity_openloop: return "velocity_openloop";
    case MotionControlType::angle_openloop:    return "angle_openloop";
    case MotionControlType::angle_nocascade:   return "angle_nocascade";
    default:                                   return "custom";
  }
}

static bool motorReady() {
  if (m->motor_status != FOCMotorStatus::motor_ready) {
    Serial.println(F("ERR: motor not ready (FOC init failed) - check wiring, reset the board"));
    return false;
  }
  return true;
}

// The argument still contains the line terminator, so "empty" means "no number given"
static bool hasArg(const char* cmd) {
  return cmd && (isDigit(cmd[0]) || cmd[0] == '-' || cmd[0] == '+' || cmd[0] == '.');
}

// No number given -> keep the fallback value
static float argOr(char* cmd, float fallback) {
  return hasArg(cmd) ? atof(cmd) : fallback;
}

static void printStatus() {
  Telemetry t = telemetryRead();
  Serial.printf("mode=%s en=%d angle=%.2fdeg target=%.3f vel=%.3frad/s Uq=%.2fV Iq=%.0fmA |I|=%.0fmA cs=%s loop=%.0fHz\n",
                modeName(t.mode), t.enabled, t.angleDeg, t.target, t.velocity, t.voltageQ, t.currentQ * 1000.0f,
                t.currentMag * 1000.0f, t.csValid ? (t.csAligned ? "ok" : "unaligned") : "off", t.loopHz);
}

static void onAngle(char* cmd) {
  if (!motorReady()) return;
  float deg = argOr(cmd, m->shaft_angle * RAD_TO_DEG);
  m->controller = MotionControlType::angle;
  m->target = deg * DEG_TO_RAD;
  Serial.printf("angle mode, target %.2f deg\n", deg);
}

static void onVelocity(char* cmd) {
  if (!motorReady()) return;
  float v = argOr(cmd, 0);
  m->controller = MotionControlType::velocity;
  m->target = v;
  Serial.printf("velocity mode, target %.3f rad/s\n", v);
}

static void onTorque(char* cmd) {
  if (!motorReady()) return;
  float u = argOr(cmd, 0);
  m->controller = MotionControlType::torque;
  m->target = u;
  Serial.printf("torque mode (%s), target %.3f\n", m->torque_controller == TorqueControlType::voltage ? "V" : "A", u);
}

static void onAngleOpenLoop(char* cmd) {
  if (!motorReady()) return;
  float deg = argOr(cmd, m->shaft_angle * RAD_TO_DEG);
  m->controller = MotionControlType::angle_openloop;
  m->target = deg * DEG_TO_RAD;
  Serial.printf("open-loop angle mode, target %.2f deg\n", deg);
}

static void onVelocityOpenLoop(char* cmd) {
  if (!motorReady()) return;
  float v = argOr(cmd, 0);
  m->controller = MotionControlType::velocity_openloop;
  m->target = v;
  Serial.printf("open-loop velocity mode, target %.3f rad/s\n", v);
}

static void onEnable(char* cmd) {
  if (!hasArg(cmd)) {
    Serial.printf("enabled=%d\n", m->enabled);
    return;
  }
  if (atoi(cmd)) {
    if (!motorReady()) return;
    m->enable();
    Serial.println(F("motor enabled"));
  } else {
    m->disable();
    Serial.println(F("motor disabled"));
  }
}

static void onStop(char*) {
  m->disable();
  Serial.println(F("STOP: motor disabled"));
}

static void onZero(char*) {
  if (!motorReady()) return;
  if (m->controller == MotionControlType::angle_openloop || m->controller == MotionControlType::velocity_openloop) {
    Serial.println(F("ERR: zeroing only works in closed-loop modes"));
    return;
  }
  m->sensor_offset += m->shaft_angle;
  if (m->controller == MotionControlType::angle || m->controller == MotionControlType::angle_nocascade) m->target = 0;
  Serial.println(F("current position is now 0 deg"));
}

static void onStatus(char*) { printStatus(); }

static void onStream(char* cmd) {
  streamIntervalMs = (uint32_t)max(0, atoi(cmd));
  Serial.printf("stream every %u ms\n", (unsigned)streamIntervalMs);
  if (streamIntervalMs) Serial.println(F("# ms,angle_deg,target,vel_rad_s,Uq_V,Iq_mA,Imag_mA"));
}

static void onHelp(char*) {
  Serial.println(F(
      "--- commands (end with newline) ---\n"
      "A<deg>    closed-loop angle, e.g. A90 (absolute, multi-turn)\n"
      "V<rad/s>  closed-loop velocity, e.g. V10\n"
      "T<volt>   torque (voltage) mode, e.g. T1.5\n"
      "a<deg>    open-loop angle (no encoder needed)\n"
      "v<rad/s>  open-loop velocity\n"
      "E0 / E1   disable / enable motor      X  emergency stop (disable)\n"
      "Z         set current position as 0 deg\n"
      "S         print status                D<ms>  stream status every <ms> (D0 = off)\n"
      "M...      full SimpleFOC motor commands:\n"
      "            M<target>   set target in the current mode\n"
      "            MC0..5      motion mode (0 torque,1 vel,2 angle,3 vel OL,4 angle OL,5 angle no-cascade)\n"
      "            MT0..3      torque type (0 voltage,1 dc current,2 foc current,3 estimated current)\n"
      "            MLU / MLV / MLC   limits voltage / velocity / current\n"
      "            MVP MVI MVD MVF   velocity PID + LPF, MAP angle P, MQP MQI.. current PID\n"
      "            MMG<n> / MMS      monitor variables (see docs.simplefoc.com/commander_interface)\n"
      "?         list registered commands     H  this help"));
}

void consoleBegin(BLDCMotor& motor) {
  m = &motor;
  command.add('A', onAngle, "angle [deg]");
  command.add('V', onVelocity, "velocity [rad/s]");
  command.add('T', onTorque, "torque [V]");
  command.add('a', onAngleOpenLoop, "open-loop angle [deg]");
  command.add('v', onVelocityOpenLoop, "open-loop velocity [rad/s]");
  command.add('E', onEnable, "enable 0/1");
  command.add('X', onStop, "emergency stop");
  command.add('Z', onZero, "zero position");
  command.add('S', onStatus, "status");
  command.add('D', onStream, "stream [ms]");
  command.add('H', onHelp, "help");
  command.add('M', [](char* cmd) { command.motor(m, cmd); }, "motor");
}

void consoleRun() {
  command.run();
  if (streamIntervalMs && millis() - lastStreamMs >= streamIntervalMs) {
    lastStreamMs = millis();
    Telemetry t = telemetryRead();
    Serial.printf("%lu,%.2f,%.3f,%.3f,%.2f,%.0f,%.0f\n", (unsigned long)millis(), t.angleDeg, t.target, t.velocity,
                  t.voltageQ, t.currentQ * 1000.0f, t.currentMag * 1000.0f);
  }
}
