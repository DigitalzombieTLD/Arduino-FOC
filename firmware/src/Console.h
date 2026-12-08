#pragma once
#include <SimpleFOC.h>

// Serial command interface (see firmware/README.md or send "H").
void consoleBegin(BLDCMotor& motor);
void consoleRun();
