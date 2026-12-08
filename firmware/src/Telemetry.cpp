#include "Telemetry.h"

static Telemetry shared;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

void telemetryPublish(const Telemetry& t) {
  portENTER_CRITICAL(&mux);
  shared = t;
  portEXIT_CRITICAL(&mux);
}

Telemetry telemetryRead() {
  Telemetry t;
  portENTER_CRITICAL(&mux);
  t = shared;
  portEXIT_CRITICAL(&mux);
  return t;
}
