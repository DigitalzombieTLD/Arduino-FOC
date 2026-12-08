#include "Display.h"

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <SimpleFOC.h>  // MotionControlType
#include "config.h"
#include "Telemetry.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 panel;
  lgfx::Bus_SPI bus;

 public:
  LGFX() {
    {
      auto cfg = bus.config();
      cfg.spi_host = SPI3_HOST;  // encoder uses SPI2 (FSPI)
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = true;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = PIN_LCD_SCK;
      cfg.pin_mosi = PIN_LCD_MOSI;
      cfg.pin_miso = -1;
      cfg.pin_dc = PIN_LCD_DC;
      bus.config(cfg);
      panel.setBus(&bus);
    }
    {
      auto cfg = panel.config();
      cfg.pin_cs = -1;   // tied to GND
      cfg.pin_rst = -1;  // tied to 3V3
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 240;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = LCD_ROTATION;
      cfg.readable = false;
      cfg.invert = LCD_INVERT;
      cfg.rgb_order = false;
      cfg.bus_shared = false;
      panel.config(cfg);
    }
    setPanel(&panel);
  }
};

static LGFX lcd;
static lgfx::LGFX_Sprite canvas(&lcd);

static constexpr int CX = 120, CY = 120;
static constexpr uint16_t COL_BG = 0x0000;
static constexpr uint16_t COL_DIM = 0x4208;
static constexpr uint16_t COL_TEXT = 0xFFFF;
static constexpr uint16_t COL_LABEL = 0x8410;

struct ModeStyle {
  const char* name;
  uint16_t color;
  const char* targetUnit;
};

static ModeStyle styleFor(uint8_t mode) {
  switch (mode) {
    case MotionControlType::torque:            return {"TORQUE", 0xFD20, "V"};
    case MotionControlType::velocity:          return {"VELOCITY", 0x07FF, "rad/s"};
    case MotionControlType::angle:             return {"ANGLE", 0x07E0, "deg"};
    case MotionControlType::velocity_openloop: return {"VEL OPEN-LOOP", 0xF81F, "rad/s"};
    case MotionControlType::angle_openloop:    return {"ANGLE OPEN-LOOP", 0xFFE0, "deg"};
    case MotionControlType::angle_nocascade:   return {"ANGLE (NO CASC)", 0x07E0, "deg"};
    default:                                   return {"CUSTOM", 0xFFFF, ""};
  }
}

static void polar(float deg, float r, int& x, int& y) {
  float a = deg * DEG_TO_RAD;  // 0 deg = top, clockwise
  x = CX + (int)lroundf(r * sinf(a));
  y = CY - (int)lroundf(r * cosf(a));
}

static float wrap360(float d) {
  d = fmodf(d, 360.0f);
  return d < 0 ? d + 360.0f : d;
}

static void drawCentered(const char* s, int y, const lgfx::IFont* font, uint16_t col) {
  canvas.setFont(font);
  canvas.setTextColor(col, COL_BG);
  canvas.setTextDatum(lgfx::middle_center);
  canvas.drawString(s, CX, y);
}

static void drawBoot(const Telemetry& t) {
  const char* msg = t.state == SystemState::Failed ? "INIT FAILED" : t.state == SystemState::Aligning ? "ALIGNING..." : "BOOT";
  drawCentered(msg, CY, &fonts::Font4, t.state == SystemState::Failed ? TFT_RED : TFT_YELLOW);
  if (t.state == SystemState::Failed) drawCentered("check serial output", CY + 30, &fonts::Font2, COL_LABEL);
}

static void drawUI(const Telemetry& t) {
  canvas.fillScreen(COL_BG);
  const ModeStyle st = styleFor(t.mode);

  // dial ring + ticks
  canvas.drawCircle(CX, CY, 119, COL_DIM);
  for (int d = 0; d < 360; d += 30) {
    int x0, y0, x1, y1;
    polar(d, 112, x0, y0);
    polar(d, 118, x1, y1);
    canvas.drawLine(x0, y0, x1, y1, COL_DIM);
  }

  if (t.state != SystemState::Running) {
    drawBoot(t);
    return;
  }

  const bool angleMode = t.mode == MotionControlType::angle || t.mode == MotionControlType::angle_openloop ||
                         t.mode == MotionControlType::angle_nocascade;

  // target marker (angle modes) and shaft marker
  if (angleMode) {
    int x, y;
    polar(wrap360(t.target * RAD_TO_DEG), 108, x, y);
    canvas.drawCircle(x, y, 7, TFT_WHITE);
  }
  {
    int x, y;
    polar(wrap360(t.angleDeg), 108, x, y);
    canvas.fillCircle(x, y, 5, st.color);
  }

  char buf[48];

  drawCentered(st.name, 32, &fonts::Font4, st.color);
  if (!t.enabled) drawCentered("MOTOR DISABLED", 54, &fonts::Font2, TFT_RED);

  snprintf(buf, sizeof(buf), "%.1f", t.angleDeg);
  drawCentered(buf, 100, &fonts::Font7, TFT_WHITE);
  drawCentered("deg", 134, &fonts::Font2, COL_LABEL);

  float tgt = angleMode ? t.target * RAD_TO_DEG : t.target;
  snprintf(buf, sizeof(buf), "TGT %.1f %s", tgt, st.targetUnit);
  drawCentered(buf, 156, &fonts::Font2, COL_TEXT);

  snprintf(buf, sizeof(buf), "VEL %.2f rad/s", t.velocity);
  drawCentered(buf, 176, &fonts::Font2, COL_TEXT);

  if (t.csValid) {
    snprintf(buf, sizeof(buf), "I %.0f mA  Iq %.0f", t.currentMag * 1000.0f, t.currentQ * 1000.0f);
    drawCentered(buf, 196, &fonts::Font2, t.csAligned ? TFT_GREENYELLOW : TFT_ORANGE);
  } else {
    drawCentered("CURRENT SENSE OFF", 196, &fonts::Font2, TFT_RED);
  }

  snprintf(buf, sizeof(buf), "Uq %.1f V", t.voltageQ);
  drawCentered(buf, 216, &fonts::Font2, COL_LABEL);
}

static void displayTask(void*) {
  lcd.init();
  lcd.setBrightness(255);
  lcd.fillScreen(COL_BG);
  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    // not enough internal RAM: fall back to PSRAM
    canvas.setPsram(true);
    canvas.createSprite(240, 240);
  }

  const TickType_t period = pdMS_TO_TICKS(1000 / LCD_FPS);
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    drawUI(telemetryRead());
    canvas.pushSprite(0, 0);
    vTaskDelayUntil(&last, period);
  }
}

void displayBegin() {
  xTaskCreatePinnedToCore(displayTask, "lcd", 8192, nullptr, 1, nullptr, 0);
}
