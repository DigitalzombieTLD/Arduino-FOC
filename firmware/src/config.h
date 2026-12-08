#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------------
// Pin map - ONLY INNER-ROW pins of the ESP32-S3 mini board are used.
// See firmware/README.md for the full wiring table.
// ---------------------------------------------------------------------------

// SimpleFOCMini v2.3 (DRV8316, 3-PWM mode)
constexpr int PIN_DRV_IN1 = 8;
constexpr int PIN_DRV_IN2 = 10;
constexpr int PIN_DRV_IN3 = 12;
constexpr int PIN_DRV_EN  = 14;

// Low-side current sense outputs of the Mini (CS1/CS2). CS3 is not wired
// (no free inner-row pin left), SimpleFOC derives phase C = -(A+B).
// Must be ADC1 pins (GPIO1..10).
constexpr int PIN_CS_A = 1;
constexpr int PIN_CS_B = 4;

// AS5047P encoder board, own SPI bus (FSPI / SPI2)
constexpr int PIN_ENC_CS   = 6;
constexpr int PIN_ENC_SCK  = 44;
constexpr int PIN_ENC_MISO = 46;  // input only pin - perfect for MISO
constexpr int PIN_ENC_MOSI = 39;

// GC9A01 round LCD, own SPI bus (SPI3). CS tied to GND, RES + BLK tied to 3V3.
constexpr int PIN_LCD_SCK  = 16;
constexpr int PIN_LCD_MOSI = 18;
constexpr int PIN_LCD_DC   = 43;

// ---------------------------------------------------------------------------
// Motor / driver / sensor parameters
// ---------------------------------------------------------------------------
constexpr int   MOTOR_POLE_PAIRS   = 7;       // GBM5208-12: 12N/14P
constexpr float SUPPLY_VOLTAGE     = 12.0f;   // [V]
constexpr float PWM_FREQUENCY_HZ   = 20000;
constexpr float ALIGN_VOLTAGE      = 3.0f;    // [V] sensor + current sense alignment
constexpr float VOLTAGE_LIMIT      = 6.0f;    // [V] max voltage applied to the motor
constexpr float VELOCITY_LIMIT     = 30.0f;   // [rad/s]

constexpr uint32_t ENC_SPI_HZ      = 5000000; // AS5047P max is 10MHz; 5MHz is forgiving for jumper wires

// Mini v2.3 low-side current sense gain
constexpr float CS_MV_PER_A        = 150.0f;

// Default controller tuning (tune live with the M command, e.g. MVP0.2 MVI3 MAP15)
constexpr float VEL_PID_P  = 0.15f;
constexpr float VEL_PID_I  = 3.0f;
constexpr float VEL_LPF_TF = 0.02f;
constexpr float ANGLE_P    = 15.0f;

// ---------------------------------------------------------------------------
// LCD
// ---------------------------------------------------------------------------
constexpr bool LCD_INVERT   = true;   // flip if colours look inverted
constexpr int  LCD_ROTATION = 0;
constexpr int  LCD_FPS      = 20;
