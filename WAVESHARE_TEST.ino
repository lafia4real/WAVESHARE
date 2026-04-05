#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <string.h>

#ifndef BLACK
#define BLACK RGB565_BLACK
#endif

#ifndef BLUE
#define BLUE RGB565_BLUE
#endif

#ifndef GREEN
#define GREEN RGB565_GREEN
#endif

#ifndef RED
#define RED RGB565_RED
#endif

#ifndef WHITE
#define WHITE RGB565_WHITE
#endif

/*
  Waveshare ESP32-S3-Touch-LCD-4.3B
  目标：
  1) 不用 LVGL
  2) 不用官方示例工程
  3) 只做最小点亮 + 彩条 + 文本显示
*/

/* =========================
 * CH422G 最小驱动
 * ========================= */
static const uint8_t CH422G_REG_MODE      = 0x24;
static const uint8_t CH422G_REG_OUT_LOWER = 0x38;  // IO0~IO7
static const uint8_t CH422G_REG_OUT_UPPER = 0x23;  // OC0~OC3
static const uint8_t CH422G_MODE_OUTPUT   = 0x01;  // 让 IO0~IO7 进入输出模式

// CH422G 扩展引脚定义（按 Waveshare 4.3B 官方说明）
// EXIO1 -> TP_RST
// EXIO2 -> DISP(背光)
// EXIO3 -> LCD_RST
// EXIO4 -> SD_CS
static const uint8_t EXIO_TP_RST  = 1;
static const uint8_t EXIO_LCD_BL  = 2;
static const uint8_t EXIO_LCD_RST = 3;
static const uint8_t EXIO_SD_CS   = 4;

// 维护 CH422G 的 12bit 输出状态
static uint16_t g_ch422_state = 0;

bool ch422WriteReg(uint8_t reg_addr, uint8_t value)
{
  Wire.beginTransmission(reg_addr);
  Wire.write(value);
  return (Wire.endTransmission() == 0);
}

bool ch422Flush()
{
  bool ok1 = ch422WriteReg(CH422G_REG_OUT_LOWER, (uint8_t)(g_ch422_state & 0xFF));
  bool ok2 = ch422WriteReg(CH422G_REG_OUT_UPPER, (uint8_t)((g_ch422_state >> 8) & 0x0F));
  return ok1 && ok2;
}

void ch422WritePin(uint8_t pin, bool level)
{
  if (level) {
    g_ch422_state |= (1U << pin);
  } else {
    g_ch422_state &= ~(1U << pin);
  }
  ch422Flush();
}

void initCH422G()
{
  // 官方触摸 I2C 引脚：SDA=GPIO8, SCL=GPIO9
  Wire.begin(8, 9, 400000);

  // 让 IO0~IO7 进入输出模式
  ch422WriteReg(CH422G_REG_MODE, CH422G_MODE_OUTPUT);

  // 默认全部拉低
  g_ch422_state = 0;
  ch422Flush();

  // 先把不用的片选拉高，避免 SD 干扰
  ch422WritePin(EXIO_SD_CS, true);

  // 背光先关
  ch422WritePin(EXIO_LCD_BL, false);

  // 触摸复位保持高
  ch422WritePin(EXIO_TP_RST, true);

  // 给 LCD 一个复位脉冲
  ch422WritePin(EXIO_LCD_RST, false);
  delay(20);
  ch422WritePin(EXIO_LCD_RST, true);
  delay(120);
}

/* =========================
 * RGB LCD 引脚定义
 * 下面这组映射基于 Waveshare 官方 4.3B 引脚表，
 * 并采用 Arduino_GFX 在同系列 4.3 板上的已验证 RGB565 排列方式
 * ========================= */

Arduino_ESP32RGBPanel *rgbpanel = new Arduino_ESP32RGBPanel(
    5, 3, 46, 7,

    1, 2, 42, 41, 40,
    39, 0, 45, 48, 47, 21,
    14, 38, 18, 17, 10,

    0, 128, 48, 0,   // 水平：整体往左推
    0, 33,  3, 12,   // 垂直：整体往上推

    1,
    16000000
);

Arduino_RGB_Display *gfx = new Arduino_RGB_Display(
    800,
    480,
    rgbpanel,
    0,    // rotation
    true  // auto_flush
);

void drawPixelFace(int x0, int y0, int cell, int gap, uint16_t fg)
{
  // 按你这张图手工还原的一版像素表情
  // '.' = 不画
  // '#' = 画一个像素块
  static const char *face[] = {
    "............................",
    "...........................",
    "...##..............##.....",
    "..####............####....",
    ".##..##..........##..##...",
    ".##..##..........##..##....",
    ".##..##..........##..##....",
    ".........................",
    "...........##.............",
    "......#....##....#........",
    ".......#..####..#.........",
    "........###..###..........",
    "..........................",
    "..........................",
    "............................"
  };

  const int rows = sizeof(face) / sizeof(face[0]);
  const int cols = strlen(face[0]);

  for (int r = 0; r < rows; r++) {
    for (int c = 0; c < cols; c++) {
      if (face[r][c] == '#') {
        int x = x0 + c * (cell + gap);
        int y = y0 + r * (cell + gap);
        gfx->fillRect(x, y, cell, cell, fg);
      }
    }
  }
}

void showPixelFace()
{
  uint16_t bg = RGB565(58, 58, 58);      // 深灰背景
  uint16_t fg = RGB565(235, 235, 235);   // 浅灰白像素

  gfx->fillScreen(bg);

  // 你现在屏幕显示区域还有一点左上偏差，
  // 这里手动往左、往上补一点
  int cell = 14;   // 每个像素块大小
  int gap  = 2;    // 像素块之间留一点空隙，更像像素风

  const int cols = 28;
  const int rows = 15;
  int artW = cols * (cell + gap) - gap;
  int artH = rows * (cell + gap) - gap;

  int x0 = (800 - artW) / 2 + 30;  // 往右补一点
  int y0 = (480 - artH) / 2 ; 

  drawPixelFace(x0, y0, cell, gap, fg);
}

void drawTestScreen()
{
  gfx->fillScreen(BLACK);

  // 三色竖条
  gfx->fillRect(0,   0, 266, 480, BLUE);
  gfx->fillRect(266, 0, 267, 480, GREEN);
  gfx->fillRect(533, 0, 267, 480, RED);

  // 文字
  gfx->setTextColor(WHITE, BLACK);
  gfx->setTextSize(3);
  gfx->setCursor(30, 40);
  gfx->println("ESP32-S3-Touch-LCD-4.3B");

  gfx->setTextSize(2);
  gfx->setCursor(30, 90);
  gfx->println("Arduino_GFX");
  gfx->setCursor(30, 120);
  gfx->println("No LVGL");
  gfx->setCursor(30, 150);
  gfx->println("Screen is alive");
}

void setup()
{
  Serial.begin(115200);
  delay(300);

  initCH422G();

  if (!gfx->begin()) {
    Serial.println("gfx->begin() failed!");
    while (1) {
      delay(1000);
    }
  }

  ch422WritePin(EXIO_LCD_BL, true);  // 开背光
  showPixelFace();                   // 显示这个像素表情
}

void loop()
{
}