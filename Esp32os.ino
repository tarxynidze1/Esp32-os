/*
  TRXN Pocket OS  |  ESP32-C3 SuperMini  |  SSD1306
  Весь проект в одном скетче. Откройте его в Arduino IDE.
  Плата ESP32C3 Dev Module, 160 MHz, Flash Size 4MB.
  Partition Scheme — Huge APP (3MB No OTA/1MB SPIFFS).
  Пакет плат esp32 от Espressif Systems 2.0.17.
  Библиотеки из Library Manager
    Adafruit GFX Library 1.12.1
    Adafruit SSD1306 2.5.15
    Adafruit BusIO 1.17.4
  I2C SDA 8, SCL 9. Кнопки вверх, вниз, влево, вправо, OK — GPIO 0, 1, 3, 4, 5.
  Удерживайте OK 0,6 секунды в приложении для выхода, в меню для открытия настроек.
*/

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <EEPROM.h>
#include <WiFi.h>
#include <WebServer.h>
#include <time.h>
#include <sys/time.h>
#include <esp_sntp.h>
#include <atomic>
#include <climits>
#include <cstddef>

#include <BLESecurity.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <HIDTypes.h>

#ifndef WHITE
#define WHITE SSD1306_WHITE
#define BLACK SSD1306_BLACK
#endif

#ifndef HID_MOUSE
#define HID_MOUSE 0x03C2
#endif

// ─── 1. ОБЪЯВЛЕНИЯ ТИПОВ ──────────────────────────────────────────────────────
enum AppMode : byte { M_TIME, M_CALC, M_RACER, M_WIFI, M_TETRIS, M_SNAKE, M_BLE, M_ADXL, M_DOOM, M_NOTES, M_MATH };
enum AppWifiState : byte { W_START_SCAN, W_SCANNING, W_LIST, W_KEYBOARD, W_CONNECTING, W_CONNECTED, W_FAILED };

struct WifiNet { String ssid; int32_t rssi; bool locked; };
struct Calculation {char expression[34],result[16];};
struct Car { float y; byte x; };
struct SnakePt { int8_t x, y; };

struct Player { double x, y; double dir_x, dir_y; double plane_x, plane_y; double velocity; int health; int ammo; };
struct Entity { uint16_t uid; uint8_t type; double x, y; uint8_t state; int health; double distance; int timer; };

#define MAX_NOTES 5
enum NoteState { N_LIST, N_ACTION, N_EDIT_TITLE, N_EDIT_TEXT, N_DEL, N_LOOK };
struct Note { char title[12]; char text[32]; bool isTicked; bool inUse; };
static_assert(sizeof(Note)==46 && sizeof(int)==4,"Unexpected EEPROM record size");

namespace arcade { enum Badge { FLAG, BRICKS, FRUIT, BOLT }; }
enum MathState { MG_PLAY, MG_OVER, MG_WIN };
enum AdxlState { ADXL_MENU, ADXL_CUBE, ADXL_BALLS, ADXL_LEVEL };
struct Ball { float x, y; float vx, vy; float radius; float mass; };

// ─── 2. ПРОТОТИПЫ ФУНКЦИЙ ────────────────────────────────────────────────────
void drawMenu(int ox); void drawTime(int ox); void drawCalc(int ox); void drawRacer(int ox);
void drawWifi(int ox); void drawTetris(int ox);
void drawSnake(int ox); void drawBLE(int ox); void drawADXL(int ox);
void drawNotes(int ox); void drawMath(int ox);
void loopMenu(); void loopTime(); void loopCalc(); void loopRacer(); void loopWifi();
void loopTetris(); void loopSnake(); void loopBLE(); void loopADXL();
void updateRacer(); void updateBalls();
void loopDoom(); void runDoomFrame(); void doomInit(); void notesInit(); void mathInit(); void mathGenerate();
void loopNotes(); void loopMath(); bool saveNote(const Note& entry);
void printRight(const String& text, int x, int y);
void handleRoot(); void handleSetTime();

// ─── 3. ГЛОБАЛЬНЫЕ ОБЪЕКТЫ И ПИНЫ ────────────────────────────────────────────
Adafruit_SSD1306 display(128, 64, &Wire, -1, 400000, 400000);
uint8_t* display_buf;
WebServer server(80);

bool isBleStarted = false;
bool isWifiApStarted = false;
char setupPassword[9];

const byte PINS[5] = {0, 1, 3, 4, 5};
AppMode activeApp = M_TIME;
byte mSel = 0;
const byte NUM_APPS=11;
const byte pageSize[]={6,5};
const AppMode pages[2][6] = {
  {M_TIME, M_CALC, M_NOTES, M_WIFI, M_BLE, M_ADXL},
  {M_RACER, M_TETRIS, M_SNAKE, M_DOOM, M_MATH}
};
byte menuPage = 0, menuRow[2] = {};
bool settingsOpen = false, paused = false;
byte settingRow = 0, layout=2;  // List, grid, carousel
bool motion = true, lowLight = false, autoDim = true;
uint32_t lastActivity = 0;
bool haveStorage = false;
byte mouseSpeed=1, theme=0;
bool digital=false, info=false;
float slide=0;
uint32_t bootAt, toastAt;
const char* toastText=nullptr;
void notifyUser(const char* msg){ toastText=msg; toastAt=millis(); }

// ----- PocketUI -----
// Shared drawing primitives for the 64 x 128 portrait viewport.
extern Adafruit_SSD1306 display;
namespace ui {
inline void text(int x, int y, const String& s) {
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(x, y);
  display.print(s);
}

inline void center(int ox, int y, const String& s) {
  ui::text(ox + (64 - 6 * (int)s.length()) / 2, y, s);
}

// Invert completed glyphs. The focus always follows the discrete selection.
inline void focus(int x, int y, int w, int h) {
  display.fillRoundRect(x, y, w, h, 3, SSD1306_INVERSE);
}

// Compact uppercase cut for headings. Fall back to the body font for user text.
const byte caps[][7] PROGMEM={
 {14,27,27,31,27,27,27},{30,27,27,30,27,27,30},{15,24,24,24,24,24,15},
 {30,27,27,27,27,27,30},{31,24,24,30,24,24,31},{31,24,24,30,24,24,24},
 {15,24,24,27,27,27,15},{27,27,27,31,27,27,27},{30,12,12,12,12,12,30},
 {7,3,3,3,3,27,14},{27,27,30,28,30,27,27},{24,24,24,24,24,24,31},
 {17,27,31,21,17,17,17},{19,27,27,31,23,19,19},{14,27,27,27,27,27,14},
 {30,27,27,30,24,24,24},{14,27,27,27,27,29,15},{30,27,27,30,30,27,27},
 {15,24,24,14,3,3,30},{31,12,12,12,12,12,12},{27,27,27,27,27,27,14},
 {27,27,27,27,27,14,4},{17,17,17,21,31,27,17},{27,27,14,4,14,27,27},
 {27,27,27,14,12,12,12},{31,3,6,12,24,24,31}
};
inline void heading(int ox,int y,const String& label){
  int x=ox+(65-int(label.length())*6)/2;
  for(unsigned i=0;i<label.length();i++,x+=6){
    char c=label[i];
    if(c<'A'||c>'Z'){ui::text(x,y,String(c));continue;}
    for(int r=0;r<7;r++)for(int k=0;k<5;k++)
      if(caps[c-'A'][r]&(16>>k))display.drawPixel(x+k,y+r,WHITE);
  }
}
inline void title(int ox, const String& s) {
  ui::heading(ox,3,s);
  display.fillRoundRect(ox+24,13,16,2,1,WHITE);
}

inline void tab(int ox, int y, const String& label) {
  ui::heading(ox,y,label);
  for (int i=0; i<4; ++i) {
    display.drawPixel(ox+2+i, y+3-i, SSD1306_WHITE);
    display.drawPixel(ox+2+i, y+3+i, SSD1306_WHITE);
    display.drawPixel(ox+61-i, y+3-i, SSD1306_WHITE);
    display.drawPixel(ox+61-i, y+3+i, SSD1306_WHITE);
  }
}

inline void signal(int x, int y, int level) {
  for (int i=0; i<4; ++i) {
    int height = i<level ? i*2+2 : 1;
    display.fillRect(x+3*i, y+8-height, 2, height, SSD1306_WHITE);
  }
}

inline String digits(int n) {
  return n < 10 ? String("0") + String(n) : String(n);
}

inline String ticker(const String &s, int width) {
  // Dwell on both ends. Never show a blank gap or splice the SSID.
  if(int(s.length())<=width)return s;
  static String previous;
  static uint32_t began=0;
  if(previous!=s){previous=s;began=millis();}
  int span=int(s.length())-width;
  int phase=(uint32_t(millis()-began)/350)%(span+6);
  int start=motion?constrain(phase-2,0,span):0;
  return s.substring(start,start+width);
}

inline void meter(int ox, int y, int value, int total) {
  int fill=total>0?int(60LL*constrain(value,0,total)/total):0;
  display.drawLine(ox+2,y+2,ox+61,y+2,WHITE);
  if(fill)display.fillRect(ox+2,y+1,fill,3,WHITE);
}
}

// ----- Orbit -----
// Twelve significant bits per row, MSB first. Shared by the dock and empty states.
namespace orbit {
// 12 px menu glyphs and 10 px action glyphs, one bit per pixel.
const uint16_t glyphs[][12] PROGMEM = {
 {0x0f0,0x30c,0x402,0x861,0x861,0x861,0x831,0x819,0x801,0x402,0x30c,0x0f0},
 {0x3fc,0x402,0x5fa,0x5fa,0x402,0x56a,0x402,0x56a,0x40a,0x56a,0x402,0x3fc},
 {0,0x1f8,0x30c,0x204,0xe07,0x7fe,0xfff,0x99f & 0xf99,0xfff,0x7fe,0x606,0},
 {0,0x1f8,0x7fe,0xc03,0x1f8,0x3fc,0x204,0x00,0x060,0x060,0,0},
 {0x0e0,0x0e0,0x0e0,0,0xeee,0xeee,0xeee,0,0xeee,0xaaa,0xeee,0},
 {0,0x7fe,0xffb,0xc7f,0xc00,0xffe,0x7ff,0x003,0x3ff,0x1fe,0,0},
 {0x0f0,0x264,0x462,0x402,0x462,0x462,0x7fe,0x402,0x402,0x402,0x204,0x0f0},
 {0x060,0x198,0x626,0x89d,0xb05,0x8c1,0x861,0x861,0x861,0x666,0x1f8,0x060},
 {0,0x801,0xc03,0xfff,0x7fe,0x666,0x732,0x3fc,0x1f8,0x168,0x168,0},
 {0x3fe,0x202,0xefa,0x202,0x202,0xefa,0x202,0x202,0xee2,0x202,0x202,0x3fe},
 {0,0x200,0x200,0xf9f,0x200,0x200,0,0x89f,0x500,0x200,0x51f,0x880},
 {0,0x300,0xfff,0x300,0,0x00c,0xfff,0x00c,0,0x0c0,0xfff,0x0c0}
};
enum Action { Back,Select,Trash,Edit,Check,Cancel,Pause,Play,Retry,Best,History,Signal,Lock,Bluetooth,Light,Settings,Error,Success,Add,Erase };
const uint16_t marks[][10] PROGMEM={
 {0,64,128,256,1022,257,129,65,14,0},
 {0,256,384,448,480,496,384,64,32,0},
 {48,510,0,258,330,330,330,330,258,252},
 {6,15,22,44,88,176,352,448,0,1023},
 {0,0,3,6,12,408,240,96,0,0},
 {0,390,204,120,48,120,204,390,0,0},
 {0,204,204,204,204,204,204,204,204,0},
 {0,128,192,224,240,240,224,192,128,0},
 {0,316,322,385,481,1,257,130,124,0},
 {0,1023,657,657,462,120,48,48,252,0},
 {60,66,273,401,497,25,5,129,66,60},
 {0,0,3,3,27,27,219,219,731,731},
 {120,132,132,132,510,510,462,462,510,510},
 {32,48,296,164,104,48,104,164,296,48},
 {32,258,120,132,645,132,120,258,32,0},
 {0,192,1023,192,0,12,1023,12,0,0},
 {120,132,306,561,561,513,561,258,132,120},
 {120,132,258,517,521,593,545,258,132,120},
 {0,48,48,48,1023,1023,48,48,48,0},
 {0,127,129,293,529,529,293,129,127,0}
};
inline void symbol(int x,int y,int id){
  for(int j=0;j<10;j++)for(int i=0;i<10;i++)
    if(marks[id][j]&(512>>i))display.drawPixel(x+i,y+j,WHITE);
}
inline void icon(int x,int y,int id){
  for(int j=0;j<12;j++)for(int i=0;i<12;i++)
    if(glyphs[id][j]&(2048>>i))display.drawPixel(x+i,y+j,WHITE);
}
const uint32_t heroes[][24] PROGMEM = {
  {0x003c00,0x01ff80,0x07c3e0,0x0e0070,0x1c1838,0x38181c,0x30180c,0x601806,0x601806,0x601806,0xc03c03,0xc03c03,0xc03c03,0xc03f03,0x600786,0x6001c6,0x6000c6,0x30000c,0x38001c,0x1c0038,0x0e0070,0x07c3e0,0x01ff80,0x003c00},
  {0x07ffe0,0x0ffff0,0x1c0038,0x38001c,0x37ffec,0x37fe6c,0x37fe6c,0x37ffec,0x37ffec,0x30000c,0x30000c,0x3739cc,0x3739cc,0x3739cc,0x3001cc,0x3001cc,0x3739cc,0x3739cc,0x3739cc,0x30000c,0x38001c,0x1c0038,0x0ffff0,0x07ffe0},
  {0x000000,0x000000,0x000000,0x000000,0x000000,0x03ffc0,0x07ffe0,0x0f00f0,0x1f00f8,0xfe007f,0xfe007f,0x1c0038,0x7ffffe,0x7ffffe,0xc1ff83,0xc1ff83,0xffffff,0xfe007f,0x7e007e,0x7ffffe,0x3ffffc,0x3c003c,0x3c003c,0x000000},
  {0x000000,0x03ffc0,0x1ffff8,0x7ffffe,0xfc003f,0xf0000f,0xc00003,0x81ff81,0x07ffe0,0x1ffff8,0x3e007c,0x78001e,0x30000c,0x00ff00,0x03ffc0,0x07ffe0,0x0381c0,0x010080,0x000000,0x003c00,0x003c00,0x007e00,0x003c00,0x000000},
  {0x007800,0x00fc00,0x00fc00,0x00fc00,0x00fc00,0x007800,0x000000,0x3c78f0,0x7efdf8,0x7efdf8,0x7efdf8,0x7efdf8,0x3c78f0,0x000000,0x000000,0x000000,0x3c78f0,0x428508,0x428508,0x428508,0x428508,0x3c78f0,0x000000,0x000000},
  {0x000000,0x0ffff0,0x3ffffc,0x3ffffc,0x7fff9e,0x7fff9e,0x7c03fc,0x7c03fc,0x7c03f0,0x7c0000,0x7ffff8,0x7ffffc,0x7ffffe,0x3ffffe,0x1ffffe,0x00003e,0x00003e,0x00003e,0x07fffe,0x0ffffe,0x1ffffe,0x0ffffc,0x07fff8,0x000000},
  {0x003c00,0x01ff80,0x03dbc0,0x0718e0,0x0e1870,0x0c3c30,0x0c3c30,0x183c18,0x183c18,0x181818,0x181818,0x1ffff8,0x1ffff8,0x180018,0x180018,0x180018,0x180018,0x0c0030,0x0c0030,0x0e0070,0x0700e0,0x03c3c0,0x01ff80,0x003c00},
  {0x001800,0x007e00,0x01ff80,0x03c3c0,0x0f03f0,0x3e0ffc,0x781e1e,0x78781e,0x7ff07e,0x6fc0f6,0x63c3c6,0x61ff86,0x607e06,0x601806,0x601806,0x601806,0x601806,0x78181e,0x3e187c,0x0f18f0,0x03dbc0,0x01ff80,0x007e00,0x001800},
  {0x000000,0xe00007,0xe00007,0xf0000f,0xf1ff8f,0xffffff,0xffffff,0xffffff,0x7ffffe,0x78ff1e,0x383c1c,0x38181c,0x1c1838,0x1f18f8,0x0fe7f0,0x0fe7f0,0x07ffe0,0x01ff80,0x01ff80,0x019980,0x019980,0x019980,0x019980,0x000000},
  {0x000000,0x03ffe0,0x0ffff8,0x0c0018,0x00000c,0x7e000c,0x7e7fcc,0x007fcc,0x00000c,0x00000c,0x00000c,0x7e7fcc,0x7e7fcc,0x00000c,0x00000c,0x00000c,0x007e0c,0x7e7e0c,0x7e000c,0x00000c,0x0c0018,0x0ffff8,0x03ffe0,0x000000},
  {0x000000,0x060000,0x060000,0x060000,0x060000,0x7fe3fe,0x7fe3fe,0x060000,0x060000,0x060000,0x060000,0x000000,0x000000,0x000000,0x30c000,0x39c3fe,0x1f83fe,0x0f0000,0x0f0000,0x1f83fe,0x39c3fe,0x30c000,0x000000,0x000000},
  {0x000000,0x0c0000,0x3f0000,0x3f0000,0x73fffe,0x73fffe,0x3f0000,0x3f0000,0x0c0180,0x0007e0,0x0007e0,0x7ffe7e,0x7ffe7e,0x0007e0,0x0007e0,0x001980,0x007e00,0x007e00,0x7fe7fe,0x7fe7fe,0x007e00,0x007e00,0x001800,0x000000},
};
const uint32_t numerals[][34] PROGMEM = {
  {0x007e00,0x03ffc0,0x0ffff0,0x1ffff8,0x3ffffc,0x3f81fc,0x7e007e,0x7c003e,0x7c003e,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0x7c003e,0x7c003e,0x7e007e,0x3f81fc,0x3ffffc,0x1ffff8,0x0ffff0,0x03ffc0,0x007e00},
  {0x001f00,0x003f00,0x007f00,0x01ff00,0x03ff00,0x07ff00,0x0fff00,0x0fff00,0x0fff00,0x0fdf00,0x0f9f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x001f00,0x0ffffc,0x0ffffc,0x0ffffc,0x0ffffc,0x0ffffc},
  {0x00ff00,0x07ffe0,0x0ffff0,0x1ffff8,0x3ffffc,0x7f00fe,0x7e007e,0x7c003e,0xf8001f,0xf8001f,0x00001f,0x00001f,0x00001f,0x00007e,0x0000fe,0x0003fe,0x0007fc,0x000ffc,0x001ff8,0x003ff0,0x00ffc0,0x01ff80,0x03ff00,0x07fe00,0x0ffc00,0x3ff000,0x7fe000,0xffc000,0xff8000,0xffffff,0xffffff,0xffffff,0xffffff,0xffffff},
  {0x01ff00,0x0fffe0,0x1ffff0,0x3ffff8,0x7ffffc,0x7f01fc,0x7c007c,0xfc007e,0xf8003e,0x00003e,0x00003e,0x00007e,0x00007c,0x0001fc,0x007ffc,0x007ff8,0x007ff0,0x007ff8,0x007ffc,0x0000fe,0x00007e,0x00003e,0x00001f,0x00001f,0xf8001f,0xf8001f,0x7c003e,0x7e007e,0x7f00fe,0x3ffffc,0x1ffff8,0x0ffff0,0x07ffe0,0x00ff00},
  {0x0007e0,0x000fe0,0x000fe0,0x001fe0,0x003fe0,0x003fe0,0x007fe0,0x00ffe0,0x00ffe0,0x01ffe0,0x03ffe0,0x07fbe0,0x07fbe0,0x0ff3e0,0x1fe3e0,0x1fc3e0,0x3fc3e0,0x7f83e0,0x7f03e0,0xff03e0,0xffffff,0xffffff,0xffffff,0xffffff,0xffffff,0x0003e0,0x0003e0,0x0003e0,0x0003e0,0x0003e0,0x0003e0,0x0003e0,0x0003e0,0x0003e0},
  {0xfffffe,0xfffffe,0xfffffe,0xfffffe,0xfffffe,0xf80000,0xf80000,0xf80000,0xf80000,0xf80000,0xf80000,0xf80000,0xf8ff00,0xffffe0,0xfffff0,0xfffff8,0xfffffc,0xff00fe,0xf8007e,0x00003e,0x00001f,0x00001f,0x00001f,0x00001f,0x00001f,0xf8001f,0x7c003e,0x7e007e,0x7f00fe,0x3ffffc,0x1ffff8,0x0ffff0,0x07ffe0,0x00ff00},
  {0x007c00,0x03ff80,0x0fffe0,0x1ffff0,0x3ffff8,0x3f83f8,0x7e00fc,0x7c007c,0x7c0000,0xf80000,0xf80000,0xf80000,0xf80000,0xf8ff00,0xffffe0,0xfffff0,0xfffff8,0xfffffc,0xff00fe,0xfe007e,0xfc003e,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0x7c003e,0x7e007e,0x7f00fe,0x3ffffc,0x1ffff8,0x0ffff0,0x07ffe0,0x00ff00},
  {0xffffff,0xffffff,0xffffff,0xffffff,0xffffff,0x00003f,0x00007f,0x00007f,0x00007f,0x0000fe,0x0001fc,0x0001fc,0x0001fc,0x0003f8,0x0007f0,0x0007f0,0x0007f0,0x000fe0,0x001fc0,0x001fc0,0x001fc0,0x003f80,0x007f00,0x007f00,0x007f00,0x00fe00,0x01fc00,0x01fc00,0x01fc00,0x03f800,0x03f000,0x03f000,0x03f000,0x03e000},
  {0x00ff00,0x07ffe0,0x0ffff0,0x1ffff8,0x3ffffc,0x3f81fc,0x3e007c,0x7e007e,0x7c003e,0x7c003e,0x7c003e,0x7e007e,0x3e007c,0x3f81fc,0x3ffffc,0x1ffff8,0x0ffff0,0x1ffff8,0x3ffffc,0x7f00fe,0x7e007e,0x7c003e,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0x7c003e,0x7e007e,0x7f00fe,0x3ffffc,0x1ffff8,0x0ffff0,0x07ffe0,0x00ff00},
  {0x00ff00,0x07ffe0,0x0ffff0,0x1ffff8,0x3ffffc,0x7f00fe,0x7e007e,0x7c003e,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0xf8001f,0x7c003f,0x7e007f,0x7f00ff,0x3fffff,0x1fffff,0x0fffff,0x07ffff,0x00ff1f,0x00001f,0x00001f,0x00001f,0x00001f,0x00003e,0x3e003e,0x3f007e,0x1fc1fc,0x1ffffc,0x0ffff8,0x07fff0,0x01ffc0,0x003e00},
};
inline void wide(int x,int y,const uint32_t* rows,int height){
  for(int j=0;j<height;j++)for(int i=0;i<24;i++)
    if(rows[j]&(0x800000UL>>i))display.drawPixel(x+i,y+j,WHITE);
}
inline void hero(int x,int y,int id){orbit::wide(x,y,heroes[id],24);}
inline void pair(int ox,int y,int n){
  orbit::wide(ox+5,y,numerals[n/10],34);
  orbit::wide(ox+35,y,numerals[n%10],34);
}
}

// The standard portrait action and footer share a 2 px safe area.
namespace ui {
inline void action(int ox,int y,const String& label,int mark){
  int w=label.length()*6+14;
  orbit::symbol(ox+(64-w)/2,y+3,mark);
  ui::text(ox+(64-w)/2+14,y+5,label);
  ui::focus(ox+3,y,58,17);
}
inline void back(int ox){
  orbit::symbol(ox+13,115,orbit::Back);
  ui::text(ox+27,117,"Back");
}
inline void toggle(int x,int y,bool on){
  display.drawRoundRect(x,y,14,8,4,WHITE);
  if(on)display.fillRoundRect(x+7,y+2,5,4,2,WHITE);
  else display.drawRoundRect(x+2,y+2,5,4,2,WHITE);
}
}

// ----- CalculatorUI -----
// Hand-drawn key legends. Bits run from left to right, high bit first.
// Keep the two layouts on the same baseline so the digits never move.
namespace calcui {
constexpr int pitch=16, size=14;
inline int top(bool science){return science ? 30 : 46;}
inline int keyX(int col){return 1+col*pitch;}
inline int keyY(int row,bool science){return top(science)+row*pitch;}

// Six by eight, with heavy verticals and one-pixel crossbars.
const byte digits[10][8] PROGMEM = {
  {0x1e,0x33,0x33,0x33,0x33,0x33,0x33,0x1e},
  {0x0c,0x1c,0x3c,0x0c,0x0c,0x0c,0x0c,0x1e},
  {0x1e,0x33,0x03,0x06,0x0c,0x18,0x30,0x3f},
  {0x3e,0x03,0x03,0x0e,0x03,0x03,0x33,0x1e},
  {0x06,0x0e,0x1e,0x36,0x26,0x3f,0x06,0x06},
  {0x3f,0x30,0x30,0x3e,0x03,0x03,0x33,0x1e},
  {0x0e,0x18,0x30,0x3e,0x33,0x33,0x33,0x1e},
  {0x3f,0x03,0x06,0x06,0x0c,0x0c,0x18,0x18},
  {0x1e,0x33,0x33,0x1e,0x33,0x33,0x33,0x1e},
  {0x1e,0x33,0x33,0x33,0x1f,0x03,0x06,0x1c}
};

struct Mark { char code; byte width,height; uint16_t rows[10]; };
const Mark marks[] PROGMEM = {
  {'/',8,8, {0x18,0x18,0,0xff,0xff,0,0x18,0x18}},
  {'*',8,8, {0x0c3,0x066,0x03c,0x018,0x018,0x03c,0x066,0x0c3}},
  {'-',8,2, {0xff,0xff}},
  {'+',8,8, {0x18,0x18,0x18,0xff,0xff,0x18,0x18,0x18}},
  {'=',8,6, {0xff,0xff,0,0,0xff,0xff}},
  {'C',10,7, {0x18e,0x251,0x250,0x3d0,0x250,0x251,0x24e}},
  {'.',2,8, {0,0,0,0,0,0,3,3}},
  {'<',10,8,{0x07f,0x081,0x129,0x211,0x211,0x129,0x081,0x07f}},
  {'n',8,10,{0x18,0x18,0x7e,0x7e,0x18,0x18,0,0,0x7e,0x7e}},
  {'f',10,9, {0x038,0x064,0x060,0x1f8,0x0c0,0x0c9,0x0c6,0x0c6,0x389}},
  {'R',10,8, {0x01f,0x030,0x030,0x030,0x360,0x160,0x0c0,0x0c0}},
  {'^',10,9, {0x007,0x001,0x007,0x214,0x127,0x0c0,0x0c0,0x120,0x210}},
  {'S',10,7, {0x020,0x000,0x38e,0x229,0x3a9,0x0a9,0x3a9}},
  {'T',11,5, {0x777,0x454,0x457,0x451,0x777}},
};

template<typename T>
inline void stamp(int x,int y,const T* rows,int w,int h,int scale=1){
  for(int j=0;j<h;j++){
    unsigned bits=rows[j];
    for(int i=0;i<w;i++){
      if(bits & (1u<<(w-1-i)))
        display.fillRect(x+i*scale,y+j*scale,scale,scale,SSD1306_WHITE);
    }
  }
}

inline void legend(int x,int y,char code){
  if(code>='0' && code<='9'){
    stamp(x+4,y+3,digits[code-'0'],6,8);
    return;
  }
  for(const auto& symbol:marks){
    if(symbol.code!=code)continue;
    stamp(x+(size-symbol.width)/2,y+(size-symbol.height)/2,
          symbol.rows,symbol.width,symbol.height);
    return;
  }
}

// Invert the selected legend first, then outline the remaining keys.
// This keeps a continuous silhouette even on the selected key's corners.
inline void highlight(int x,int y,bool pressed){
  if(pressed)ui::focus(x,y+1,size,size-2);
  else ui::focus(x,y,size,size);
}
inline void keycaps(int ox,int rows,int x,int y,bool pressed){
  calcui::highlight(ox+x,y,pressed);
  for(int r=0;r<rows;r++)for(int c=0;c<4;c++){
    int left=keyX(c), up=keyY(r,rows==6);
    if(x==left && y==up)continue;
    display.drawRoundRect(ox+left,up,size,size,3,WHITE);
  }
}

// Tiny numeric face for the working line and long results. A 15-byte
// scientific result fits without scrolling or hiding the exponent.
const byte small[][5] PROGMEM = {
  {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,3,1,7},{5,5,7,1,1},
  {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
  {2,2,7,2,2},{0,0,7,0,0},{0,5,2,5,0},{2,0,7,0,2},{0,0,0,0,2},
  {7,4,6,4,7},{6,5,6,5,5},{0,7,0,7,0},
  {7,4,7,1,7},{7,2,2,2,7},{5,7,7,7,5},{7,4,4,4,7},{7,5,5,5,7},
  {1,1,5,3,2},{7,1,7,4,7},{7,4,6,4,7}
};
inline void expression(int right,int y,const char* s,int limit){
  const char alphabet[]="0123456789+-*/.eR=SINCOv^E";
  int n=strlen(s);
  int offset=0;
  if(n>limit){
    int travel=n-limit;
    int phase=motion?(millis()/400)%(travel*2+6):0;
    offset=constrain(min(phase-2,2*travel+3-phase),0,travel);
    n=limit;
  }
  int x=right-n*4+1;
  for(int i=0;i<n;i++,x+=4){
    const char* p=strchr(alphabet,s[i+offset]);
    if(s[i+offset]=='^'){
      static const byte exponent[]={6,1,2,7};
      stamp(x+1,y-2,exponent,3,4);
    }else if(p)stamp(x,y,small[p-alphabet],3,5);
    if(s[i+offset]=='v' && !i)display.drawLine(x+2,y,x+3,y,SSD1306_WHITE);
  }
}

// A separate 12 x 20 face for the main readout avoids scaling up the
// small key legends. Curves and diagonals are cut on the OLED pixel grid.
const uint16_t large[10][20] PROGMEM={
  {0x0f0,0x3fc,0x7fe,0x70e,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,
   0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0x70e,0x7fe,0x3fc,0x0f0},
  {0x030,0x070,0x0f0,0x1f0,0x3f0,0x7f0,0x6f0,0x4f0,0x0f0,0x0f0,
   0x0f0,0x0f0,0x0f0,0x0f0,0x0f0,0x0f0,0x0f0,0x7fe,0x7fe,0x7fe},
  {0x1f8,0x3fc,0x7fe,0xf0f,0xf0f,0xf0f,0x00f,0x01e,0x03e,0x07c,
   0x0f8,0x1f0,0x3e0,0x7c0,0x780,0xf00,0xf00,0xfff,0xfff,0xfff},
  {0x1f8,0x3fc,0x7fe,0xf0f,0xf0f,0x00f,0x00f,0x01e,0x0fc,0x0f8,
   0x0fc,0x01e,0x00f,0x00f,0x00f,0xf0f,0xf0f,0x7fe,0x3fc,0x1f8},
  {0x01e,0x03e,0x03e,0x07e,0x0fe,0x0fe,0x1fe,0x1de,0x39e,0x39e,
   0x71e,0x71e,0xe1e,0xfff,0xfff,0xfff,0x01e,0x01e,0x01e,0x01e},
  {0xfff,0xfff,0xfff,0xf00,0xf00,0xf00,0xf00,0xff8,0xffc,0xffe,
   0x01f,0x00f,0x00f,0x00f,0x00f,0xf0f,0xf0f,0x7fe,0x3fc,0x1f8},
  {0x03e,0x0fe,0x1fe,0x3c0,0x780,0x780,0xf00,0xf00,0xff8,0xffc,
   0xffe,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0x7fe,0x3fc,0x1f8},
  {0xfff,0xfff,0xfff,0x00f,0x01e,0x01e,0x03c,0x03c,0x078,0x078,
   0x0f0,0x0f0,0x0f0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0,0x1e0},
  {0x1f8,0x3fc,0x7fe,0xf0f,0xf0f,0xf0f,0xf0f,0x70e,0x7fe,0x3fc,
   0x7fe,0x70e,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0x7fe,0x3fc,0x1f8},
  {0x1f8,0x3fc,0x7fe,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0xf0f,0x7ff,
   0x3ff,0x1ff,0x00f,0x00f,0x01e,0x01e,0x03c,0x7f8,0x7f0,0x7c0}
};

// Four by seven digits for a full 12-character input. Keep the
// decimal point on the baseline, including in the history list.
const byte condensed[][7] PROGMEM={
  {6,9,9,9,9,9,6},{2,6,10,2,2,2,7},{6,9,1,2,4,8,15},
  {14,1,1,6,1,1,14},{2,6,10,10,15,2,2},{15,8,8,14,1,9,6},
  {6,8,8,14,9,9,6},{15,1,1,2,4,4,4},{6,9,9,6,9,9,6},
  {6,9,9,7,1,1,6},{0,0,0,15,0,0,0},{0,0,0,0,0,0,4}
};
inline void readout(int right,int bottom,const char* s,bool tall){
  int w=-1;
  for(const char* p=s;*p;++p)w+=*p=='.'?3:7;
  if(strchr(s,'e')||strchr(s,'E')||strlen(s)>12){
    expression(right,bottom-7,s,15);
  }else if(w>60){
    int x=right+1-5*strlen(s);
    for(;*s;++s,x+=5){
      const auto* glyph=condensed[*s=='-'?10:*s=='.'?11:*s-'0'];
      stamp(x,bottom-7,glyph,4,7);
    }
  }else{
    int x=right-w;
    for(;*s;++s){
      if(*s=='.')display.fillRect(x,bottom-2,2,2,SSD1306_WHITE);
      else if(*s=='-')display.fillRect(x,bottom-(tall?7:5),6,2,SSD1306_WHITE);
      else{
        const byte* glyph=digits[*s-'0'];
        if(tall){
          // Preserve the one-pixel crossbars, extend the stems.
          const byte lines[]={0,1,1,2,2,3,4,4,5,5,6,6,7};
          for(int i=0;i<13;i++)stamp(x,bottom-13+i,glyph+lines[i],6,1);
        }else stamp(x,bottom-8,glyph,6,8);
      }
      x+=*s=='.'?3:7;
    }
  }
}

inline void value(int ox,int bottom,int maxScale,const char* s){
  if(!strchr(s,'E') && !strchr(s,'e')){
    int width=-3;
    for(const char* p=s;*p;++p)width+=*p=='.'?7:15;
    if(width<=60){
      int x=ox+62-width;
      for(const char* p=s;*p;++p){
        if(*p>='0' && *p<='9'){
          const uint16_t* glyph=large[*p-'0'];
          if(maxScale==3)stamp(x,bottom-21,glyph,12,20);
          else{
            // Short display: trim the middle of the stems, keeping the curves.
            stamp(x,bottom-16,glyph,12,5);
            stamp(x,bottom-11,glyph+7,12,6);
            stamp(x,bottom-5,glyph+15,12,5);
          }
        }else if(*p=='.')display.fillRect(x,bottom-5,4,4,SSD1306_WHITE);
        else if(*p=='-')display.fillRect(x,bottom-(maxScale==3?12:9),12,3,SSD1306_WHITE);
        x+=*p=='.'?7:15;
      }
      return;
    }
  }
  // Preserve every stored digit. Use the same baseline for a full-width
  // decimal and for the mantissa of an exponential result.
  const char *exp=strchr(s,'e');
  if(!exp)exp=strchr(s,'E');
  int count=exp?int(exp-s):int(strlen(s));
  if(exp && count<=5){
    // Keep a short mantissa large and set its exponent on the same line.
    char mantissa[6];
    memcpy(mantissa,s,count);
    mantissa[count]=0;
    readout(ox+58-4*int(strlen(exp)),bottom-2,mantissa,true);
    expression(ox+62,bottom-14,exp,5);
    return;
  }
  if(exp || count>8){
    bool fullNegative=count==13 && *s=='-';
    if(fullNegative){
      display.fillRect(ox+1,bottom-8,2,2,WHITE);
      s++;count--;
    }
    bool thin=count>12;
    int pitch=thin?4:5;
    int base=exp?bottom-7:bottom-2;
    int height=(exp && maxScale==2)?7:(thin?9:11);
    int x=ox+63-count*pitch+fullNegative;
    for(int i=0;i<count;i++,x+=pitch){
      char c=s[i];
      if(c=='.'){display.fillRect(x,base-2,2,2,WHITE);continue;}
      if(c=='-'){display.fillRect(x,base-height/2,pitch-1,1,WHITE);continue;}
      if(c<'0'||c>'9')continue;
      for(int j=0;j<height;j++){
        int r=(j*6+(height-1)/2)/(height-1);
        if(thin)stamp(x,base-height+j,small[c-'0']+(j*4+(height-1)/2)/(height-1),3,1);
        else stamp(x,base-height+j,condensed[c-'0']+r,4,1);
      }
    }
    if(exp)expression(ox+62,bottom-5,exp,6);
    return;
  }
  readout(ox+62,bottom-2,s,true);
}

// A taller result line separates the answer from the 3x5 expression.
inline void answer(int right,int bottom,const char* s){
  if(strlen(s)<=12 && !strchr(s,'e') && !strchr(s,'E')){
    readout(right,bottom,s,false);
    return;
  }
  const char alphabet[]="0123456789+-*/.e";
  int x=right+1-4*int(strlen(s));
  for(;*s;s++,x+=4){
    const char* p=strchr(alphabet,*s=='E'?'e':*s);
    if(!p)continue;
    const byte rows[]={0,1,1,2,3,3,4};
    for(int i=0;i<7;i++)stamp(x,bottom-7+i,small[p-alphabet]+rows[i],3,1);
  }
}

// Both operands fit on two 3x5 lines, even with Motion off. Keep the
// exponent sign with its number when looking for the binary operator.
inline int formulaBreak(const char* s){
  if(strlen(s)<=15)return 0;
  if(*s=='S' || *s=='C')return 3;
  if(*s=='v')return 0;
  for(int i=1;i<=15 && s[i+1];i++){
    if(strchr("+-*/",s[i]) && s[i-1]!='e' && s[i-1]!='E')
      return i<15 ? i+1 : i;
  }
  return 0;
}
inline bool formula(int ox,int y,const char* s,bool left){
  int split=formulaBreak(s);
  if(left && !split)y+=3;
  if(split){
    char first[16];
    memcpy(first,s,split);
    first[split]=0;
    expression(ox+(left?2+4*split:62),y,first,15);
    s+=split;
    y+=7;
  }
  int n=strlen(s);
  const char* dot=strchr(s,'.');
  if(n==16 && dot){
    // A full 15-character operand plus an operator. Give the point a
    // two-pixel advance instead of four so the line has a clear margin.
    int before=dot-s;
    char first[16];
    memcpy(first,s,before);
    first[before]=0;
    expression(ox+4*before,y,first,15);
    display.drawPixel(ox+4*before+1,y+4,WHITE);
    expression(ox+62,y,dot+1,15);
  }else expression(ox+(n==16?63:left?2+4*n:62),y,s,16);
  return split!=0;
}
}

// Short, tracked instrument labels. Values and controls use the larger faces.
namespace ui {
const byte micro[][5] PROGMEM={
  {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},
  {7,4,6,4,7},{7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},
  {7,2,2,2,7},{1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},
  {5,7,5,5,5},{5,5,7,7,5},{2,5,5,5,2},{6,5,6,4,4},
  {2,5,5,7,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
  {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
  {5,5,2,2,2},{7,1,2,4,7},
  {1,1,2,4,4},{0,0,7,0,0},{0,2,0,2,0},{0,0,0,0,2},
  {0,2,7,2,0},{2,5,2,0,0}
};
inline void label(int x,int y,const char *s){
  for(;*s;s++,x+=4){
    char c=*s;
    if(c>='0' && c<='9')calcui::stamp(x,y,calcui::small[c-'0'],3,5);
    else if(c>='A' && c<='Z')calcui::stamp(x,y,micro[c-'A'],3,5);
    else{
      const char *punct="/-:.+*", *p=strchr(punct,c);
      if(p)calcui::stamp(x,y,micro[26+(p-punct)],3,5);
    }
  }
}
inline void countLabel(int right,int y,int value){
  char digits[12];
  int length=snprintf(digits,sizeof(digits),"%d",value);
  label(right-length*4+1,y,digits);
}
inline void caption(int ox,int y,const char *s){
  label(ox+32-int(strlen(s))*2,y,s);
}
inline void arrow(int x,int y,int dx,int dy){
  for(int n=-3;n<=3;n++){
    int p=2-abs(n);
    display.drawPixel(x+p*dx+n*dy,y+p*dy+n*dx,WHITE);
  }
}
inline void hint(int ox,int y,const char *s,int dx,int dy){
  int start=ox+27-int(strlen(s))*2;
  arrow(start+2,y+2,dx,dy);
  label(start+10,y,s);
}
inline void marker(int x,int y,int pos,int count,int width){
  for(int i=0;i<count;i++){
    int start=x+i*width/count,end=x+(i+1)*width/count-1;
    display.fillRect(start,y+(i==pos?0:1),end-start,i==pos?3:1,WHITE);
  }
}
inline void smallPair(int x,int y,int n){
  calcui::stamp(x,y,calcui::digits[n/10%10],6,8);
  calcui::stamp(x+8,y,calcui::digits[n%10],6,8);
}
inline void clockHeader(int ox,const char *title,int page){
  tab(ox,2,title);
  marker(ox+19,13,page,4,27);
}
inline void checkBox(int x,int y,bool checked){
  if(checked){
    display.fillRoundRect(x,y,10,10,2,WHITE);
    display.drawLine(x+2,y+5,x+4,y+7,BLACK);
    display.drawLine(x+4,y+7,x+8,y+2,BLACK);
  }else display.drawRoundRect(x,y,10,10,2,WHITE);
}
}

// ----- Arcade -----
namespace arcade {
// Rear profiles at three distances, followed by the player coupe.
const byte distant[] PROGMEM={
  0x70,0xf8,0x88
};
const byte middle[] PROGMEM={
  0x3e,0x00,0x41,0x00,0xff,0x80,0x80,0x80,0xe3,0x80,0x63,0x00
};
const byte close[] PROGMEM={
  0x1f,0xc0,0x20,0x20,0x40,0x10,0xff,0xf8,0x80,0x08,0xef,0xb8,
  0x80,0x08,0x7f,0xf0,0x30,0x60
};
const byte coupe[] PROGMEM={
  0x07,0xe0,0x18,0x18,0x20,0x04,0x27,0xe4,0x40,0x02,
  0x7f,0xfe,0x80,0x01,0xe0,0x07,0xb0,0x0d,0x80,0x01,
  0x83,0xc1,0x7f,0xfe,0x60,0x06,0x60,0x06,0x60,0x06
};

inline int trafficY(float depth){return 37+int(depth*0.68f);}
inline int laneSpan(int y){return 10+(y-37)*66/74;}
inline int trafficX(int carX,int y){
  return 32+(carX-27)*min(76,laneSpan(y))/76;
}

inline void traffic(int ox,int carX,float depth){
  int y=trafficY(depth);
  int x=ox+trafficX(carX,y);
  int w=y<56?5:y<83?9:13;
  int h=y<56?3:y<83?6:9;
  display.fillRect(x-w/2-1,y-1,w+2,h+2,BLACK);
  display.drawBitmap(x-w/2,y,y<56?distant:y<83?middle:close,w,h,WHITE);
}

// Fit a non-negative counter into a fixed span. Both counters must stay
// readable at rest, including all ten digits of a stored 32-bit record.
inline int counter(int x,int y,int width,int value,bool right){
  char text[11];
  int len=snprintf(text,sizeof(text),"%d",max(0,value));
  int pitch=len*7-1<=width?7:len*5-1<=width?5:4;
  if(right)x+=width+1-len*pitch;
  for(int n=0;n<len;n++){
    int digit=text[n]-'0';
    if(pitch==7)calcui::stamp(x+n*pitch,y,calcui::digits[digit],6,8);
    else if(pitch==5)calcui::stamp(x+n*pitch,y+1,calcui::condensed[digit],4,7);
    else calcui::stamp(x+n*pitch,y+2,calcui::small[digit],3,5);
  }
  return x;
}
inline void racerScores(int ox,int passed,int best){
  if(passed>9999999 || best>9999999){
    ui::label(ox+2,2,"NOW");
    ui::label(ox+2,12,"BEST");
    counter(ox+19,0,43,passed,true);
    counter(ox+19,10,43,best,true);
    return;
  }
  static const byte crown[] PROGMEM={0x88,0xa8,0xf8,0x70,0xf8};
  ui::label(ox+2,2,"PASSED");
  display.drawBitmap(ox+37,2,crown,5,5,WHITE);
  ui::label(ox+46,2,"BEST");
  display.drawLine(ox+32,2,ox+32,16,WHITE);
  counter(ox+2,9,27,passed,true);
  counter(ox+35,9,27,best,true);
}

inline void road(int ox,int offset){
  // Mesa silhouettes leave a narrow opening at the highway's horizon.
  display.drawCircle(ox+48,25,5,WHITE);
  display.drawFastHLine(ox+44,27,9,WHITE);
  const byte mesa[][2]={
    {0,29},{5,29},{9,23},{16,23},{20,26},{24,26},{28,32},{32,36},
    {37,33},{40,31},{48,31},{52,28},{59,28},{63,31}
  };
  for(int i=1;i<int(sizeof(mesa)/sizeof(mesa[0]));i++){
    display.drawLine(ox+mesa[i-1][0],mesa[i-1][1],ox+mesa[i][0],mesa[i][1],WHITE);
  }
  display.drawFastHLine(ox+3,33,12,WHITE);
  display.drawFastHLine(ox+19,33,5,WHITE);
  display.drawFastHLine(ox+49,34,11,WHITE);
  display.drawFastHLine(ox,36,28,WHITE);
  display.drawFastHLine(ox+37,36,27,WHITE);

  // The lane dividers, shoulder and traffic share a vanishing point.
  for(int d:{-1,1}){
    for(int y=37;y<128;y++){
      int edge=32+d*(26*laneSpan(y)/76);
      display.drawPixel(ox+edge,y,WHITE);
    }
    for(int i=offset;i<120;i+=24){
      int y=37+i*i/160;
      int h=min(128-y,max(1,i*i/970));
      for(int j=0;j<h;j++){
        int span=laneSpan(y+j);
        display.drawPixel(ox+32+d*(9*span/76),y+j,WHITE);
        if(i>48){
          int edge=32+d*(26*span/76);
          display.drawPixel(ox+edge+d,y+j,WHITE);
        }
      }
      if(i>33 && y<119){
        int post=ox+32+d*(26*laneSpan(y)/76+2+(y-37)/25);
        int height=2+(y-37)/16;
        display.drawFastVLine(post,y-height,height,WHITE);
        if(height>3)display.drawPixel(post+d,y-height,WHITE);
      }
    }
  }
}

inline void racerLogo(int ox){
  static const byte letters[5][7] PROGMEM={
    {30,17,17,30,20,18,17},{14,17,17,31,17,17,17},{15,16,16,16,16,16,15},
    {31,16,16,30,16,16,31},{30,17,17,30,20,18,17}
  };
  display.fillRect(ox+1,43,62,56,BLACK);
  for(int k=0;k<5;k++)for(int j=0;j<7;j++)for(int i=0;i<5;i++)
    if(letters[k][j]&(16>>i))display.fillRect(ox+1+k*12+2*i+(6-j)/2,48+j*2,2,2,SSD1306_WHITE);
  display.drawLine(ox+6,66,ox+57,66,WHITE);
  ui::action(ox,73,"Start",orbit::Play);
  ui::arrow(ox+15,94,-1,0);
  ui::caption(ox,92,"STEER");
  ui::arrow(ox+48,94,1,0);
}

const byte apple[] PROGMEM={0x0c,0x18,0x6c,0xfc,0xbc,0xfc,0x68};
inline void number(int right,int y,int n,bool full=false){
  n=constrain(n,0,99999);
  if(!full && n>999){
    calcui::expression(right,y+1,String(n).c_str(),7);
    return;
  }
  do{
    calcui::stamp(right-6,y,calcui::digits[n%10],6,8);
    right-=8;
    n/=10;
  }while(n>0);
}
inline void score(int ox,arcade::Badge id,int value,int best){
  static const byte badges[4][8] PROGMEM={
    {0xfc,0xb6,0xda,0xb6,0xdc,0x80,0x80,0x80},
    {0x36,0x36,0,0xf6,0xf6,0,0xc0,0xc0},
    {0x0c,0x18,0x66,0xfe,0xbe,0xfe,0x7c,0x28},
    {0x0e,0x1c,0x38,0x7e,0x1c,0x18,0x30,0x20}
  };
  static const byte crown[]={0x10,0x92,0xba,0xfe,0x7c,0x7c,0,0x7c};
  if(id==BOLT && (value>=100000 || best>=100000)){
    ui::label(ox+2,1,"LV");
    ui::label(ox+2,8,"BEST");
    ui::countLabel(ox+61,1,value);
    ui::countLabel(ox+61,8,best);
    return;
  }
  display.drawBitmap(ox+2,2,badges[id],8,8,WHITE);
  if(value>=100000 || best>=100000){
    // Stack the counters on two baselines, clear of the preview at x=46.
    static const byte miniCrown[]={0xa8,0xf8,0x70,0,0x70};
    counter(ox+12,1,50,value,false);
    display.drawBitmap(ox,12,miniCrown,5,5,WHITE);
    counter(ox+6,10,39,best,false);
  }else{
    counter(ox+11,2,20,value,false);
    int left=counter(ox+42,2,20,best,true);
    display.drawBitmap(left-10,2,crown,8,8,WHITE);
  }
}

// Keep the score in view. Mask the action behind the controls while paused.
inline void panel(int ox,int id,int score,bool paused,const char* result="GAME OVER"){
  if(id==M_RACER)display.fillRect(ox,37,64,91,BLACK);
  else if(id!=M_SNAKE)display.fillRect(ox+2,26,60,84,BLACK);
  if(id==M_RACER)ui::caption(ox,40,"RACER");
  else if(paused){
    for(int dx:{-6,1})display.fillRoundRect(ox+32+dx,31,5,14,1,WHITE);
  }else orbit::icon(ox+26,32,id);
  ui::heading(ox,47,paused?"PAUSED":result);
  ui::caption(ox,58,"SCORE");
  char buf[12];
  int len=snprintf(buf,sizeof(buf),"%d",score);
  if(len<=4){
    int x=ox+(67-len*15)/2;
    for(int i=0;i<len;i++)calcui::stamp(x+i*15,66,calcui::large[buf[i]-'0'],12,20);
  }else calcui::readout(ox+(63+len*(len>8?5:7))/2,80,buf,true);
  ui::action(ox,90,paused?"Resume":"Retry",paused?orbit::Play:orbit::Retry);
}

inline void verdict(int x,int y,bool correct){
  static const byte icons[][8] PROGMEM={
    {0xc3,0xe7,0x7e,0x3c,0x3c,0x7e,0xe7,0xc3},
    {0x01,0x03,0x06,0x8c,0xd8,0x70,0x20,0}
  };
  display.drawBitmap(x,y,icons[correct],8,8,SSD1306_WHITE);
}

inline void equation(int ox,int cy,const String& text){
  // Measure each operator independently (compound questions may contain two).
  int len=text.length(),width=0;
  bool large=len<=5;
  for(int i=0;i<len;i++)
    width+=(text[i]>='0' && text[i]<='9')?(large?13:7):10;
  if(width>62){
    // Leave room for both side bearings on wide questions.
    large=false;
    width=0;
    for(int i=0;i<len;i++)width+=(text[i]>='0' && text[i]<='9')?7:10;
  }
  int x=ox+(65-width)/2;
  for(int i=0;i<len;i++){
    char k=text[i];
    if(k>='0' && k<='9'){
      if(large)calcui::stamp(x,cy-10,calcui::large[k-'0'],12,20);
      else{
        const byte *glyph=calcui::digits[k-'0'];
        for(int j=0;j<8;j++){
          int y=cy-6+j+(j>=2)+(j>=3)+(j>=5)+(j>=6);
          calcui::stamp(x,y,glyph+j,6,1);
          if(j==1||j==2||j==4||j==5)calcui::stamp(x,y+1,glyph+j,6,1);
        }
      }
      x+=large?13:7;
    }else{
      calcui::legend(x-2,cy-7,k=='x'?'*':k==':'?'/':k);
      x+=10;
    }
  }
}
}

void savePreferences() {
  if (!haveStorage){ notifyUser("No storage");return; }
  // Notes end before byte 260. Keep the original score, note and magic offsets.
  byte flags = 0xA0 | (motion ? 1 : 0) | (lowLight ? 2 : 0) | (autoDim ? 4 : 0);
  byte style=0x40 | theme | (digital?2:0) | (mouseSpeed<<2);
  byte before[3], after[]={flags,style,byte(0xB0|layout)};
  EEPROM.get(320,before);
  if(!memcmp(before,after,sizeof(after)))return;
  EEPROM.put(320,after);
  if(!EEPROM.commit()){
    // A later save in another app must not also commit this failed change.
    EEPROM.put(320,before);
    notifyUser("Save error");
  }
}

void loadPreferences() {
  byte flags = EEPROM.read(320);
  if ((flags & 0xF8) != 0xA0) return;
  motion = flags & 1;
  lowLight = flags & 2;
  autoDim = flags & 4;
  byte saved=EEPROM.read(322);
  layout=(saved>=0xB0 && saved<=0xB2)?saved-0xB0:2;
  byte style=EEPROM.read(321);
  if((style&0xf0)==0x40 && (style&12)!=12){
    theme=style&1; digital=style&2; mouseSpeed=(style>>2)&3;
  }
}
const char* const APP_NAMES[NUM_APPS] = {"TIME", "CALC", "RACER", "WI-FI", "TETRIS", "SNAKE", "MOUSE", "ADXL", "DOOM", "NOTES", "MATH"};

// ─── ГЛОБАЛЬНЫЕ ПЕРЕМЕННЫЕ ПРИЛОЖЕНИЙ ────────────────────────────────────────
constexpr int NOTE_OFFSET=30;
static_assert(NOTE_OFFSET+sizeof(Note)*MAX_NOTES<=320,"Notes overlap settings");
Note notes[MAX_NOTES];
bool noteSaveError=false;
Note draft;
NoteState nSt = N_LIST;
int8_t nSel = 0, nActSel = 0;
char nKbdBuf[32] = "";
int8_t nKbdX = 0, nKbdY = 0;

const char N_KBD_LAYOUT[8][5] = {
  {'a','b','c','d','e'}, {'f','g','h','i','j'}, {'k','l','m','n','o'}, {'p','q','r','s','t'},
  {'u','v','w','x','y'}, {'z','0','1','2','3'}, {'4','5','6','7','8'}, {'9','_','<','V','X'}
};

MathState mgSt = MG_PLAY;
String mgOpStr = "";
int mgAns, mgOpts[4];
int8_t mgSel = 0;
int mgLevel = 1,attempts=0,correct=0;
uint32_t mgStartTime = 0;
bool mathTimedOut=false;

// --- НАСТРОЙКИ ADXL BALLS ---
#define ADXL345_ADDR 0x53
#define SWAP_X_Y     false
#define INVERT_X     true
#define INVERT_Y     true

const float ACCEL_SCALE_X = 0.0030f;
const float ACCEL_SCALE_Y = 0.0045f;
const float BASE_RESTITUTION = 0.70f;
const float FRICTION = 0.985f;

AdxlState adxlSt = ADXL_MENU;
uint32_t lastAdxlTick=0,levelZeroAt=0;
bool levelChord=false,levelZeroed=false;
const int ballFloor=114;
int8_t adxlSel = 0;
float shakeEnergy = 0.0f;
int16_t prev_raw_x = 0, prev_raw_y = 0;
const int NUM_BALLS = 5;
Ball balls[NUM_BALLS] = {
  { 14.0, 24.0, 0.0, 0.0, 4.0, 16.0 }, { 37.0, 47.0, 0.0, 0.0, 5.0, 25.0 },
  { 49.0, 87.0, 0.0, 0.0, 6.0, 36.0 }, { 16.0, 76.0, 0.0, 0.0, 7.0, 49.0 },
  { 29.0, 105.0, 0.0, 0.0, 5.0, 25.0 }
};

// Keep unused record slots at 8 and 324 intact for previous firmware.
int hiRacer=0, hiTetris=0, hiSnake=0, hiDoom=0, hiMath=0;

void loadScoresAndNotes() {
  byte magic = 0;
  EEPROM.get(500, magic);
  if (magic != 0x47) {
    hiRacer=0; hiTetris=0; hiSnake=0; hiDoom=0; hiMath=0;
    EEPROM.put(0, hiRacer); EEPROM.put(4, hiTetris);
    EEPROM.put(12, hiSnake); EEPROM.put(16, hiDoom); EEPROM.put(20, hiMath);
    memset(notes, 0, sizeof(notes));
    EEPROM.put(NOTE_OFFSET,notes);
    magic = 0x47; EEPROM.put(500, magic);
    if(!EEPROM.commit()){haveStorage=false;notifyUser("No storage");}
  } else {
    EEPROM.get(0, hiRacer); EEPROM.get(4, hiTetris);
    EEPROM.get(12, hiSnake); EEPROM.get(16, hiDoom); EEPROM.get(20, hiMath);
    // Erased or damaged slots must never be used as negative digit indices.
    for(int *value:{&hiRacer,&hiTetris,&hiSnake,&hiDoom,&hiMath})
      if(*value<0)*value=0;
    int count = 0;
    for (int i = 0; i < MAX_NOTES; ++i) {
      Note entry{};
      EEPROM.get(NOTE_OFFSET + i * sizeof(Note), entry);
      // Check raw flags before interpreting possibly damaged EEPROM data as bool.
      if (EEPROM.read(NOTE_OFFSET + i * sizeof(Note) + offsetof(Note, inUse)) != 1) continue;
      entry.isTicked = EEPROM.read(NOTE_OFFSET + i * sizeof(Note) + offsetof(Note, isTicked)) == 1;
      entry.title[sizeof(entry.title)-1] = 0;
      entry.text[sizeof(entry.text)-1] = 0;
      notes[count++] = entry;
    }
    while (count < MAX_NOTES) notes[count++] = Note{};
  }
}

void saveScore(int addr, int &hi, int score) {
  if(score<=hi)return;
  hi=score;
  if(!haveStorage){notifyUser("No storage");return;}
  int before;
  EEPROM.get(addr,before);
  EEPROM.put(addr,hi);
  if(!EEPROM.commit()){
    EEPROM.put(addr,before);
    notifyUser("Save error");
  }
}

// A failed EEPROM.commit() leaves writes staged for the next commit, even
// one made by a different app. Roll back those exact bytes and keep the draft.
bool saveNote(const Note& entry) {
  Note next[MAX_NOTES];
  memcpy(next,notes,sizeof(next));
  if(entry.inUse)next[nSel]=entry;
  else{
    for(int i=nSel;i<MAX_NOTES-1;i++)next[i]=next[i+1];
    next[MAX_NOTES-1]=Note{};
  }
  if(haveStorage){
    byte previous[sizeof(notes)];
    EEPROM.get(NOTE_OFFSET,previous);
    EEPROM.put(NOTE_OFFSET,next);
    if(!EEPROM.commit()){
      EEPROM.put(NOTE_OFFSET,previous);
      if(toastText && !strcmp(toastText,"Saved"))toastText=nullptr;
      noteSaveError=true;
      return false;
    }
    notifyUser("Saved");
  }
  memcpy(notes,next,sizeof(notes));
  if(!entry.inUse && nSel>0)--nSel;
  nSt=N_LIST;
  return true;
}

// ─── 4. BLUETOOTH MOUSE И АКСЕЛЕРОМЕТР ───────────────────────────────────────
BLECharacteristic* input = nullptr;
std::atomic<bool> isBleConnected{false};
uint32_t lastBleTick=0;

struct MouseInput {
  bool online=false,armed=false,drag=false,click=false;
  bool calibrating=false,zeroed=false,primed=false,stop=false;
  byte ignore=0,buttons=0;
  int wheelDir=0;
  bool wheelPending=false;
  uint32_t wheelAt=0,zeroedAt=0;
};
MouseInput mouseState;

const int DEADZONE = 10;
int zeroX=0,zeroY=0,filteredX=0,filteredY=0;

const int mouseDivisors[]={4,2,1};

uint8_t hidReportMap[] = {
  0x05,0x01,0x09,0x02,0xA1,0x01,0x85,0x01,0x09,0x01,0xA1,0x00,0x05,0x09,0x19,0x01,
  0x29,0x03,0x15,0x00,0x25,0x01,0x95,0x03,0x75,0x01,0x81,0x02,0x95,0x01,0x75,0x05,
  0x81,0x03,0x05,0x01,0x09,0x30,0x09,0x31,0x09,0x38,0x15,0x81,0x25,0x7F,0x75,0x08,
  0x95,0x03,0x81,0x06,0xC0,0xC0
};

class BLECallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override { isBleConnected = true; }
  void onDisconnect(BLEServer* pServer) override { isBleConnected = false; BLEDevice::startAdvertising(); }
};
void bleInit() {
  BLEDevice::init("Trxn MOUSE");
  BLEServer* server = BLEDevice::createServer();
  // BLE keeps the callback address. Keep the HID service and handler alive
  // across disconnects without allocating unowned objects on the heap.
  static BLECallbacks callbacks;
  server->setCallbacks(&callbacks);
  static BLEHIDDevice hid(server);
  input = hid.inputReport(1);
  hid.manufacturer()->setValue("Trxn OS");
  hid.pnp(0x02, 0xe502, 0xa111, 0x0210);
  hid.hidInfo(0x00, 0x01);
  // No battery gauge is connected. Leave the HID battery value unset.
  BLESecurity security;
  security.setAuthenticationMode(ESP_LE_AUTH_BOND);
  security.setCapability(ESP_IO_CAP_NONE);
  security.setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  hid.reportMap(hidReportMap, sizeof(hidReportMap));
  hid.startServices();
  BLEAdvertising* advertising = server->getAdvertising();
  advertising->setAppearance(HID_MOUSE);
  advertising->addServiceUUID(hid.hidService()->getUUID());
  BLEDevice::startAdvertising();
}

int16_t adxlX=0, adxlY=0, adxlZ=0;
bool sensorReady=false,adxlConfigured=false;
void adxlInit() {
  Wire.beginTransmission(ADXL345_ADDR);
  Wire.write(0x31);Wire.write(0x0B); // Full resolution, +/-16 g
  adxlConfigured=Wire.endTransmission()==0;
  if(!adxlConfigured)return;
  Wire.beginTransmission(ADXL345_ADDR);
  Wire.write(0x2D);Wire.write(0x08); // Leave standby
  adxlConfigured=Wire.endTransmission()==0;
}
int16_t readAxis() {
  uint8_t lo = Wire.read();
  uint8_t hi = Wire.read();
  return (int16_t)(lo | (hi << 8));
}

void readADXL() {
  // A reconnected part powers up in standby. Restore its mode before
  // treating a successful burst read as a new measurement.
  if(!adxlConfigured)adxlInit();
  if(adxlConfigured){
    Wire.beginTransmission(ADXL345_ADDR);
    Wire.write(0x32);
    adxlConfigured=Wire.endTransmission(false)==0 &&
      Wire.requestFrom((uint8_t)ADXL345_ADDR,(size_t)6,true)==6;
  }
  if(!adxlConfigured){
    sensorReady=false;
    adxlX=adxlY=adxlZ=0;
    return;
  }
  sensorReady=true;
  adxlX = readAxis();
  adxlY = readAxis();
  adxlZ = readAxis();
}

bool btnState[5]={false}, btnJustPressed[5]={false}, btnJustReleased[5]={false};
uint32_t btnPressTime[5]={0};
bool selLongFired = false, selLongTriggeredNow = false;

// An OLED transfer can occupy the CPU for a whole tap. Latch falling
// edges until the next poll. Releases still use the debounced GPIO level.
#ifdef ARDUINO_ARCH_ESP32
static portMUX_TYPE edgeLock=portMUX_INITIALIZER_UNLOCKED;
static volatile uint32_t edges=0;
void IRAM_ATTR latchButton(void *arg){
  portENTER_CRITICAL_ISR(&edgeLock);
  edges |= 1u << uintptr_t(arg);
  portEXIT_CRITICAL_ISR(&edgeLock);
}
#endif
// Sample all five pins at the same instant, including a tap that ended during
// the previous transfer. Ignore release bounce without delaying a fresh press.
void sampleButtons(uint32_t taps,uint32_t now) {
  static uint32_t lastLow[5];
  selLongTriggeredNow = false;
  for (byte i = 0; i < 5; i++) {
    btnJustPressed[i] = false; btnJustReleased[i] = false;
    bool raw = (digitalRead(PINS[i]) == LOW) || (taps & (1u<<i));
    if(raw){
      lastLow[i]=now;
      if(!btnState[i]){
        btnState[i]=btnJustPressed[i]=true;
        btnPressTime[i]=now;
        if(i==4)selLongFired=false;
      }
    }else if(btnState[i] && now-lastLow[i]>=16){
      btnState[i]=false;
      btnJustReleased[i]=true;
    }
    // Measure up to the last low sample. Release debounce must not
    // turn a short click into a hold at the 600 ms boundary.
    if(i==4 && raw && !selLongFired && now-btnPressTime[4]>=600){
      selLongFired=selLongTriggeredNow=true;
    }
  }
}
void updateButtons() {
  uint32_t taps=0;
#ifdef ARDUINO_ARCH_ESP32
  portENTER_CRITICAL(&edgeLock);
  taps=edges;
  edges=0;
  portEXIT_CRITICAL(&edgeLock);
#endif
  sampleButtons(taps,millis());
}
bool bp(byte i) { if (i == 4) return (btnJustReleased[4] && !selLongFired); return btnJustPressed[i]; }

int hr = 12, mn = 0, sc = 0;
std::atomic<bool> wifiTimeSynced{false};
uint32_t lastSecTick = 0;

void updateClock() {
  uint32_t elapsed = (uint32_t)millis() - lastSecTick;
  uint32_t ticks = elapsed / 1000;
  if (!ticks) return;
  lastSecTick += ticks * 1000;

  if (wifiTimeSynced) {
    time_t now = time(nullptr);
    struct tm local;
    if (localtime_r(&now, &local)) {
      hr = local.tm_hour;
      mn = local.tm_min;
      sc = local.tm_sec;
      return;
    }
  }

  uint32_t seconds = (hr * 3600 + mn * 60 + sc + ticks) % 86400;
  hr = seconds / 3600;
  mn = seconds / 60 % 60;
  sc = seconds % 60;
}

float cameraX = 0, targetCameraX = 0;

// A track is retargeted from the last displayed position, even on reversal.
struct UiTrack {
  float start=0, end=0, value=0;
  uint32_t since=0;
  void reset(float x){ start=end=value=x; }
  float move(float x,uint32_t now,uint16_t duration=140){
    if(!motion){reset(x);return x;}
    if(x!=end){start=value;end=x;since=now;}
    if(value==end)return end;
    uint32_t elapsed=now-since;
    if(elapsed>=duration)return value=end;
    float left=1.f-float(elapsed)/duration;
    return value=end+(start-end)*left*left;
  }
  void follow(float &out,float goal,uint32_t now,uint16_t duration=140){
    if(out!=value)reset(out);
    out=move(goal,now,duration);
  }
};

// Animate page transitions only. Every control uses the same discrete
// selection for drawing and activation, including wrap and reversal.
void updateAnimations() {
  static UiTrack orbitShift,camera;
  uint32_t now=millis();
  orbitShift.follow(slide,0,now);
  camera.follow(cameraX,targetCameraX,now,168);
}

void printRight(const String& text, int x, int y) { int16_t x1, y1; uint16_t w, h; display.getTextBounds(text, 0, 0, &x1, &y1, &w, &h); display.setCursor(x - w, y); display.print(text); }

// ─── КАЛЬКУЛЯТОР ─────────────────────────────────────────────────────────────
const char CALC_KEYS[6][4] = {
  {'R','^','S','T'}, {'7','8','9','/'}, {'4','5','6','*'},
  {'1','2','3','-'}, {'C','0','=','+'}, {'.','<','n','f'}
};
char dv[16] = "0", op1[16] = ""; char oper = 0; bool isNew = true; byte cRow = 0, cCol = 0, cMaxRows = 5; bool cEng = false;
Calculation history[5];
int historyCount=0,historyPos=-1,resultEntry=-1;
bool unaryResult = false;
const char* calcError="Range";
char failedExpression[sizeof(Calculation::expression)]={};
void cClear() { resultEntry=-1; unaryResult = false; strcpy(dv, "0"); op1[0] = 0; oper = 0; isNew = true; cRow = 0; cCol = 0; }
void cFormat(double value) {
  isNew = true;
  if (!isfinite(value)) {
    resultEntry=-1;
    failedExpression[0]=0;
    calcError=isnan(value)?"Domain":"Range";
    strcpy(dv, "ERR");
    oper = 0;
    return;
  }
  // Reserve room for sign, decimal point and a three-digit exponent.
  if(value==0){strcpy(dv,"0");return;} // includes negative zero
  int len=snprintf(dv,sizeof(dv),"%.12g",value);
  if(len<0 || len>=int(sizeof(dv)))snprintf(dv,sizeof(dv),"%.8g",value);
}

void saveResult(Calculation& item) {
  if(!strcmp(dv,"ERR")){
    strcpy(failedExpression,item.expression);
  }else{
    strcpy(item.result,dv);
    for(int i=4;i>0;--i)history[i]=history[i-1];
    history[0]=item;
    resultEntry=0;
    historyCount=min(5,historyCount+1);
  }
}

void cCalc() {
  double a = atof(op1), b = atof(dv);
  Calculation item{};
  snprintf(item.expression,sizeof(item.expression),"%s%c%s",op1,oper,dv);
  switch (oper) {
    case '+': cFormat(a + b); break;
    case '-': cFormat(a - b); break;
    case '*': cFormat(a * b); break;
    case '/':
      cFormat(b==0?NAN:a/b);
      if(b==0)calcError="Div zero";
      break;
  }
  oper = 0;
  saveResult(item);
}

void cKey(char k) {
  if(k!='f' && k!='=')resultEntry=-1;
  if (k >= '0' && k <= '9') {
    if (isNew || !strcmp(dv, "0")) dv[0] = 0;
    else if(!strcmp(dv,"-0"))dv[1]=0;
    size_t len = strlen(dv);
    if (len < 12u+(dv[0]=='-')) { dv[len] = k; dv[len+1] = 0; }
    isNew = unaryResult = false;
  } else if (k == 'C') {
    cClear();
    cEng = unaryResult = false;
    cMaxRows = 5;
  } else if (k=='f') {
    cEng=!cEng;
    cMaxRows=cEng ? 6 : 5;
    cRow=cMaxRows-1;  // Keep OK on fx in both layouts.
  } else if (k=='.') {
    if (isNew) strcpy(dv,"0");
    if (!strchr(dv,'.') && strlen(dv)<12u+(dv[0]=='-')) strcat(dv,".");
    isNew=unaryResult=false;
  } else if (k=='<') {
    size_t n=strlen(dv);
    if (isNew || n<=1 || (n==2 && dv[0]=='-')) strcpy(dv,"0");
    else dv[n-1]=0;
    isNew=unaryResult=false;
  } else if (!strcmp(dv, "ERR")) {
    return;
  } else if (k=='n' && (!isNew || (oper && !unaryResult) || !strcmp(dv,"0"))) {
    // Keep an entry editable, including its decimal point and trailing zeros.
    // Just after an operator the sign belongs to the new operand.
    if(isNew)strcpy(dv,"0");
    size_t n=strlen(dv);
    if(*dv=='-')memmove(dv,dv+1,n);
    else {memmove(dv+1,dv,n+1);dv[0]='-';}
    isNew=unaryResult=false;
  } else if (strchr("+-*/", k)) {
    if (oper && (!isNew || unaryResult)) cCalc();
    if (!strcmp(dv, "ERR")) return;
    strcpy(op1, dv);
    oper = k;
    isNew = true;
    unaryResult = false;
  } else if (k == '=') {
    if (!cEng && !strcmp(dv, "1") && !oper && !isNew) {
      cEng = true; cMaxRows = 6; cClear();
    } else if (oper && (!isNew || unaryResult)) cCalc();
    unaryResult = false;
  } else {
    double v = atof(dv);
    Calculation item{};
    if(k=='n')cFormat(-v);
    else{
      const char* func=k=='R'?"v":k=='S'?"SIN":k=='T'?"COS":"";
      snprintf(item.expression,sizeof(item.expression),"%s%s%s",func,dv,k=='^'?"^":"");
      if(k=='R')cFormat(sqrt(v));
      if(k=='^')cFormat(v*v);
      if(k=='S')cFormat(sin(v));
      if(k=='T')cFormat(cos(v));
      saveResult(item);
    }
    unaryResult = true;
  }
}

float rX = 28; int rScore = 0; bool rGameOver = false; Car rObs[3];
uint32_t raceTick=0;
float roadOffset=0,steerRate=0;
bool startingRace=false,raceRecord=false;
byte heldArrows(){
  return btnState[0]|(btnState[1]<<1)|(btnState[2]<<2)|(btnState[3]<<3);
}
// Polls can occur between renders. Store only the newest direction per
// axis and require release of keys held through a pause or retry.
struct FrameArrows {
  byte pending=0,blocked=0;
  void reset(){pending=0;blocked=heldArrows();}
  void scan(){
    blocked&=heldArrows();
    for(byte i=0;i<4;i++)if(bp(i))pending=(pending & ~(i<2?3:12)) | (1<<i);
  }
  byte take(bool consume=true){
    byte held=heldArrows() & ~blocked;
    byte keys=pending;
    for(byte axis:{3,12})
      if(!(keys&axis) && (held&axis)!=axis)keys|=held&axis;
    if(consume)pending=0;
    return keys;
  }
};
FrameArrows raceArrows;
byte raceControls=0;
void clearSteering(){
  raceArrows.reset();
  raceControls=0;
}
void racerInit() {
  clearSteering();
  raceRecord=false;
  rX=27; rScore=0; rGameOver=false; roadOffset=0; steerRate=0;
  raceTick=millis();
  for (int i=0;i<3;++i) {
    rObs[i].y=-18-i*56;
    rObs[i].x=27+random(-1,2)*18;
  }
}

const char* wifiError="Scan error";
AppWifiState wSt = W_START_SCAN; WifiNet wNet[12]; int wCt = 0; byte wSel = 0;
const char wifiKeys[] = "1234567890abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                        " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
const byte KEY_PAGES = (sizeof(wifiKeys) - 1 + 9) / 10;
byte vkR = 0, vkC = 0, vkPage = 0;
char wPwd[64] = "";
uint32_t wTm = 0;

char wifiKey(byte row, byte col) {
  size_t index = vkPage * 10 + (row == 3 ? 9 : row * 3 + col);
  return index < sizeof(wifiKeys)-1 ? wifiKeys[index] : 0;
}

uint16_t tBrd[20]; int8_t tX = 3, tY = 0; byte tTy = 0, tRot = 0;
uint32_t tTk=0,tPausedAt=0,tShiftAt=0;
int tSc=0;
int8_t tDir=0;
byte tAwaitRelease=0;
bool tDead=false;
const uint16_t TET[7][4] = { {0x0F00, 0x2222, 0x0F00, 0x2222}, {0x44C0, 0x8E00, 0x6440, 0x0E20}, {0x4460, 0x0E80, 0xC440, 0x2E00}, {0xCC00, 0xCC00, 0xCC00, 0xCC00}, {0x06C0, 0x8C40, 0x6C00, 0x4620}, {0x0E40, 0x4C40, 0x4E00, 0x4640}, {0x0C60, 0x4C80, 0xC600, 0x2640} };
bool tCol(int8_t nx, int8_t ny, byte nrot) { uint16_t p = TET[tTy][nrot]; for(int i=0; i<4; i++) for(int j=0; j<4; j++) if((p & (1 << (15 - (i*4+j)))) != 0) { int bx = nx+j, by = ny+i; if(bx<0 || bx>=10 || by>=20) return true; if(by>=0 && ((tBrd[by] & (1<<bx)) != 0)) return true; } return false; }
// Draw each of the seven pieces once before reshuffling. The two
// texture bitplanes compact alongside the collision rows.
byte tNext=0,tBag[7],bagLeft=0;
uint16_t finish[2][20];
uint32_t tRows=0,tFlash=0;
byte nextPiece(){
  if(!bagLeft){
    for(byte i=0;i<7;i++)tBag[i]=i;
    bagLeft=7;
  }
  byte index=random(bagLeft);
  byte result=tBag[index];
  tBag[index]=tBag[--bagLeft];
  return result;
}

void tSpawn(){
  tTy=tNext;
  tNext=nextPiece();
  tX=tTy==3?4:3;
  tY=0;tRot=0;
  if(tCol(tX,tY,tRot)){
    tDead=true;saveScore(4,hiTetris,tSc);
  }
}

// Ignore direction keys held through a retry, resume or launch until released.
byte tHeld(){
  return heldArrows() & 14;
}
void tetrisInit(){
  tRows=0;tSc=0;tDead=false;bagLeft=0;
  tDir=0;tAwaitRelease=tHeld();
  memset(tBrd,0,sizeof(tBrd));
  memset(finish,0,sizeof(finish));
  tNext=nextPiece();
  tSpawn();
  tTk=millis();
}

void tMerge(){
  uint16_t p=TET[tTy][tRot];
  for(int i=0;i<4;i++)for(int j=0;j<4;j++){
    if(!(p&(0x8000>>(i*4+j))) || unsigned(tY+i)>=20 || unsigned(tX+j)>=10)continue;
    int r=tY+i;
    uint16_t mask=1u<<(tX+j);
    tBrd[r]|=mask;
    for(int k=0;k<2;k++)if(tTy&(1<<k))finish[k][r]|=mask;
  }
  tRows=0;
  int write=19;
  for(int r=19;r>=0;r--){
    if(tBrd[r]==0x3ff){
      tRows|=1u<<r;
      if(tSc<=INT32_MAX-10)tSc+=10;
      continue;
    }
    tBrd[write]=tBrd[r];
    for(auto &plane:finish)plane[write]=plane[r];
    --write;
  }
  while(write>=0){
    tBrd[write]=finish[0][write]=finish[1][write]=0;
    --write;
  }
  tFlash=millis();
  tSpawn();
}

SnakePt snakeTail, snk[100], snakeQueued{};
int snkLen=3, snkScore=0;
int8_t snkDX=0, snkDY=-1, snkFX=5, snkFY=5;
bool snkDead=false, snakeReady=false, snakeTurned=false, snakeMoved=false;
bool snakeNewBest=false, snakeWaitRelease=false;
uint32_t foodAt=0, snkTk=0, snakePausedAt=0;
void sSpawnFood() {
  // Leave the departing tail clear until the next movement tick.
  const int start=random(13*23);
  for(int step=0;step<13*23;step++){
    int cell=(start+step)%(13*23);
    snkFX=1+cell%13;snkFY=2+cell/13;
    int i=0;
    while(i<snkLen && (snk[i].x!=snkFX || snk[i].y!=snkFY))++i;
    if(i==snkLen && (snakeTail.x!=snkFX || snakeTail.y!=snkFY))return;
  }
}

void snakeInit(){
  static const SnakePt initial[]={{7,15},{7,16},{7,17},{6,17},{5,17},{4,17},{4,18}};
  memcpy(snk,initial,sizeof(initial));
  snkLen=sizeof(initial)/sizeof(initial[0]);
  snakeTurned=snkDead=snakeMoved=snakeNewBest=snakeWaitRelease=false;
  snakeQueued={};
  snakeReady=true;
  snkScore=0;
  snkDX=0;snkDY=-1;
  snakeTail=snk[snkLen-1];
  snkFX=7;snkFY=9;
  foodAt=snkTk=millis();
}

void notesInit() { nSt = N_LIST; nSel = 0; noteSaveError=false; }
int noteCount(){
  int count=0;
  while(count<MAX_NOTES && notes[count].inUse)++count;
  return count;
}
int noteLimit(){
  return (nSt==N_EDIT_TITLE?sizeof(draft.title):sizeof(draft.text))-1;
}
const char* noteName(const char* name){
  return name[strspn(name," ")]?name:"note";
}

// ─── MATH GAME ───────────────────────────────────────────────────────────────
void mathGenerate() {
  mgStartTime = millis(); mgSel = 0; mathTimedOut=false;
  // All operand ranges reach their caps at level 178.
  int difficulty=min(mgLevel,178);
  int type = 0;
  if (mgLevel > 3 && mgLevel <= 7) type = random(2);
  else if (mgLevel > 7) type = random(3);

  if (type == 0) {
    int maxV = min(999,10 + difficulty * 20);
    int a = random(10, maxV); int b = random(10, maxV);
    if (random(2)) { mgOpStr = String(a) + "+" + String(b); mgAns = a + b; }
    else { if (a<b) {int t=a;a=b;b=t;} mgOpStr = String(a) + "-" + String(b); mgAns = a - b; }
  } else if (type == 1) {
    if (random(2)) {
      int a = random(3, min(99,5 + difficulty)); int b = random(3, min(99,5 + difficulty));
      mgOpStr = String(a) + "x" + String(b); mgAns = a * b;
    } else {
      int b = random(3, min(99,10 + difficulty/2)); int ans = random(3, min(99,10 + difficulty/2));
      int a = b * ans; mgOpStr = String(a) + ":" + String(b); mgAns = ans;
    }
  } else {
    int b = random(2, 10); int ans1 = random(2, 10); int a = b * ans1;
    int c = random(10, 50);
    if (random(2)) { mgOpStr = String(a) + ":" + String(b) + "+" + String(c); mgAns = ans1 + c; }
    else {
      int rem = c % ans1; if (rem == 0) rem = 1;
      mgOpStr = String(a) + ":" + String(b) + "-" + String(rem); mgAns = ans1 - rem;
    }
  }

  mgOpts[0] = mgAns;
  for(int i=1; i<4; i++) {
    int w; bool unique;
    do {
      unique = true;
      int r = random(3);
      if (r == 0) w = mgAns + random(1, 4) * 10;
      else if (r == 1) w = mgAns - random(1, 4) * 10;
      else w = mgAns + random(-4, 5);

      if (w < 0) w = abs(w) + 1;
      if (w == mgAns) unique = false;
      for(int j=0; j<i; j++) if(mgOpts[j] == w) unique = false;
    } while(!unique);
    mgOpts[i] = w;
  }
  for(int i=0; i<4; i++) { int swapIdx = random(4); int temp = mgOpts[i]; mgOpts[i] = mgOpts[swapIdx]; mgOpts[swapIdx] = temp; }
}
void mathInit() { mgSt = MG_PLAY; mgLevel = 1; mathGenerate(); }

// ─── DOOM ────────────────────────────────────────────────────────────────────
#define MAP_SIZE 32
#define MAX_ENTITIES 50
#define JOGGING_SPEED 0.005
#define GUN_TARGET_POS 18
#define GUN_SHOT_POS 22
#define E_FLOOR 0
#define E_WALL 1
#define E_ENEMY 2
#define E_MEDIKIT 3
#define E_AMMO 4
#define E_FIREBALL 5
#define S_STAND 0
#define S_ALERT 1
#define S_FIRING 2
#define S_MELEE 3
#define S_HIT 4
#define S_DEAD 5

Player player;
Entity entity[MAX_ENTITIES];
uint8_t num_entities = 0;
int current_wave = 1;
bool invert_screen = false;
int flash_screen = 0;
double doom_delta = 1.0;
uint32_t doomLastFrameTime = 0;
int gun_pos = 0;
FrameArrows arenaArrows;
bool arenaAction=false;
uint32_t wave_start_time = 0;
bool enemies_spawned = false;
float zbuffer[128];
bool doomRunning = false;
uint32_t mapOpenedAt=0;

const uint8_t level_map[MAP_SIZE * MAP_SIZE] = {
  1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,1,
  1,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,1,
  1,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,1,
  1,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,1,
  1,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1
};

const static uint8_t bmp_gun_bits[] PROGMEM = { 0x00,0x00,0x20,0x00,0x00,0x00,0xd8,0x00,0x00,0x01,0xc4,0x00,0x00,0x02,0x04,0x00,0x00,0x02,0x02,0x00,0x00,0x02,0xea,0x00,0x00,0x04,0xd1,0x00,0x00,0x09,0x88,0x80, 0x00,0x19,0x00,0x00,0x00,0x0d,0xc2,0x80,0x00,0x29,0x81,0xc0,0x00,0x0b,0xa2,0x20,0x00,0x31,0x40,0x40,0x00,0x23,0x00,0xc0,0x00,0x13,0x00,0x40,0x00,0x72,0x02,0x00, 0x00,0x49,0x00,0x40,0x01,0xe0,0xa8,0x20,0x07,0xf1,0x00,0x30,0x0b,0xb9,0xe0,0xe8,0x07,0x5c,0x03,0xfc,0x07,0xef,0xff,0xee,0x07,0x75,0x7f,0xd2,0x1b,0xbb,0xff,0xb2, 0x11,0x57,0x7d,0x64,0x32,0xaf,0xff,0xe8,0x13,0x5f,0x75,0xd0,0x33,0xff,0xfb,0x98,0x17,0xd7,0xe5,0x00,0x1b,0x8f,0xb2,0x30,0x03,0x7d,0x58,0x10,0x6f,0xbf,0xec,0x20 };
const static uint8_t bmp_gun_mask[] PROGMEM = { 0x00,0x00,0x70,0x00,0x00,0x01,0xfc,0x00,0x00,0x03,0xfe,0x00,0x00,0x07,0xfe,0x00,0x00,0x07,0xff,0x00,0x00,0x07,0xff,0x00,0x00,0x0f,0xff,0x80,0x00,0x1f,0xff,0xc0, 0x00,0x3f,0xff,0x80,0x00,0x3f,0xff,0xc0,0x00,0x7f,0xff,0xe0,0x00,0x7f,0xff,0xf0,0x00,0x7f,0xff,0xe0,0x00,0x7f,0xff,0xe0,0x00,0x7f,0xff,0xe0,0x00,0xff,0xff,0xc0, 0x00,0xff,0xff,0xe0,0x03,0xff,0xff,0xf0,0x0f,0xff,0xff,0xf8,0x1f,0xff,0xff,0xfc,0x1f,0xff,0xff,0xfe,0x1f,0xff,0xff,0xff,0x1f,0xff,0xff,0xff,0x3f,0xff,0xff,0xff, 0x3f,0xff,0xff,0xfe,0x7f,0xff,0xff,0xfc,0x7f,0xff,0xff,0xf8,0x7f,0xff,0xff,0xfc,0x7f,0xff,0xff,0xf8,0x7f,0xff,0xff,0xf8,0x7f,0xff,0xff,0xf8,0xff,0xff,0xff,0xf0 };
const static uint8_t bmp_fire_bits[] PROGMEM = { 0x00,0x00,0x00,0x00,0x18,0x00,0x00,0x0c,0x00,0x02,0x77,0x00,0x01,0x67,0x00,0x01,0xe5,0x80,0x01,0xe3,0xc0,0x02,0xa2,0xc0,0x07,0x82,0xe0,0x1f,0x41,0xf9, 0x9d,0x80,0x7c,0x3e,0x00,0x5e,0x76,0x00,0x6a,0x38,0x00,0x36,0x2f,0x80,0x5c,0x36,0x00,0x7e,0x3f,0x00,0x58,0x10,0x00,0x3c,0x88,0x00,0x00,0x00,0x00,0x00 };
const static uint8_t bmp_imp_bits[] PROGMEM = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x80,0x00,0x00,0x02,0x80,0x00,0x00,0x07,0x40,0x00,0x00,0x02,0x80,0x00,0x00,0x01,0x00,0x00,0x01,0x0f,0xb3,0x00, 0x00,0xd0,0x4e,0x00,0x00,0x79,0x8c,0x00,0x00,0x1c,0x19,0x00,0x01,0x8a,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x02,0x00,0x00,0x00,0x03,0x02,0x00,0x00, 0x00,0x00,0x00,0x40,0x02,0x08,0x00,0x80,0x00,0x00,0x01,0x00,0x01,0x8e,0x30,0x00,0x00,0x04,0x10,0x00,0x00,0x0c,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x10,0x00,0x00,0x06,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x00,0x00,0x01,0x00,0x00,0x00,0x02,0x20,0x00,0x00,0x05,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x01,0x80,0x00,0x00,0x02,0x40,0x00,0x00,0x03,0xe0,0x00,0x00,0x04,0x00,0x00,0x00,0x01,0xa1,0x80,0x01,0x80,0x13,0x00,0x00,0xf3,0x8a,0x00, 0x00,0x09,0x94,0x00,0x00,0x88,0x38,0x80,0x00,0x00,0x00,0x00,0x00,0x02,0x23,0x00,0x00,0x00,0x00,0x40,0x01,0x80,0x00,0x80,0x00,0x00,0x01,0x00,0x00,0xe2,0x80,0x00, 0x00,0x00,0x00,0x00,0x00,0x0c,0x20,0x00,0x00,0x04,0x30,0x00,0x00,0x02,0x20,0x00,0x00,0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x02,0x20,0x00, 0x00,0x06,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xa0,0x00,0x00,0x00,0x48,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x00,0x00,0x0a,0x00,0x00,0x00,0x1f,0x00,0x00,0x02,0x2a,0x80,0x00,0x01,0x05,0x00,0x00,0x01,0xae,0x20, 0x00,0x01,0x24,0x40,0x00,0x02,0xac,0x80,0x00,0x02,0x86,0x00,0x00,0x03,0x20,0x20,0x00,0x04,0x30,0x40,0x00,0x0c,0x00,0x00,0x00,0x00,0x00,0x40,0x00,0x00,0x20,0x20, 0x00,0x00,0x00,0x00,0x00,0x00,0x08,0x20,0x00,0x01,0x00,0x00,0x00,0x02,0x1a,0x00,0x00,0x00,0x1c,0x00,0x00,0x00,0x38,0x00,0x00,0x04,0x00,0x00,0x00,0x02,0x98,0x00, 0x00,0x00,0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x36,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x00,0x00,0x0a,0x00, 0x00,0x00,0x08,0x40,0x00,0x00,0x00,0x80,0x00,0x01,0xd6,0x80,0x00,0x02,0xbf,0x80,0x00,0x06,0x61,0xa0,0x00,0x0c,0xe8,0x80,0x00,0x0c,0x10,0x00,0x00,0x1a,0x22,0x00, 0x00,0x12,0x40,0x00,0x00,0x06,0x0c,0x00,0x00,0x04,0x0d,0x00,0x00,0x3a,0x03,0x00,0x00,0x10,0x02,0x00,0x00,0x60,0x0a,0x00,0x00,0x50,0x04,0x00,0x00,0x20,0x03,0x00, 0x00,0x00,0x04,0x00,0x00,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
const static uint8_t bmp_imp_mask[] PROGMEM = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0xc0,0x00,0x00,0x03,0xc0,0x00,0x00,0x07,0xe0,0x00,0x00,0x07,0xe0,0x00,0x00,0x03,0xe0,0x00,0x01,0x07,0xf1,0x80, 0x00,0xdf,0xfe,0x00,0x00,0x3f,0xfe,0x00,0x00,0x7f,0xff,0x00,0x01,0xff,0xff,0x80,0x00,0xff,0xff,0x80,0x01,0xff,0xff,0x80,0x03,0xcf,0xf1,0xc0,0x01,0xc7,0xf1,0xc0, 0x01,0x87,0xf1,0xc0,0x03,0x0f,0xf9,0x80,0x03,0x0f,0xfb,0x80,0x01,0x8f,0xff,0x80,0x03,0x9f,0x79,0x00,0x00,0x1f,0x7c,0x00,0x00,0x0f,0x78,0x00,0x00,0x0f,0x78,0x00, 0x00,0x07,0x30,0x00,0x00,0x07,0x38,0x00,0x00,0x07,0x30,0x00,0x00,0x07,0x30,0x00,0x00,0x03,0x78,0x00,0x00,0x07,0x30,0x00,0x00,0x0f,0x80,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x03,0xc0,0x00,0x00,0x07,0xc0,0x00,0x00,0x07,0xe0,0x00,0x00,0x07,0xc0,0x00,0x01,0x07,0xe1,0x00,0x00,0x8f,0xfa,0x00,0x00,0xff,0xfe,0x00, 0x00,0x3f,0xfe,0x00,0x01,0x7f,0xff,0x80,0x00,0xff,0xff,0x00,0x01,0xff,0xff,0x80,0x03,0xcf,0xfb,0xc0,0x03,0x87,0xf1,0xc0,0x03,0xcf,0xf3,0xc0,0x01,0xcf,0xf1,0x80, 0x00,0xcf,0xf1,0x00,0x00,0x0f,0xfb,0x80,0x00,0x1e,0x78,0x00,0x00,0x0e,0x78,0x00,0x00,0x1e,0x78,0x00,0x00,0x0f,0x70,0x00,0x00,0x0f,0x78,0x00,0x00,0x07,0x70,0x00, 0x00,0x07,0x70,0x00,0x00,0x07,0x38,0x00,0x00,0x03,0x30,0x00,0x00,0x03,0x20,0x00,0x00,0x07,0x30,0x00,0x00,0x05,0x70,0x00,0x00,0x00,0x78,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x0e,0x00,0x00,0x00,0x1f,0x00,0x00,0x00,0x1f,0x00,0x00,0x03,0x3f,0x80,0x00,0x01,0x3f,0x00,0x00,0x01,0xff,0x30,0x00,0x03,0xff,0xc0, 0x00,0x03,0xff,0xc0,0x00,0x03,0xff,0x80,0x00,0x07,0xff,0xe0,0x00,0x07,0xff,0xc0,0x00,0x05,0xff,0xe0,0x00,0x00,0xfc,0xe0,0x00,0x01,0xfc,0xe0,0x00,0x01,0xfc,0x70, 0x00,0x03,0xfc,0x38,0x00,0x03,0xfe,0x70,0x00,0x07,0xfc,0x00,0x00,0x07,0x9e,0x00,0x00,0x0f,0xbc,0x00,0x00,0x0f,0x3e,0x00,0x00,0x07,0x9c,0x00,0x00,0x03,0x9c,0x00, 0x00,0x03,0xb8,0x00,0x00,0x03,0x98,0x00,0x00,0x01,0x98,0x00,0x00,0x02,0x1c,0x00,0x00,0x00,0x36,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x00,0x00,0x00,0x38,0x00,0x00,0x00,0x1f,0x00,0x00,0x00,0x1f,0x40,0x00,0x00,0x3e,0x80, 0x00,0x01,0xff,0x80,0x00,0x03,0xff,0x80,0x00,0x07,0xff,0xe0,0x00,0x0e,0xff,0xc0,0x00,0x0c,0xff,0x80,0x00,0x1f,0xfe,0x00,0x00,0x13,0xfc,0x00,0x00,0x07,0xfe,0x00, 0x00,0x1f,0xff,0x00,0x00,0x3f,0x9f,0x00,0x00,0x3e,0x0f,0x00,0x00,0x7c,0x0f,0x00,0x00,0x78,0x0f,0x00,0x00,0x78,0x07,0x80,0x00,0x78,0x07,0x40,0x00,0x38,0x07,0x80, 0x00,0x30,0x07,0x00,0x00,0x30,0x01,0x00,0x01,0xf0,0x00,0x00,0x01,0xb0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
const static uint8_t bmp_fireball_bits[] PROGMEM = { 0x00,0x00,0x01,0x40,0x0a,0xb0,0x0e,0xd0,0x00,0x68,0x53,0xb4,0x0f,0x48,0x27,0x78,0x17,0xa8,0x27,0xf0,0x21,0xd6,0x02,0xf8,0x20,0x48,0x06,0x20,0x01,0x00,0x00,0x00 };
const static uint8_t bmp_fireball_mask[] PROGMEM = { 0x1f,0x40,0x0f,0xf0,0x3f,0xf8,0x1f,0xfc,0x7f,0xfd,0x7f,0xfc,0x7f,0xfd,0xff,0xfe,0xff,0xff,0xff,0xff,0xff,0xfe,0xff,0xfe,0x3f,0xfe,0x17,0xf8,0x07,0xf4,0x01,0xe0 };
const static uint8_t bmp_items_bits[] PROGMEM = {
  0x00,0x00,0x07,0xe0,0x0c,0x30,0x0c,0x30,0x3f,0xfc,0x60,0x06,0xc1,0x83,0xc1,0x83,
  0xc7,0xe3,0xc7,0xe3,0xc1,0x83,0xc1,0x83,0x60,0x06,0x3f,0xfc,0x1c,0x38,0x00,0x00,
  0x00,0x00,0x0f,0xf0,0x18,0x18,0x1f,0xf8,0x10,0x08,0x36,0xcc,0x36,0xcc,0x36,0xcc,
  0x36,0xcc,0x36,0xcc,0x36,0xcc,0x10,0x08,0x1f,0xf8,0x18,0x18,0x0f,0xf0,0x00,0x00
};
const static uint8_t bmp_items_mask[] PROGMEM = {
  0x00,0x00,0x07,0xe0,0x0f,0xf0,0x0f,0xf0,0x3f,0xfc,0x7f,0xfe,0xff,0xff,0xff,0xff,
  0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x7f,0xfe,0x3f,0xfc,0x1f,0xf8,0x00,0x00,
  0x00,0x00,0x0f,0xf0,0x1f,0xf8,0x1f,0xf8,0x1f,0xf8,0x3f,0xfc,0x3f,0xfc,0x3f,0xfc,
  0x3f,0xfc,0x3f,0xfc,0x3f,0xfc,0x1f,0xf8,0x1f,0xf8,0x1f,0xf8,0x0f,0xf0,0x00,0x00
};

// ----- Arena -----
// Both districts share pickups, waves and player state.
namespace arena {
bool foundry=true, choosing=false;
const uint32_t structures[32] PROGMEM={
  0,0,0,0,0,0x00018000,0x00018000,0x00018000,
  0,0x00600600,0x00600600,0,0,
  0x00181800,0x00181800,0,0,0x00181800,0x00181800,
  0,0,0x00600600,0x00600600,0,0x00018000,0x00018000,0x00018000,0,0,0,0,0
};
inline double spriteScale(double depth){
  return min(2.0,depth*0.65);
}
inline bool solid(int x,int y){
  return foundry && unsigned(y)<32 && unsigned(x)<32 && (structures[y]&(1u<<x));
}

// Fourteen scanlines of original skyline art per district.
const uint32_t landmarks[2][14] PROGMEM={
  {0x00400000u, 0x00e00000u, 0x00a00000u, 0x07ff0000u, 0x08a18000u, 0x1fffc000u, 0x00a20000u, 0x00c20018u, 0x00a200d8u, 0x00c700d8u, 0x00a001fcu, 0x1fe03f04u, 0x11602154u, 0xf5ffed07u},
  {0x00080000u, 0x00080000u, 0x001c0000u, 0x00630000u, 0x00848000u, 0x01084000u, 0x02102000u, 0x07fff000u, 0x0240a040u, 0x024ca0e0u, 0x1fc0e318u, 0x107ff7fcu, 0xf3209d17u, 0x90268451u}
};

inline void sky(int heading,int horizon){
  int moon=((98+heading/2+16)&127)-16;
  display.fillCircle(moon,horizon-20,6,WHITE);
  display.fillCircle(moon-3,horizon-22,5,BLACK);
  for(int n=0;n<6;n++){
    int x=(n*43+heading/3)&127;
    if(abs(x-moon)>7)display.drawPixel(x,2+(n*7)%10,WHITE);
  }
  for(int x=0;x<128;++x){
    int u=(x-heading)&255, district=u&127;
    int top=horizon-3-((u/8*13 ^ (u/16))%5);
    int column=u&7;
    for(int y=horizon-14;y<horizon;y++){
      bool ink;
      if(district<32){
        ink=(landmarks[foundry?0:1][y-(horizon-14)]&(0x80000000u>>district))!=0;
      }else{
        ink=y==top || (y>top && column==0) ||
            (y>top+1 && (column==3 || column==5) && (y&3)==0);
      }
      byte &cell=display_buf[x+128*(y>>3)];
      byte bit=1u<<(y&7);
      if(ink)cell|=bit;
      else if(y>=top)cell&=~bit;
    }
  }
}

inline void title(){
  display.clearDisplay();
  sky(foundry?7:13,32);
  display.fillRoundRect(37,1,54,16,3,BLACK);
  ui::heading(32,5,"ARENA");
  display.drawLine(45,15,82,15,WHITE);
  display.drawLine(0,32,127,32,WHITE);
  ui::heading(0,37,"CLASSIC");
  ui::heading(64,37,"FOUNDRY");
  ui::focus(4+(foundry?64:0),34,56,13);
  // The chosen district is the only inverted control. OK launches it.
  ui::caption(0,55,"MAP");
  ui::arrow(13,57,-1,0);
  ui::arrow(49,57,1,0);
  display.drawRoundRect(68,50,58,13,2,WHITE);
  ui::center(64,53,"OK Start");
}

// Perspective-correct floor. One division per row, then only integer
// additions across each scan line. World coordinates use 12 fraction bits.
inline void floorTiles(float px,float py,float dx,float dy,float cx,float cy,float bob){
  for(int y=32;y<56;y++){
    float s=(28.f+bob)*4096.f/(y-28);
    int u=int(px*4096+(dx-cx)*s),v=int(py*4096+(dy-cy)*s);
    int du=int(cx*s/64),dv=int(cy*s/64);
    int edgeX=max(85,abs(du)),edgeY=max(85,abs(dv));
    byte* row=display_buf+128*(y>>3);
    byte bit=1u<<(y&7);
    for(int x=0;x<128;x++,u+=du,v+=dv){
      // Offset the joints from the spawn point and sample both axes
      // at a width of approximately one pixel on each scan line.
      int a=(u+2048)&4095,b=(v+2048)&4095;
      bool joint=(a<edgeX && (b&1024)) || (b<edgeY && (a&1024));
      if(joint)row[x]|=bit;
    }
  }
}

const uint16_t panels[3][16] PROGMEM={
  {0xffff,0x8001,0x8001,0x9ff9,0x8001,0x9ff9,0x8001,0x9ff9,
   0x8001,0x9ff9,0x8001,0x8001,0x87e1,0x8001,0xaaaa,0xffff},
  {0xffff,0x8001,0x8001,0xbdbd,0xa5a5,0xa5a5,0xa5a5,0xa5a5,
   0xa5a5,0xbdbd,0x8001,0x8001,0xffff,0x9999,0x3333,0xffff},
  {0xffff,0,0x3ffc,0x2004,0x2004,0x27e4,0x2424,0x2424,
   0x2424,0x2424,0x2424,0x27e4,0x2004,0x3ffc,0,0xffff}
};
inline void wall(int x,float distance,float impact,int side,int material,float bob){
  int u=int((impact-floorf(impact))*16)&15;
  int height=int(56.f/distance);
  int start=28-height/2+int(bob/distance);
  int end=start+height;
  int advance=4096/max(1,height);
  int t=max(0,-start)*advance;
  // Accumulate a vertical byte at a time, retaining visible sky and floor.
  const uint16_t *texture=panels[material];
  const uint16_t column=0x8000u>>u;
  int y=max(0,start),limit=min(56,end);
  while(y<limit){
    byte &cell=display_buf[x+128*(y>>3)];
    byte bits=cell;
    int stop=min(limit,(y|7)+1);
    for(;y<stop;y++,t+=advance){
      bool rim=y==start || y==end-1;
      bool ink=height<9 ? (side && ((x+y)&1)) : (texture[t>>8]&column)!=0;
      if(side && height>=9 && ((x+y)&1))ink=false;
      if(ink||rim)bits|=1u<<(y&7);
      else bits&=~(1u<<(y&7));
    }
    cell=bits;
  }
}

inline void waveLabel(int ox,int y,bool title=false){
  char name[16];
  bool compact=current_wave>99999;
  snprintf(name,sizeof(name),"%s %d",title || compact?"WAVE":"Wave",current_wave);
  if(compact)ui::caption(ox,y+1,name);
  else if(title)ui::heading(ox,y,name);
  else ui::center(ox,y,name);
}

inline void hud(int health,int ammo,int wave){
  display.fillRect(0,53,128,11,BLACK);
  display.drawLine(1,53,126,53,WHITE);
  static const byte heart[]={0x6c,0xfe,0xfe,0xfe,0x7c,0x38,0x10};
  display.drawBitmap(3,56,heart,7,7,WHITE);
  bool wide=wave>=10000000 || ammo>=10000000;
  arcade::counter(12,55,wide?20:24,constrain(health,0,100),true);
  int divider=wide?34:40,second=wide?81:84;
  display.drawFastVLine(divider,56,7,WHITE);
  display.drawFastVLine(second,56,7,WHITE);
  if(wide){
    ui::label(36,57,"A");arcade::counter(40,55,39,ammo,true);
    ui::label(83,57,"W");arcade::counter(87,55,39,wave,true);
  }else{
    ui::label(44,57,ammo<100?"AMMO":"AM");
    arcade::counter(ammo<100?62:53,55,ammo<100?19:28,ammo,true);
    ui::label(88,57,wave<100?"WAVE":"W");
    arcade::counter(wave<100?106:94,55,wave<100?19:31,wave,true);
  }
}
}

uint8_t getBlockAt(int x,int y){
  if(x<0 || x>=MAP_SIZE || y<0 || y>=MAP_SIZE)return E_WALL;
  return arena::solid(x,y)?E_WALL:level_map[y*MAP_SIZE+x];
}
double get_dist(double x1, double y1, double x2, double y2) { return sqrt((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2)) * 20.0; }

void doomPixel(int x, int y, bool color) {
  if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
  if (color) display_buf[x + (y / 8)*128] |= (1 << (y & 7));
  else       display_buf[x + (y / 8)*128] &= ~(1 << (y & 7));
}

void doomSprite(int x, int y, const uint8_t bitmap[], const uint8_t mask[], int w, int h, int sprite, double distance) {
  // Clip each sprite column independently against the wall at that pixel.
  if(distance<=0.1)return;
  // Sample texel centres and give distant animated sprites a legible silhouette.
  double scale=w==32?arena::spriteScale(distance):distance;
  int tw=int(w/scale),th=int(h/scale);
  int stride=w/8,step=int(scale*4096);
  int startX=max(0,-x),startY=max(0,-y);
  int right=min(tw,128-x),bottom=min(th,56-y);
  // Preserve the silhouette when several source texels collapse onto
  // a screen pixel. Extract the rim from the original animation mask.
  auto opaque=[&](int u,int v){
    if(u<0 || v<0 || u>=tw || v>=th)return false;
    int a=(u*step+step/2)>>12,b=(v*step+step/2)>>12;
    return bool(pgm_read_byte(mask+(sprite*h+b)*stride+a/8)&(128>>(a&7)));
  };
  for(int tx=startX;tx<right;tx++){
    if(distance>zbuffer[x+tx])continue;
    int sx=(tx*step+step/2)>>12;
    int column=sprite*stride*h+sx/8;
    byte bit=128>>(sx&7);
    int sample=startY*step+step/2;
    for(int ty=startY;ty<bottom;ty++,sample+=step){
      int offset=column+(sample>>12)*stride;
      if(!(pgm_read_byte(mask+offset)&bit))continue;
      bool ink=pgm_read_byte(bitmap+offset)&bit;
      if(!ink && w==32){
        ink=!opaque(tx-1,ty) || !opaque(tx,ty-1) || !opaque(tx+1,ty) || !opaque(tx,ty+1);
      }
      doomPixel(x+tx,y+ty,ink);
    }
  }
}

void spawnEntity(uint8_t type, double x, double y) {
  if (num_entities >= MAX_ENTITIES) return;
  entity[num_entities]=Entity{};
  entity[num_entities].uid = (((int)y << 6) | (int)x) << 4 | type;
  entity[num_entities].type = type; entity[num_entities].x = x; entity[num_entities].y = y;
  entity[num_entities].state = S_STAND; entity[num_entities].health = (type == E_ENEMY) ? 100 : 0;
  entity[num_entities].timer = 0; num_entities++;
}

void spawnFireball(double x, double y) {
  if (num_entities >= MAX_ENTITIES) return;
  entity[num_entities]=Entity{};
  entity[num_entities].uid = (((int)y << 6) | (int)x) << 4 | E_FIREBALL;
  entity[num_entities].type = E_FIREBALL; entity[num_entities].x = x; entity[num_entities].y = y;
  entity[num_entities].state = S_STAND;
  double angle = atan2(player.y - y, player.x - x) * 180.0 / PI;
  if (angle < 0) angle += 360.0;
  entity[num_entities].health = (int)angle; num_entities++;
}

void removeEntity(int index) { for (int i = index; i < num_entities - 1; i++) entity[i] = entity[i + 1]; num_entities--; }

// Bounded fallback also covers deterministic or failed random sources.
bool arenaSpawnPoint(int &rx,int &ry,bool distant){
  const int span=MAP_SIZE-2;
  for(int n=0;n<16+span*span;n++){
    rx=n<16?random(1,MAP_SIZE-1):1+(n-16)%span;
    ry=n<16?random(1,MAP_SIZE-1):1+(n-16)/span;
    // The first visitor in Foundry enters from the eastern passage.
    if(n==0 && arena::foundry && distant && current_wave==1 && num_entities==6){
      rx=22;ry=15;
    }
    if(getBlockAt(rx,ry)==E_WALL)continue;
    double dx=rx+0.5-player.x,dy=ry+0.5-player.y;
    if(dx*dx+dy*dy<(distant?25.0:1.0))continue;
    bool free=true;
    for(int i=0;i<num_entities;i++)
      if(int(entity[i].x)==rx && int(entity[i].y)==ry){free=false;break;}
    if(free)return true;
  }
  return false;
}

void spawnWave(int wave) {
  num_entities = 0; player.x = MAP_SIZE / 2.0; player.y = MAP_SIZE / 2.0;
  wave_start_time = millis(); enemies_spawned = false;
  int items_to_spawn = min(3 + wave / 2, (MAX_ENTITIES - 30) / 2);
  for(int i = 0; i < items_to_spawn; i++) {
    int rx, ry;
    if(!arenaSpawnPoint(rx,ry,false))break;
    spawnEntity(E_AMMO, rx + 0.5, ry + 0.5);
    if(!arenaSpawnPoint(rx,ry,false))break;
    spawnEntity(E_MEDIKIT, rx + 0.5, ry + 0.5);
  }
}

uint16_t detectCollision(double px, double py, double rel_x, double rel_y, bool walls_only) {
  int round_x = (int)(px + rel_x); int round_y = (int)(py + rel_y);
  if (getBlockAt(round_x, round_y) == E_WALL) return 1;
  if (walls_only) return 0;
  for (int i = 0; i < num_entities; i++) {
    if (entity[i].x == px && entity[i].y == py) continue;
    if (entity[i].type != E_ENEMY || entity[i].state == S_DEAD) continue;
    double dist = get_dist(px, py, entity[i].x - rel_x, entity[i].y - rel_y);
    if (dist < 4.0 && dist < entity[i].distance) return entity[i].uid;
  }
  return 0;
}

uint16_t updatePosition(double &px, double &py, double rel_x, double rel_y, bool walls_only) {
  uint16_t collide_x = detectCollision(px, py, rel_x, 0, walls_only);
  uint16_t collide_y = detectCollision(px, py, 0, rel_y, walls_only);
  if(!collide_x)px+=rel_x;
  if(!collide_y && getBlockAt(int(px),int(py+rel_y))!=E_WALL)py+=rel_y;
  return collide_x || collide_y;
}

void translateIntoView(double px, double py, double &tx, double &ty) {
  double sprite_x = px - player.x; double sprite_y = py - player.y;
  double inv_det = 1.0 / (player.plane_x * player.dir_y - player.dir_x * player.plane_y);
  tx = inv_det * (player.dir_y * sprite_x - player.dir_x * sprite_y);
  ty = inv_det * (-player.plane_y * sprite_x + player.plane_x * sprite_y);
}

// Walk the grid between two points, with the same cell boundaries as
// the renderer. Occluded sprites cannot interact through a wall.
bool arenaVisible(double x,double y){
  float dx=x-player.x,dy=y-player.y;
  int mx=int(player.x),my=int(player.y);
  int sx=dx<0?-1:1,sy=dy<0?-1:1;
  float ax=dx==0?1e20f:fabsf(1.f/dx),ay=dy==0?1e20f:fabsf(1.f/dy);
  float nextX=(dx<0?player.x-mx:mx+1-player.x)*ax;
  float nextY=(dy<0?player.y-my:my+1-player.y)*ay;
  while(mx!=int(x) || my!=int(y)){
    if(my==int(y) || (mx!=int(x) && nextX<=nextY)){nextX+=ax;mx+=sx;}
    else{nextY+=ay;my+=sy;}
    if(getBlockAt(mx,my)==E_WALL)return false;
  }
  return true;
}

void fire() {
  for (int i = 0; i < num_entities; i++) {
    if (entity[i].type != E_ENEMY || entity[i].state == S_DEAD) continue;
    double tx, ty; translateIntoView(entity[i].x, entity[i].y, tx, ty);
    if (ty>0 && abs(tx)<ty && arenaVisible(entity[i].x,entity[i].y)) {
      int damage = max(0, (int)(15.0 - ty));
      if (damage > 0) { entity[i].health = max(0, entity[i].health - damage); entity[i].state = S_HIT; entity[i].timer = 4; }
    }
  }
}

void updateEntities() {
  if (!enemies_spawned && (millis() - wave_start_time > 3000)) {
    int enemies_to_spawn = current_wave >= 9 ? 30 : 2 + (int)pow(1.5, current_wave);
    for(int i = 0; i < enemies_to_spawn; i++) {
      int rx, ry;
      if(!arenaSpawnPoint(rx,ry,true))break;
      spawnEntity(E_ENEMY, rx + 0.5, ry + 0.5);
    }
    enemies_spawned = true;
  }
  int enemies_alive = 0;
  for (int i = 0; i < num_entities; i++) {
    entity[i].distance = get_dist(player.x, player.y, entity[i].x, entity[i].y);
    if (entity[i].timer > 0) entity[i].timer--;
    if (entity[i].type == E_ENEMY && entity[i].state != S_DEAD) enemies_alive++;
    switch (entity[i].type) {
      case E_ENEMY:
        if (entity[i].health <= 0) { if (entity[i].state != S_DEAD) { entity[i].state = S_DEAD; entity[i].timer = 6; } }
        else if (entity[i].state == S_HIT || entity[i].state == S_FIRING) { if (entity[i].timer == 0) { entity[i].state = S_ALERT; entity[i].timer = 40; } }
        else {
          if (entity[i].distance > 120.0 && entity[i].distance < 400.0) {
            if (entity[i].state != S_ALERT) { entity[i].state = S_ALERT; entity[i].timer = 20; }
            else if (entity[i].timer == 0) { spawnFireball(entity[i].x, entity[i].y); entity[i].state = S_FIRING; entity[i].timer = 6; }
            else { double dx = (player.x > entity[i].x ? 1 : -1) * 0.03 * doom_delta; double dy = (player.y > entity[i].y ? 1 : -1) * 0.03 * doom_delta; updatePosition(entity[i].x, entity[i].y, dx, dy, true); }
          } else if (entity[i].distance <= 120.0 && arenaVisible(entity[i].x,entity[i].y)) {
            if (entity[i].state != S_MELEE) { entity[i].state = S_MELEE; entity[i].timer = 10; }
            else if (entity[i].timer == 0) { player.health = max(0, player.health - min(15,2+min(7,current_wave)*2)); entity[i].timer = 14; flash_screen = 1; }
          } else entity[i].state = S_STAND;
        } break;
      case E_FIREBALL:
        if (entity[i].distance < 15.0) { player.health = max(0, player.health - min(25,5+min(7,current_wave)*3)); flash_screen = 1; removeEntity(i); i--; }
        else { double rad = entity[i].health * PI / 180.0; if (updatePosition(entity[i].x, entity[i].y, cos(rad) * 0.2, sin(rad) * 0.2, true)) { removeEntity(i); i--; } } break;
      case E_MEDIKIT:
        if (entity[i].distance < 15.0) { player.health = min(100, player.health + 50); flash_screen = 1; removeEntity(i); i--; } break;
      case E_AMMO:
        if (entity[i].distance < 15.0) { player.ammo+=min(15,INT_MAX-player.ammo); flash_screen = 1; removeEntity(i); i--; } break;
    }
  }
  if (enemies_spawned && enemies_alive == 0 && player.health > 0) { if(current_wave<INT_MAX)++current_wave; player.health = min(100, player.health + 20); spawnWave(current_wave); }
}

void doomInit() {
  arena::choosing=false; paused=false;
  arenaArrows.reset();arenaAction=false;
  player.velocity=0;gun_pos=0;
  player.dir_x = 1.0; player.dir_y = 0.0; player.plane_x = 0.0; player.plane_y = -0.66;
  player.health = 100; player.ammo = 20; current_wave = 1; invert_screen = false; flash_screen = 0;
  display.invertDisplay(false); spawnWave(current_wave); doomLastFrameTime = millis();
}

bool setupClient() {
  if (isWifiApStarted && server.client().localIP() == WiFi.softAPIP()) return true;
  server.send(403, "text/plain", "Use the setup access point");
  return false;
}

void handleRoot() {
  if (!setupClient()) return;
  server.send(200, "text/html", F(
    "<!doctype html><title>ESP32 clock</title><h2>ESP32 TIME SETUP</h2>"
    "<form method='post' action='/set'>"
    "<input type='number' name='h' min='0' max='23' required>:"
    "<input type='number' name='m' min='0' max='59' required>:"
    "<input type='number' name='s' min='0' max='59' required>"
    "<button>SET TIME</button></form>"));
}

int clockField(const String& field, int limit) {
  if (!field.length() || field.length() > 2) return -1;
  int value = 0;
  for (size_t i = 0; i < field.length(); ++i) {
    if (field[i] < '0' || field[i] > '9') return -1;
    value = 10 * value + field[i] - '0';
  }
  return value < limit ? value : -1;
}

void handleSetTime() {
  if (!setupClient()) return;
  int h = clockField(server.arg("h"), 24);
  int m = clockField(server.arg("m"), 60);
  int s = clockField(server.arg("s"), 60);
  if (h < 0 || m < 0 || s < 0) {
    server.send(400, "text/plain", "Invalid time");
    return;
  }
  wifiTimeSynced = false;
  hr = h; mn = m; sc = s;
  lastSecTick = millis();
  server.send(200, "text/plain", "Time set");
}

int signalLevel(int rssi) {
  return rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1;
}

byte clockPage=0, editPart=0;
int editHr=0, editMn=0;
uint32_t stopStart=0, stopElapsed=0;
bool stopRunning=false;
// Use the same timestamp for sampling and rebasing. Saturate at the last
// representable millisecond instead of silently turning into a fresh lap.
uint32_t stopwatchAt(uint32_t now){
  if(!stopRunning)return stopElapsed;
  uint32_t elapsed=now-stopStart;
  return elapsed>=UINT32_MAX-stopElapsed ? UINT32_MAX : stopElapsed+elapsed;
}
uint32_t stopwatchMs(){return stopwatchAt(millis());}

int minutesSet=5;
uint32_t timerAt, remainingMs=300000, lapMs=0;
bool counting=false;
uint32_t timerLeftAt(uint32_t now){
  uint32_t elapsed=counting ? now-timerAt : 0;
  return elapsed>=remainingMs ? 0 : remainingMs-elapsed;
}
uint32_t timerLeft(){return timerLeftAt(millis());}

void serviceClock(){
  uint32_t now=millis();
  if(stopRunning){
    stopElapsed=stopwatchAt(now);
    stopStart=now;
    if(stopElapsed==UINT32_MAX)stopRunning=false;
  }
  if(counting && !timerLeftAt(now)){
    lastActivity=now;
    counting=false;
    remainingMs=0;
    // The timer already shows Time up and Reset. Keep that action visible.
    if(!targetCameraX || activeApp!=M_TIME || clockPage!=3)notifyUser("Time up!");
  }
}

void launcher(int ox,int style){
  ui::text(ox+2,2,ui::digits(hr)+":"+ui::digits(mn));
  if(stopRunning||counting){
    display.drawCircle(ox+36,5,3,WHITE);
    display.drawFastVLine(ox+36,3,3,WHITE);
    display.drawPixel(ox+37,6,WHITE);
  }
  if(isBleConnected)orbit::symbol(ox+40,0,orbit::Bluetooth);
  if(WiFi.status()==WL_CONNECTED)ui::signal(ox+52,1,signalLevel(WiFi.RSSI()));
  int count=pageSize[menuPage],row=menuRow[menuPage],id=pages[menuPage][row];
  if(style==0){
    for(int i=0;i<count;i++){
      orbit::icon(ox+4,15+16*i,pages[menuPage][i]);
      ui::text(ox+21,18+16*i,APP_NAMES[pages[menuPage][i]]);
    }
    ui::focus(ox+1,13+16*row,62,16);
  }else if(style==1){
    // The icon grid needs an explicit name for the item that OK will open.
    for(int i=0;i<count;i++){
      int x=ox+4+32*(i%2),y=14+28*(i/2);
      orbit::hero(x,y,pages[menuPage][i]);
    }
    ui::focus(ox+2+32*(row%2),12+28*(row/2),28,28);
    ui::heading(ox,100,APP_NAMES[id]);
  }else{
    // At either end of the animation leave air around the status and focus.
    for(int d=-1;d<=1;d+=2){
      int item=pages[menuPage][(row+d+count)%count],y=(d<0?17:91)+int(slide/4);
      orbit::icon(ox+6,y,item);
      ui::text(ox+23,y+3,APP_NAMES[item]);
    }
    orbit::hero(ox+20,37+int(slide/3),id);
    ui::heading(ox,72,APP_NAMES[id]);
    int pad=btnState[4]?6:2;
    ui::focus(ox+pad,67,64-2*pad,17);
    ui::marker(ox+17,109,row,count,31);
  }
  ui::tab(ox,117,menuPage?"GAMES":"TOOLS");
}

void drawMenu(int ox) {
  if(info){
    ui::title(ox,"SYSTEM");
    ui::center(ox,21,"ESP32-C3");
    ui::center(ox,33,"160 MHz");
    ui::center(ox,45,"4 MB Flash");
    display.drawFastHLine(ox+14,58,36,WHITE);
#ifdef ARDUINO_ARCH_ESP32
    ui::caption(ox,65,"FREE HEAP");
    ui::center(ox,74,String(int(ESP.getFreeHeap()/1024))+" KiB");
#else
    ui::caption(ox,65,"RUNNING IN");
    ui::center(ox,74,"Simulator");
#endif
    ui::caption(ox,90,"STORAGE");
#ifdef ARDUINO_ARCH_ESP32
    ui::center(ox,99,haveStorage?"EEPROM":"RAM only");
#else
    ui::center(ox,99,"Test RAM");
#endif
    ui::back(ox);
    return;
  }
  if(settingsOpen){
    ui::title(ox,"SETTINGS");
    const char* layouts[]={"List","Grid","Orbit"};
    const char* labels[]={"Motion","Dim","Dim 60s",layouts[layout],"Paper","System"};
    bool states[]={motion,lowLight,autoDim,false,theme!=0};
    for(int i=0;i<6;i++){
      int y=21+i*16;
      ui::text(ox+4,y,labels[i]);
      if(i==3)orbit::symbol(ox+49,y-2,orbit::Retry);
      else if(i==5)orbit::symbol(ox+49,y-2,orbit::Play);
      else ui::toggle(ox+47,y-1,states[i]);
    }
    ui::focus(ox+1,17+settingRow*16,62,15);
    ui::arrow(ox+4,120,-1,0);
    ui::label(ox+10,118,"BACK");
    ui::label(ox+35,118,settingRow==5?"OK OPEN":settingRow==3?"OK NEXT":"OK SET");
    return;
  }
  launcher(ox,layout);
}

void dial(int ox,int y,int hh,int mm){
  int values[]={hh/10,hh%10,mm/10,mm%10};
  for(int i=0;i<4;i++)calcui::stamp(ox+2+i*14+(i>=2?6:0),y,calcui::large[values[i]],12,20);
  display.fillRect(ox+31,y+5,2,3,WHITE);
  display.fillRect(ox+31,y+13,2,3,WHITE);
}

// Quarter turn, 15 degrees per step in signed Q8. Reuse the same rounded
// positions on opposite sides without calling libm for every graduation.
int dialOffset(int index,int radius){
  static const int16_t quarter[]={0,66,128,181,222,247,256};
  index%=24;
  int phase=index%12;
  int delta=(quarter[min(phase,12-phase)]*radius+128)>>8;
  return index>=12?-delta:delta;
}

void clockTrack(int x,int y,int filled,int segments,int pitch){
  for(int i=0;i<segments;i++){
    display.fillRect(x+i*pitch,y+(i<filled?0:2),pitch-1,i<filled?5:1,WHITE);
  }
}

void drawChrono(int ox){
  uint32_t value=stopwatchMs();
  bool limit=value==UINT32_MAX;
  unsigned hours=value/3600000;
  char buf[16];
  if(hours){
    // Leave room for all 1193 hours and keep the dial in minutes:seconds.
    ui::label(ox+2,24,limit?"LIMIT":stopRunning?"RUNNING":"PAUSED");
    snprintf(buf,sizeof(buf),"%uh",hours);
    ui::text(ox+62-6*int(strlen(buf)),23,buf);
  }else ui::center(ox,23,stopRunning?"Running":value?"Paused":"Ready");
  dial(ox,37,value/60000%60,value/1000%60);
  clockTrack(ox+4,64,(value/100)%10,10,3);
  display.fillRect(ox+41,67,2,2,WHITE);
  ui::smallPair(ox+46,61,value/10%100);
  if(lapMs){
    unsigned lapHours=lapMs/3600000;
    if(lapHours)snprintf(buf,sizeof(buf),"LAP %uH",lapHours);
    else strcpy(buf,"LAP");
    ui::caption(ox,74,buf);
    snprintf(buf,sizeof(buf),"%02u:%02u.%02u",unsigned(lapMs/60000%60),
             unsigned(lapMs/1000%60),unsigned(lapMs/10%100));
    ui::center(ox,83,buf);
  }
  if(limit)ui::action(ox,97,"Reset",orbit::Retry);
  else{
    ui::action(ox,97,stopRunning?"Pause":value?"Resume":"Start",stopRunning?orbit::Pause:orbit::Play);
    if(stopRunning || value)ui::hint(ox,119,stopRunning?"LAP":"RESET",0,stopRunning?-1:1);
  }
}

void drawTime(int ox) {
  static const char *const titles[]={"CLOCK","CHRONO","SET","TIMER"};
  ui::clockHeader(ox,titles[clockPage],clockPage);
  if(clockPage==3){
    uint32_t ms=timerLeft(),left=(ms+999)/1000;
    uint32_t span=minutesSet*60000u;
    int filled=(ms*14u+span-1)/span;
    if(!left)ui::heading(ox,23,"TIME UP");
    else ui::center(ox,23,counting?"Running":ms<span?"Paused":"Ready");
    dial(ox,37,left/60,left%60);
    clockTrack(ox+4,64,filled,14,4);
    ui::label(ox+10,81,"PRESET");
    ui::smallPair(ox+38,79,minutesSet);
    ui::action(ox,97,!left?"Reset":counting?"Pause":ms<span?"Resume":"Start",
               !left?orbit::Retry:counting?orbit::Pause:orbit::Play);
    if(!counting){
      if(minutesSet==1 || minutesSet==99)ui::hint(ox,119,"MINUTES",0,minutesSet==1?-1:1);
      else{
        ui::arrow(ox+11,121,0,-1);
        ui::arrow(ox+20,121,0,1);
        ui::label(ox+28,119,"MINUTES");
      }
    }
    return;
  }
  if(clockPage==1){drawChrono(ox);return;}
  if(clockPage==2){
    int x=editPart?34:0;
    ui::center(ox,23,editPart?"Minutes":"Hours");
    ui::arrow(ox+x+14,41,0,-1);
    dial(ox,52,editHr,editMn);
    ui::focus(ox+x+1,48,28,28);
    ui::arrow(ox+x+14,83,0,1);
    ui::action(ox,97,editPart?"Save":"Next",editPart?orbit::Check:orbit::Play);
    return;
  }

  if(wifiTimeSynced)ui::label(ox+50,12,"NTP");
  static const uint16_t stopwatch[] PROGMEM={
    0x038,0x010,0x07d,0x082,0x111,0x111,0x119,0x101,0x101,0x082,0x07c
  };
  ui::arrow(ox+7,120,0,-1);
  ui::label(ox+14,118,"FACE");
  ui::label(ox+38,118,"OK");
  ui::focus(ox+36,116,11,9);
  calcui::stamp(ox+51,114,stopwatch,9,11);
  if(digital){
    orbit::pair(ox,21,hr);
    orbit::pair(ox,60,mn);
    clockTrack(ox+3,103,(sc+4)/5,12,3);
    ui::smallPair(ox+43,101,sc);
    display.drawLine(ox+59,101,ox+59,103,WHITE);
    display.drawLine(ox+61,101,ox+61,103,WHITE);
    return;
  }
  int cx=ox+31,cy=53;
  for(int i=0;i<24;i++){
    int x=cx+dialOffset(i,28),y=cy-dialOffset(i+6,28);
    if(i%2==0){
      int inner=i%6==0?24:26;
      display.drawLine(cx+dialOffset(i,inner),cy-dialOffset(i+6,inner),x,y,WHITE);
    }else display.drawPixel(x,y,WHITE);
  }
  float a=(hr%12+mn/60.f)*PI/6,b=(mn+sc/60.f)*PI/30,c=sc*PI/30;
  int dx=roundf(14*sinf(a)),dy=-roundf(14*cosf(a));
  for(int i=-1;i<=1;i++){
    int x=cx+(abs(dx)<abs(dy)?i:0),y=cy+(abs(dx)<abs(dy)?0:i);
    display.drawLine(x,y,x+dx,y+dy,WHITE);
  }
  display.drawLine(cx,cy,cx+roundf(21*sinf(b)),cy-roundf(21*cosf(b)),WHITE);
  display.drawCircle(cx+roundf(21*sinf(c)),cy-roundf(21*cosf(c)),1,WHITE);
  display.fillCircle(cx,cy,2,WHITE);
  dial(ox,89,hr,mn);
}

void drawCalc(int ox) {
  if(historyPos>=0){
    ui::heading(ox,2,"HISTORY");
    ui::marker(ox+12,12,historyCount-1-historyPos,historyCount,41);
    int count=min(3,historyCount);
    int first=constrain(historyPos-1,0,historyCount-count);
    int start=18+(3-count)*15;
    for(int row=0;row<count;row++){
      int index=first+count-1-row;
      int y=start+row*31;
      const Calculation &item=history[index];
      calcui::formula(ox,y+3,item.expression,true);
      if(strlen(item.result)<=7){
        display.fillRect(ox+4,y+19,6,1,WHITE);
        display.fillRect(ox+4,y+22,6,1,WHITE);
      }
      calcui::answer(ox+61,y+25,item.result);
    }
    ui::focus(ox,start+(first+count-1-historyPos)*31,64,29);
    ui::arrow(ox+5,120,-1,0);
    ui::label(ox+11,118,"BACK");
    ui::label(ox+35,118,"OK USE");
    display.drawRoundRect(ox+33,116,11,9,2,WHITE);
    return;
  }
  int top=calcui::top(cEng);
  char work[18];
  const char* line=nullptr;
  bool error=!strcmp(dv,"ERR");
  if(error)line=failedExpression;
  else if(oper){
    snprintf(work,sizeof(work),"%s%c",op1,oper);
    line=work;
  }else if(resultEntry>=0){
    line=history[resultEntry].expression;
  }
  if(!line || strlen(line)<=9)ui::text(ox+2,1,cEng?"RAD":"CALC");
  bool wrapped=line && calcui::formula(ox,3,line,false);
  if(!line && historyCount){
    if(cRow==0)ui::arrow(ox+30,4,0,-1);
    ui::label(ox+37,2,"HIST");
    calcui::stamp(ox+57,2,calcui::small[historyCount],3,5);
  }
  if(error){
    int y=cEng?(wrapped?19:13):21;
    const char* reason=!strcmp(calcError,"Div zero")?"Div by 0":
                       !strcmp(calcError,"Range")?"Overflow":
                       failedExpression[0]=='v'?"Use >= 0":calcError;
    ui::center(ox,y,reason);
    ui::focus(ox+3,y-3,58,13);
    if(!cEng)ui::caption(ox,35,"AC TO CLEAR");
  }else if(cEng && wrapped)calcui::answer(ox+62,26,dv);
  else calcui::value(ox,top-5,cEng?2:3,dv);
  for(byte r=0;r<cMaxRows;r++)for(byte c=0;c<4;c++)
    calcui::legend(ox+calcui::keyX(c),calcui::keyY(r,cEng),CALC_KEYS[r+!cEng][c]);
  bool press=btnState[4] || (motion && btnPressTime[4] && uint32_t(millis()-btnPressTime[4])<90);
  calcui::keycaps(ox,cMaxRows,calcui::keyX(cCol),calcui::keyY(cRow,cEng),press);
}

void drawRacer(int ox) {
  arcade::racerScores(ox,rScore,hiRacer);
  if(rGameOver||paused){
    arcade::road(ox,int(roadOffset));
    arcade::panel(ox,M_RACER,rScore,paused,"CRASH");
    if(paused){
      ui::arrow(ox+5,117,0,-1);
      ui::label(ox+10,115,"GAS");
      ui::arrow(ox+32,117,0,1);
      ui::label(ox+38,115,"BRAKE");
    }else if(raceRecord)ui::caption(ox,115,"NEW BEST");
    else display.drawBitmap(ox+24,110,arcade::coupe,16,15,WHITE);
    return;
  }
  arcade::road(ox,int(roadOffset));
  if(startingRace)arcade::racerLogo(ox);
  else for(const auto &car:rObs){
    if(car.y>=0)arcade::traffic(ox,car.x,car.y);
  }
  int x=ox+int(lroundf(rX))+5;
  display.fillRect(x-9,107,18,17,BLACK);
  display.drawBitmap(x-8,108,arcade::coupe,16,15,WHITE);
  if(!startingRace){
    if(raceControls&2){
      display.drawFastHLine(x-7,117,4,WHITE);
      display.drawFastHLine(x+3,117,4,WHITE);
    }
    else if(raceControls&1){
      display.drawLine(x-5,123,x-6,127,WHITE);
      display.drawLine(x+4,123,x+5,127,WHITE);
      display.drawPixel(x-4,124,WHITE);
      display.drawPixel(x+3,124,WHITE);
    }
    int direction=bool(raceControls&8)-bool(raceControls&4);
    if(direction){
      int tip=x+direction*11;
      display.drawLine(tip-direction*2,111,tip,113,WHITE);
      display.drawLine(tip,113,tip-direction*2,115,WHITE);
    }
  }
}

namespace ui {
inline void keyboard(int ox,bool password){
  int pitch=password?18:12, step=password?18:11;
  int left=ox+(password?5:3),top=password?28:37;
  int w=password?16:11,h=password?16:10;
  for(int r=0;r<(password?5:8);r++)for(int c=0;c<(password?3:5);c++){
    int x=left+c*pitch,y=top+r*step;
    int mark=-1;
    char key=0;
    if(password){
      if(r==4){
        if(c==1)mark=orbit::Cancel;
        else {arrow(x+8,y+7,c?1:-1,0);continue;}
      }else if(r==3 && c!=1)mark=c?orbit::Check:orbit::Erase;
      else key=wifiKey(r,c);
      if((r<3 || (r==3 && c==1)) && key)
        display.drawFastHLine(x+4,y+h-2,w-8,WHITE);
      if(key>='0' && key<='9'){
        calcui::stamp(x+5,y+4,calcui::digits[key-'0'],6,8);
        continue;
      }
    }else{
      key=N_KBD_LAYOUT[r][c];
      if(key=='V')mark=orbit::Check;
      if(key=='X')mark=orbit::Cancel;
      if(key=='<')mark=orbit::Erase;
      if(key=='_')key=' ';
    }
    if(mark>=0)orbit::symbol(x+(w-10)/2,y+(h-10)/2,mark);
    else if(key==' '){
      display.drawLine(x+w/2-3,y+h/2+2,x+w/2+3,y+h/2+2,WHITE);
      for(int d=-3;d<=3;d+=6)display.drawPixel(x+w/2+d,y+h/2+1,WHITE);
    }else if(key){
      display.setTextColor(WHITE);
      display.setCursor(x+(w-5)/2,y+(h-7)/2);
      display.print(key);
    }
  }
  ui::focus(left+pitch*(password?vkC:nKbdX),top+step*(password?vkR:nKbdY),w,h);
}
}

namespace wifiui {
// Russian letters in UTF-8 order, А..Я, а..я, Ё and ё. The default GFX
// font is byte-oriented. These 5x7 cuts use its six-pixel advance.
const byte cyrillic[][7] PROGMEM={
  {14,17,17,31,17,17,17},{31,16,16,30,17,17,30},{30,17,17,30,17,17,30},{31,16,16,16,16,16,16},
  {6,10,10,10,10,31,17},{31,16,16,30,16,16,31},{21,21,21,14,21,21,21},{14,17,1,6,1,17,14},
  {17,17,19,21,25,17,17},{10,4,17,19,21,25,17},{17,18,20,24,20,18,17},{7,9,9,9,9,9,17},
  {17,27,21,21,17,17,17},{17,17,17,31,17,17,17},{14,17,17,17,17,17,14},{31,17,17,17,17,17,17},
  {30,17,17,30,16,16,16},{14,17,16,16,16,17,14},{31,4,4,4,4,4,4},{17,17,17,15,1,17,14},
  {4,14,21,21,21,14,4},{17,17,10,4,10,17,17},{18,18,18,18,18,31,1},{17,17,17,15,1,1,1},
  {21,21,21,21,21,21,31},{21,21,21,21,21,31,1},{24,8,8,14,9,9,14},{17,17,17,25,21,21,25},
  {16,16,16,30,17,17,30},{14,17,1,7,1,17,14},{18,21,21,29,21,21,18},{15,17,17,15,5,9,17},
  {0,0,14,1,15,17,15},{3,12,16,30,17,17,14},{0,0,30,17,30,17,30},{0,0,31,16,16,16,16},
  {0,0,6,10,10,31,17},{0,0,14,17,31,16,14},{0,0,21,21,14,21,21},{0,0,30,1,6,1,30},
  {0,0,17,19,21,25,17},{10,4,17,19,21,25,17},{0,0,17,18,28,18,17},{0,0,7,9,9,9,17},
  {0,0,17,27,21,17,17},{0,0,17,17,31,17,17},{0,0,14,17,17,17,14},{0,0,31,17,17,17,17},
  {0,0,30,17,17,30,16},{0,0,14,17,16,17,14},{0,0,31,4,4,4,4},{0,0,17,17,15,1,14},
  {4,4,14,21,21,14,4},{0,0,17,10,4,10,17},{0,0,18,18,18,31,1},{0,0,17,17,15,1,1},
  {0,0,21,21,21,21,31},{0,0,21,21,21,31,1},{0,0,24,8,14,9,14},{0,0,17,17,25,21,25},
  {0,0,16,16,30,17,30},{0,0,14,1,7,1,14},{0,0,18,21,29,21,18},{0,0,15,17,15,9,17},
  {10,0,31,16,30,16,31},{10,0,14,17,31,16,14}
};

struct Name {
  byte glyphs[32];
  int length=0;
  explicit Name(const String &raw){
    if(!raw.length()){
      memcpy(glyphs,"Hidden",6);
      length=6;
      return;
    }
    // Never pass control bytes (especially CR/LF) to GFX Print. Decode one
    // display cell at a time without allocating or modifying the target SSID.
    for(size_t i=0;i<raw.length() && length<32;){
      byte c=raw[i++];
      byte glyph='?';
      if(c>=32 && c<127)glyph=c;
      else if(c>=0xc2 && c<=0xf4){
        int extra=c<0xe0?1:c<0xf0?2:3;
        while(extra-- && i<raw.length() && (raw[i]&0xc0)==0x80){
          byte next=raw[i++];
          if(c==0xd0 || c==0xd1){
            int cp=((c&31)<<6)|(next&63);
            if(cp>=0x410 && cp<=0x44f)glyph=128+cp-0x410;
            else if(cp==0x401 || cp==0x451)glyph=cp==0x401?192:193;
          }
        }
      }
      glyphs[length++]=glyph;
    }
  }

  void draw(int x,int y,int start,int count)const{
    for(int i=start;i<start+count;i++,x+=6){
      byte c=glyphs[i];
      if(c>=128)calcui::stamp(x,y,cyrillic[c-128],5,7);
      else if(c==' ' && (!i || i==length-1 || glyphs[i-1]==' '))display.drawPixel(x+2,y+5,WHITE);
      else{display.setCursor(x,y);display.print(char(c));}
    }
  }

  // Keep the suffix visible even with Motion off, e.g. Office…24 vs Office…50.
  void compact(int x,int y,int width)const{
    if(length<=width){draw(x,y,0,length);return;}
    int tail=width/3,head=width-tail-1;
    draw(x,y,0,head);
    for(int k=0;k<5;k+=2)display.drawPixel(x+head*6+k,y+6,WHITE);
    draw(x+(head+1)*6,y,length-tail,tail);
  }

  // Balance up to four lines in a 34 px panel, including all 32 SSID bytes.
  void full(int ox,int center)const{
    int lines=(length+9)/10,cols=(length+lines-1)/lines;
    int y=center-3-(lines-1)*9/2;
    for(int i=0;i<length;i+=cols,y+=9){
      int chars=min(cols,length-i);
      draw(ox+32-chars*3,y,i,chars);
    }
  }
};

void header(int ox,const char *detail){
  ui::text(ox+3,4,"Wi-Fi");
  ui::label(ox+62-4*strlen(detail),5,detail);
  display.drawFastHLine(ox+3,14,58,WHITE);
}

void radio(int ox,int y,int count,bool offline=false){
  static const byte wave[][19] PROGMEM={
    {9,9,9,8,8,7,7},
    {17,17,17,17,17,16,16,15,15,14,14,13,12},
    {25,25,25,25,25,24,24,24,24,23,23,22,22,21,21,20,19,18,17}
  };
  for(int ring=0;ring<count;ring++){
    int span=6+6*ring;
    for(int x=-span;x<=span;x++)
      display.drawFastVLine(ox+31+x,y-wave[ring][abs(x)],2,WHITE);
  }
  display.fillCircle(ox+31,y,3,WHITE);
  if(offline){
    display.drawLine(ox+17,y-30,ox+48,y+1,BLACK);
    display.drawLine(ox+17,y-29,ox+48,y+2,BLACK);
    display.drawLine(ox+17,y-28,ox+48,y+3,WHITE);
  }
}

void accessPoint(int ox,bool compact){
  if(!isWifiApStarted){ui::caption(ox,118,"CLOCK AP OFF");return;}
  if(compact)ui::label(ox+3,118,"AP");
  else ui::caption(ox,106,"CLOCK AP KEY");
  ui::text(ox+(compact?14:8),117,setupPassword);
}

void strength(int ox,int y,int rssi){
  char db[12];
  snprintf(db,sizeof(db),"%d DBM",rssi);
  ui::signal(ox+8,y,signalLevel(rssi));
  ui::label(ox+24,y+2,db);
}

void list(int ox){
  char pos[9];
  snprintf(pos,sizeof(pos),"%d/%d",wSel+1,wCt);
  header(ox,pos);
  int first=(wSel/3)*3,rows=min(3,wCt-first);
  for(int row=0;row<rows;row++){
    int y=19+row*17;
    const WifiNet &net=wNet[first+row];
    Name name(net.ssid);
    int width=net.locked?6:7;
    name.compact(ox+4,y+4,width);
    if(net.locked)orbit::symbol(ox+40,y+3,orbit::Lock);
    ui::signal(ox+50,y+4,signalLevel(net.rssi));
    if(first+row!=wSel)continue;
    ui::focus(ox+2,y,60,15);

    // Keep the entire selection readable before OK. The rows never scroll
    // under the cursor, and keys, signal bars and text occupy separate lanes.
    int center=(19+17*rows+104)/2;
    if(!net.ssid.length())ui::center(ox,center-10,"No SSID");
    else if(name.length<=width)ui::center(ox,center-10,net.locked?"Secured":"Open");
    else name.full(ox,center-(name.length<=20?6:0));
    if(name.length<=20)strength(ox,center+7,net.rssi);
  }
  display.drawFastHLine(ox+3,18+17*rows,58,WHITE);
  ui::arrow(ox+4,110,-1,0);
  ui::label(ox+10,108,"SCAN");
  ui::label(ox+34,108,!wNet[wSel].ssid.length()?"OK SCAN":wNet[wSel].locked?"OK KEY":"OK JOIN");
  accessPoint(ox,true);
}
}

void drawWifi(int ox) {
  display.setTextColor(WHITE);
  if(wSt==W_START_SCAN || wSt==W_SCANNING || wSt==W_CONNECTING){
    bool joining=wSt==W_CONNECTING;
    wifiui::header(ox,"");
    int count=motion?1+(millis()/240)%3:3;
    wifiui::radio(ox,joining?49:62,count);
    ui::heading(ox,joining?59:77,joining?"JOINING":"SCANNING");
    if(joining){
      wifiui::Name(wNet[wSel].ssid).full(ox,87);
      ui::meter(ox,113,uint32_t(millis()-wTm),16000);
    }
    return;
  }
  if((wSt==W_LIST && !wCt) || (wSt==W_FAILED && wSel>=wCt)){
    bool empty=wSt==W_LIST;
    wifiui::header(ox,empty?"EMPTY":"OFFLINE");
    wifiui::radio(ox,54,3,true);
    ui::center(ox,66,empty?"None found":wifiError);
    ui::action(ox,81,"Rescan",orbit::Retry);
    wifiui::accessPoint(ox,false);
    return;
  }
  if(wSt==W_LIST){wifiui::list(ox);return;}
  wifiui::Name name(wNet[wSel].ssid);
  if(wSt==W_KEYBOARD){
    name.compact(ox+32-min(10,name.length)*3,2,10);
    int len=strlen(wPwd);
    char counter[7];
    snprintf(counter,sizeof(counter),"%d/63",len);
    ui::text(ox+62-6*strlen(counter),14,counter);
    int dots=min(6,len);
    for(int i=0;i<dots;i++)display.fillCircle(ox+4+4*i,17,1,WHITE);
    if(len<63 && (!motion || (millis()/350)%2==0))display.fillRect(ox+4+4*dots,14,1,7,WHITE);
    display.drawFastHLine(ox+3,24,58,WHITE);
    ui::keyboard(ox,true);
    ui::marker(ox+16,116,vkPage,KEY_PAGES,32);
    char page[14];
    snprintf(page,sizeof(page),"PAGE %d/%d",vkPage+1,KEY_PAGES);
    const char *hint=vkR==4?(vkC==1?"OK CANCEL":vkC?"NEXT PAGE":"PREV PAGE"):
                     vkR==3 && vkC!=1?(vkC?(len?"OK CONNECT":"ENTER KEY"):"OK ERASE"):
                     len==63?"KEY FULL":wifiKey(vkR,vkC)==' '?"OK SPACE":page;
    ui::caption(ox,120,hint);
    return;
  }
  if(wSt==W_CONNECTED){
    wifiui::header(ox,"ONLINE");
    name.full(ox,36);
    wifiui::strength(ox,58,WiFi.RSSI());
    display.drawFastHLine(ox+3,69,58,WHITE);
    ui::caption(ox,74,"IP ADDRESS");
    String ip=WiFi.localIP().toString();
    if(ip.length()<=10)ui::center(ox,82,ip);
    else ui::caption(ox,83,ip.c_str());
    ui::caption(ox,95,wifiTimeSynced?"TIME OK":"TIME WAIT");
    ui::action(ox,105,"Scan",orbit::Retry);
    return;
  }
  wifiui::header(ox,"OFFLINE");
  orbit::symbol(ox+27,23,orbit::Error);
  ui::center(ox,40,wifiError);
  name.full(ox,71);
  ui::action(ox,96,"Retry",orbit::Retry);
  ui::hint(ox,120,"RESCAN",-1,0);
}

void tetrisSummary(int ox){
  // The score appears once. Leave the well and its preview for live play.
  ui::title(ox,"TETRIS");
  if(paused){
    for(int x:{8,13})display.fillRect(ox+x,22,3,9,WHITE);
    ui::heading(ox+6,23,"PAUSED");
  }else ui::heading(ox,23,"GAME OVER");
  ui::caption(ox,39,"SCORE");
  char value[11];
  int digits=snprintf(value,sizeof(value),"%d",max(0,tSc));
  if(digits<=4){
    int x=ox+(67-digits*15)/2;
    for(int i=0;i<digits;i++)calcui::stamp(x+i*15,48,calcui::large[value[i]-'0'],12,20);
  }else{
    int pitch=digits>8?5:7;
    calcui::readout(ox+(63+digits*pitch)/2,64,value,true);
  }
  ui::label(ox+3,75,"BEST");
  arcade::counter(ox+22,73,39,hiTetris,true);
  ui::label(ox+3,85,"LINES");
  arcade::counter(ox+24,83,37,tSc/10,true);
  ui::label(ox+3,95,"LEVEL");
  arcade::counter(ox+24,93,37,1+tSc/50,true);
  ui::action(ox,106,paused?"Resume":"Retry",paused?orbit::Play:orbit::Retry);
}

void drawTetris(int ox) {
  if(tDead || paused){
    tetrisSummary(ox);
    return;
  }
  arcade::score(ox,arcade::BRICKS,tSc,hiTetris);
  bool stacked=tSc>=100000 || hiTetris>=100000;
  char level[6];
  snprintf(level,sizeof(level),"LV %02d",constrain(1+tSc/50,1,99));
  ui::label(ox+2,stacked?19:13,tSc>=4950?"LV99+":level);
  // One short bar per cleared row, five rows to advance a level.
  for(int n=0;n<5;n++){
    int h=n<(tSc/10)%5?3:1;
    display.fillRect(ox+(stacked?24:2)+n*4,23-h,3,h,WHITE);
  }
  if(!stacked)ui::label(ox+26,15,"NEXT");
  uint16_t next=TET[tNext][0];
  int left=4,right=0,top=4,bottom=0;
  for(int n=0;n<16;n++)if(next&(0x8000>>n)){
    left=min(left,n%4);right=max(right,n%4);
    top=min(top,n/4);bottom=max(bottom,n/4);
  }
  for(int n=0;n<16;n++)if(next&(0x8000>>n)){
    int x=ox+52+(n%4)*4-(left+right)*2;
    int y=16+(n/4)*4-(top+bottom)*2;
    display.fillRect(x,y,3,3,WHITE);
  }

  // The ten 5x4 tiles have a 6x5 pitch and a one-pixel gutter on both sides.
  display.drawLine(ox,26,ox,125,WHITE);
  display.drawLine(ox+62,26,ox+62,125,WHITE);
  display.drawLine(ox+1,126,ox+61,126,WHITE);

  // Recessed blocks keep the stack quieter than the connected falling piece.
  static const byte tiles[][4] PROGMEM={
    {0xf8,0x88,0x88,0xf8},{0xf8,0xc8,0x88,0xf8},
    {0xf8,0x88,0x98,0xf8},{0xf8,0xa8,0x88,0xf8}
  };
  for(int r=0;r<20;r++)for(int c=0;c<10;c++){
    if(!(tBrd[r]&(1<<c)))continue;
    int style=((finish[0][r]>>c)&1)|(((finish[1][r]>>c)&1)<<1);
    display.drawBitmap(ox+2+c*6,26+r*5,tiles[style],5,4,WHITE);
  }

  int landing=tY;
  while(!tCol(tX,landing+1,tRot))++landing;
  uint16_t shape=TET[tTy][tRot];
  for(int n=0;n<16;n++){
    uint16_t cell=0x8000u>>n;
    if(!(shape&cell))continue;
    int x=ox+2+(tX+n%4)*6;
    if(landing>tY && landing+n/4>=0){
      int y=26+(landing+n/4)*5;
      for(int dx:{0,4})for(int dy:{0,3})display.drawPixel(x+dx,y+dy,WHITE);
    }
    if(tY+n/4<0)continue;
    int y=26+(tY+n/4)*5;
    display.fillRect(x,y,5,4,WHITE);
    if(n%4<3 && (shape&(cell>>1)))display.fillRect(x+5,y+1,1,2,WHITE);
    if(shape&(cell>>4))display.fillRect(x+1,y+4,3,1,WHITE);
  }

  // Draw only in the gutter, so flashes cannot be mistaken for new blocks.
  uint32_t age=uint32_t(millis())-tFlash;
  if(motion && age<210 && tRows){
    for(int r=0;r<20;r++)if(tRows&(1u<<r)){
      int radius=age*27/210;
      for(int side:{-1,1}){
        int x=ox+31+side*radius;
        display.fillRect(x-2,30+r*5,5,1,WHITE);
      }
    }
  }
}

void snakeTitle(int ox){
  // The head and tail form a single S-shaped path.
  static const byte path[][2]={{46,41},{20,41},{15,46},{15,52},{20,57},
                               {42,57},{48,63},{48,70},{43,75},{22,75},{17,80}};
  for(unsigned i=1;i<sizeof(path)/sizeof(path[0]);i++){
    int x=path[i-1][0],y=path[i-1][1];
    do{
      display.fillCircle(ox+x,y,i==10?2:3,WHITE);
      x+=(x<path[i][0])-(x>path[i][0]);
      y+=(y<path[i][1])-(y>path[i][1]);
    }while(x!=path[i][0] || y!=path[i][1]);
  }
  // A few paired scales follow the bends without filling the open spaces.
  for(int x:{22,29,36}){
    display.drawPixel(ox+x,40,BLACK);
    display.drawPixel(ox+x+1,41,BLACK);
    display.drawPixel(ox+x,58,BLACK);
    display.drawPixel(ox+x+1,57,BLACK);
    display.drawPixel(ox+x,74,BLACK);
    display.drawPixel(ox+x+1,75,BLACK);
  }
  display.fillRoundRect(ox+39,36,13,11,4,WHITE);
  for(int y:{38,43})display.fillRect(ox+46,y,2,2,BLACK);
  if(!motion || millis()%1250<420){
    display.fillRect(ox+52,41,4,1,WHITE);
    for(int y:{40,42})display.drawPixel(ox+56,y,WHITE);
  }
  int bob=motion && millis()%1200<500?1:0;
  display.drawBitmap(ox+22,63+bob,arcade::apple,6,7,WHITE);
  ui::title(ox,"SNAKE");
  char best[16];
  snprintf(best,sizeof(best),"BEST %d",max(0,hiSnake));
  ui::caption(ox,21,best);
  ui::action(ox,94,"Start",orbit::Play);
  ui::caption(ox,118,"+2 IN 5 SEC");
}

int snakePeriod(){return max(72,230-min(32,snkScore)*5);}

const byte snakeCrown[] PROGMEM={0x92,0xba,0xfe,0x7c,0x7c};
// Keep each icon next to its number. The common one to three digits
// use the full-height font, four and five digits use narrower faces.
void snakeNumber(int center,int value,bool record){
  int count=value<10?1:value<100?2:value<1000?3:value<10000?4:5;
  int pitch=count<4?7:count==4?5:4;
  int x=center-(9+count*pitch)/2;
  if(record)display.drawBitmap(x,3,snakeCrown,8,5,WHITE);
  else display.drawBitmap(x,1,arcade::apple,6,7,WHITE);
  for(int i=count-1;i>=0;i--,value/=10){
    int dx=x+9+i*pitch,digit=value%10;
    if(pitch==7)calcui::stamp(dx,1,calcui::digits[digit],6,8);
    else if(pitch==5)calcui::stamp(dx,2,calcui::condensed[digit],4,7);
    else calcui::stamp(dx,3,calcui::small[digit],3,5);
  }
}

void snakeScore(int ox,uint32_t age){
  int best=max(0,hiSnake);
  int left=ox+14,top=11,width=48;
  if(snkScore>99999 || best>99999){
    // A ten-digit result fits in each of two rows, even with Motion off.
    display.drawBitmap(ox+2,0,arcade::apple,6,7,WHITE);
    display.drawBitmap(ox+2,8,snakeCrown,8,5,WHITE);
    char digits[12];
    snprintf(digits,sizeof(digits),"%d",snkScore);
    ui::label(ox+12,1,digits);
    snprintf(digits,sizeof(digits),"%d",best);
    ui::label(ox+12,8,digits);
    left=ox+53;top=10;width=9;
    if(!snkDead)ui::label(ox+54,2,age<5000?"+2":"+1");
  }else{
    snakeNumber(ox+16,snkScore,false);
    snakeNumber(ox+48,best,true);
    display.drawFastVLine(ox+31,1,8,WHITE);
    if(!snkDead)ui::label(ox+2,10,age<5000?"+2":"+1");
  }
  if(snkDead)return;
  for(int x=0;x<width;x+=4)display.drawPixel(left+x,top+1,WHITE);
  if(age<5000)display.fillRect(left,top,width-age*width/5000,3,WHITE);
}

void snakeField(int ox){
  // Quiet boundaries keep the moving head distinct in the outer cells.
  for(int x=12;x<=53;x+=7){
    display.drawFastHLine(ox+x,15,3,WHITE);
    display.drawFastHLine(ox+x,127,3,WHITE);
  }
  for(int x:{0,61}){
    display.drawFastHLine(ox+x,15,3,WHITE);
    display.drawFastHLine(ox+x,127,3,WHITE);
  }
  for(int y=15;y<127;y+=8){
    display.drawFastVLine(ox,y,3,WHITE);
    display.drawFastVLine(ox+63,y,3,WHITE);
  }
}

void drawSnake(int ox) {
  if(snakeReady){snakeTitle(ox);return;}
  uint32_t now=paused?snakePausedAt:uint32_t(millis());
  uint32_t age=now-foodAt;
  snakeScore(ox,age);
  snakeField(ox);
  if(snkDead||paused){
    arcade::panel(ox,M_SNAKE,snkScore,paused);
    if(paused)ui::caption(ox,115,"HOLD OK TO EXIT");
    else if(snakeNewBest)ui::caption(ox,115,"NEW BEST");
    else{
      int x=snk[0].x+snkDX,y=snk[0].y+snkDY;
      ui::caption(ox,115,x<0 || x>14 || y<0 || y>26?"HIT WALL":"HIT BODY");
    }
    return;
  }
  const int fieldTop=18;
  int fx=ox+2+snkFX*4, fy=fieldTop+snkFY*4;

  // The initial head is already on its starting cell. Each subsequent
  // move settles before the following turn, also at maximum speed.
  int travel=min(84,snakePeriod()/2);
  uint32_t moved=now-snkTk;
  int offset=motion && snakeMoved && moved<uint32_t(travel) ?
    4-(4*int(moved)+travel/2)/travel : 0;
  int hx=ox+2+snk[0].x*4+offset*(snk[1].x-snk[0].x);
  int hy=fieldTop+snk[0].y*4+offset*(snk[1].y-snk[0].y);
  int px=hx,py=hy;
  bool nearFruit=abs(hx-fx)+abs(hy-fy)<=4;
  for(int i=1;i<snkLen;i++){
    int x=ox+2+snk[i].x*4,y=fieldTop+snk[i].y*4;
    if(abs(x-fx)+abs(y-fy)==4)nearFruit=true;
    int thickness=i==snkLen-1?2:3;
    display.fillRect(min(x,px),min(y,py),abs(x-px)+thickness,abs(y-py)+thickness,WHITE);
    px=x;py=y;
  }
  // Retract along the final segment only. Connecting the old tail directly
  // to the penultimate segment made a filled rectangle at every bend.
  if(offset){
    int dx=offset*(snakeTail.x-snk[snkLen-1].x);
    int dy=offset*(snakeTail.y-snk[snkLen-1].y);
    display.fillRect(px+min(0,dx),py+min(0,dy),abs(dx)+2,abs(dy)+2,WHITE);
  }
  display.fillRoundRect(hx-1,hy-1,5,5,1,WHITE);
  for(int side:{-1,1}){
    int eyeX=hx+1+snkDX+side*snkDY;
    int eyeY=hy+1+snkDY+side*snkDX;
    display.drawPixel(eyeX,eyeY,BLACK);
  }
  // Keep a dark gutter when the target is next to the body. Elsewhere
  // use a larger diamond with a centre dot during the bonus window.
  if(nearFruit){
    display.drawRect(fx-1,fy-1,5,5,BLACK);
    display.drawRect(fx,fy,3,3,WHITE);
  }else{
    static const byte diamond[] PROGMEM={0x20,0x50,0x88,0x50,0x20};
    display.drawBitmap(fx-1,fy-1,diamond,5,5,WHITE);
    if(age<5000)display.drawPixel(fx+1,fy+1,WHITE);
  }
}

void drawBLE(int ox) {
  const bool connected=isBleConnected;
  const int cx=ox+31;
  ui::heading(ox,4,"BLE MOUSE");
  const int statusX=ox+(connected?5:9);
  display.drawRoundRect(statusX,15,connected?54:46,13,6,WHITE);
  if(connected)display.fillCircle(statusX+8,21,2,WHITE);
  else display.drawCircle(statusX+8,21,2,WHITE);
  ui::label(statusX+15,19,connected?"CONNECTED":"PAIRING");

  display.drawRoundRect(cx-18,34,37,53,13,WHITE);
  const bool left=connected && (mouseState.armed || (mouseState.buttons&1));
  const bool right=connected && (mouseState.buttons&2);
  for(int side:{-1,1}){
    int x=cx+(side<0?-14:5);
    bool pressed=side<0?left:right;
    if(pressed)display.fillRoundRect(x,40,10,17,4,WHITE);
    else display.drawRoundRect(x,40,10,17,4,WHITE);
  }
  display.drawFastHLine(cx-17,60,35,WHITE);

  const bool scrollUp=connected && mouseState.wheelDir>0;
  const bool scrollDown=connected && mouseState.wheelDir<0;
  display.drawRoundRect(cx-3,39,7,17,3,WHITE);
  display.fillRoundRect(cx-1,44+3*(scrollDown-scrollUp),3,7,1,WHITE);
  if(scrollUp)ui::arrow(cx,32,0,-1);
  if(scrollDown)ui::arrow(cx,62,0,1);

  if(!connected)orbit::symbol(cx-5,67,orbit::Bluetooth);
  else if(!sensorReady)orbit::symbol(cx-5,67,orbit::Error);
  else{
    // A small cursor follows the same axes and neutral zone as the host pointer.
    static const byte pointer[] PROGMEM={0x80,0xc0,0xe0,0xf0,0xf8,0xe0,0xb0,0x30};
    int dx=abs(filteredX)<=DEADZONE?0:constrain(-filteredX/24,-10,10);
    int dy=abs(filteredY)<=DEADZONE?0:constrain(filteredY/42,-4,4);
    display.drawBitmap(cx-2+dx,69+dy,pointer,5,8,WHITE);
  }

  if(!connected){
    ui::caption(ox,92,"PAIR WITH");
    ui::center(ox,101,"Trxn MOUSE");
  }else if(mouseState.drag){
    ui::heading(ox,91,"DRAGGING");
    ui::caption(ox,102,"LET GO OF OK");
  }else if(mouseState.armed){
    ui::caption(ox,92,"LET GO TO CLICK");
    ui::arrow(ox+20,104,-1,0);
    ui::label(ox+27,102,"DRAG");
  }else{
    if(!sensorReady)ui::caption(ox,92,"NO TILT SENSOR");
    else if(mouseState.zeroed)ui::center(ox,91,"Zero set");
    else{
      ui::arrow(ox+11,94,0,-1);ui::label(ox+16,92,"+");ui::arrow(ox+23,94,0,1);
      ui::label(ox+31,92,"ZERO");
    }
    ui::label(ox+2,102,"OK CLICK");
    ui::arrow(ox+37,104,1,0);
    ui::label(ox+41,102,"RIGHT");
  }

  const char* speeds[]={"FINE","NORMAL","FAST"};
  display.drawFastHLine(ox+8,112,48,WHITE);
  ui::arrow(ox+11,119,-1,0);
  ui::label(ox+17,117,speeds[mouseSpeed]);
  for(int i=0;i<3;i++){
    int height=3+i*2,x=ox+43+i*5,y=124-height;
    if(i<=mouseSpeed)display.fillRect(x,y,3,height,WHITE);
    else display.drawRect(x,y,3,height,WHITE);
  }
}

int levelZeroX=0,levelZeroY=0,levelZeroZ=256;
float levelX=0,levelY=0,levelZ=256;
bool cubePrimed=false;

// Roll and pitch the measured gravity vector into the calibrated frame.
// Subtracting the X/Y readings alone would shrink larger relative angles.
void sampleLevel(bool fresh){
  float yz=hypotf(levelZeroY,levelZeroZ);
  float length=hypotf(levelZeroX,yz);
  float sr=yz?levelZeroY/yz:0,cr=yz?levelZeroZ/yz:1;
  float sp=length?levelZeroX/length:0,cp=length?yz/length:1;
  float z=sr*adxlY+cr*adxlZ;
  float x=cp*adxlX-sp*z,y=cr*adxlY-sr*adxlZ;
  z=sp*adxlX+cp*z;
  float a=fresh?1.f:0.34f;
  levelX+=(x-levelX)*a;
  levelY+=(y-levelY)*a;
  levelZ+=(z-levelZ)*a;
}
void drawLevel(int ox){
  ui::heading(ox,4,"LEVEL");
  const int cx=ox+31,cy=47;
  display.drawCircle(cx,cy,26,WHITE);
  display.drawCircle(cx,cy,8,WHITE);
  for(int d:{-1,1}){
    display.drawLine(cx+21*d,cy,cx+29*d,cy,WHITE);
    display.drawLine(cx,cy+21*d,cx,cy+29*d,WHITE);
    for(int e:{-1,1})display.drawLine(cx+17*d,cy+17*e,cx+19*d,cy+19*e,WHITE);
  }
  for(int d:{-1,1}){
    display.drawPixel(cx+14*d,cy,WHITE);
    display.drawPixel(cx,cy+14*d,WHITE);
  }
  float norm=max(256.f,hypotf(levelX,levelY));
  int bx=cx+roundf(levelX*20/norm),by=cy+roundf(levelY*20/norm);
  display.fillCircle(bx,by,6,BLACK);
  display.fillCircle(bx,by,5,WHITE);
  display.drawLine(bx-2,by-2,bx,by-2,BLACK);
  display.drawPixel(bx-2,by-1,BLACK);

  int angles[]={int(roundf(atan2f(levelX,hypotf(levelY,levelZ))*180/PI)),
                int(roundf(atan2f(levelY,hypotf(levelX,levelZ))*180/PI))};
  for(int i=0;i<2;i++){
    int x=ox+2+i*31;
    display.drawRoundRect(x,84,29,20,3,WHITE);
    ui::label(x+3,88,i?"Y":"X");
    int n=angles[i];
    if(n<0)display.drawFastHLine(x+5,97,3,WHITE);
    ui::smallPair(x+10,92,abs(n));
    display.drawCircle(x+25,92,1,WHITE);
  }
  if(levelZeroed)ui::center(ox,108,"Zero set");
  else{
    ui::arrow(ox+16,111,0,-1);ui::label(ox+21,109,"+");ui::arrow(ox+28,111,0,1);
    ui::label(ox+34,109,"ZERO");
  }
  ui::caption(ox,121,"OK BACK");
}

// Project the front-facing polygons only. Back edges vanish as the cube turns.
void drawCube(int ox){
  ui::heading(ox,3,"3D CUBE");
  static float pitch=0,roll=0;
  float targetP=0.38f+atan2f(adxlY,hypotf(adxlX,adxlZ))*1.8f;
  float targetR=-0.5f+atan2f(-adxlX,hypotf(adxlY,adxlZ))*1.8f;
  float alpha=motion && cubePrimed?0.3f:1.f;
  cubePrimed=true;
  pitch+=(targetP-pitch)*alpha;
  roll+=(targetR-roll)*alpha;
  float cp=cosf(pitch),sp=sinf(pitch),cr=cosf(roll),sr=sinf(roll);
  int px[8],py[8];
  for(int i=0;i<8;i++){
    float x=(i&1)?14:-14,y=(i&2)?14:-14,z=(i&4)?14:-14;
    float yy=y*cp-z*sp,zz=y*sp+z*cp;
    float scale=72.f/(66.f-x*sr+zz*cr);
    px[i]=ox+31+roundf((x*cr+zz*sr)*scale);
    py[i]=42+roundf(yy*scale);
  }
  const byte faces[][4]={{0,1,3,2},{4,6,7,5},{0,2,6,4},{1,5,7,3},{0,4,5,1},{2,3,7,6}};
  for(const auto& f:faces){
    int a=f[0],b=f[1],c=f[3];
    int area=(px[b]-px[a])*(py[c]-py[a])-(py[b]-py[a])*(px[c]-px[a]);
    if(area<=0)continue;
    for(int i=0;i<4;i++){
      int u=f[i],v=f[(i+1)%4];
      display.drawLine(px[u],py[u],px[v],py[v],WHITE);
    }
    if(a==0 && b==1 && area>180){
      int x=(px[0]+px[1]+px[2]+px[3])/4,y=(py[0]+py[1]+py[2]+py[3])/4;
      display.drawCircle(x,y,3,WHITE);
      display.drawPixel(x,y,WHITE);
    }
    // A dotted finish distinguishes the side faces from the marked face.
    if(!(a==0 && b==1) && area>120){
      int d=f[2];
      for(int u:{2,4,6})for(int v:{2,4,6}){
        int x=(px[a]*(8-u)*(8-v)+px[b]*u*(8-v)+px[c]*(8-u)*v+px[d]*u*v+32)/64;
        int y=(py[a]*(8-u)*(8-v)+py[b]*u*(8-v)+py[c]*(8-u)*v+py[d]*u*v+32)/64;
        display.drawPixel(x,y,WHITE);
      }
    }
  }
  display.drawFastHLine(ox+4,76,15,WHITE);
  display.drawFastHLine(ox+45,76,15,WHITE);
  ui::caption(ox,74,"RAW");
  const int axes[]={adxlX,adxlY,adxlZ};
  for(int i=0;i<3;i++){
    int y=84+11*i;
    ui::label(ox+7,y+1,i==0?"X":i==1?"Y":"Z");
    printRight(String(axes[i]),ox+58,y);
  }
  ui::caption(ox,121,"OK BACK");
}

void drawADXL(int ox) {
  display.setTextColor(WHITE);
  if(!sensorReady && adxlSt!=ADXL_MENU){
    ui::heading(ox,4,"ADXL345");
    ui::caption(ox,17,adxlSt==ADXL_CUBE?"3D CUBE":adxlSt==ADXL_LEVEL?"LEVEL":"BALLS");
    // Open contacts on the right indicate a missing I2C connection.
    display.drawRoundRect(ox+21,37,22,22,3,WHITE);
    display.drawLine(ox+25,52,ox+29,44,WHITE);
    display.drawLine(ox+29,44,ox+33,51,WHITE);
    display.drawLine(ox+33,51,ox+37,45,WHITE);
    for(int y:{42,48,54}){
      display.drawFastHLine(ox+16,y,5,WHITE);
      display.drawFastHLine(ox+43,y,4,WHITE);
      display.drawPixel(ox+50,y,WHITE);
    }
    for(int x:{25,31,37}){
      display.drawFastVLine(ox+x,32,5,WHITE);
      display.drawFastVLine(ox+x,59,5,WHITE);
    }
    ui::center(ox,74,"No sensor");
    ui::caption(ox,87,"CHECK I2C 0X53");
    ui::action(ox,104,"OK Back",orbit::Back);
  }else if(adxlSt==ADXL_MENU){
    ui::heading(ox,4,"ADXL345");
    display.drawFastHLine(ox+19,15,26,WHITE);
    const char* modes[]={"3D Cube","Balls","Level"};
    for(int i=0;i<3;i++){
      int y=22+i*23;
      ui::text(ox+20,y+6,modes[i]);
      if(i!=2)display.drawFastHLine(ox+7,y+20,50,WHITE);
    }
    orbit::icon(ox+5,25,M_ADXL);
    display.drawCircle(ox+9,51,3,WHITE);
    display.fillCircle(ox+15,55,2,WHITE);
    display.drawPixel(ox+8,57,WHITE);
    display.drawCircle(ox+11,77,5,WHITE);
    display.drawFastHLine(ox+6,77,3,WHITE);
    display.drawFastHLine(ox+14,77,3,WHITE);
    display.fillCircle(ox+11,77,1,WHITE);
    ui::focus(ox+1,22+23*adxlSel,62,19);
    display.drawRoundRect(ox+5,95,54,16,5,WHITE);
    orbit::symbol(ox+9,98,sensorReady?orbit::Success:orbit::Error);
    ui::label(ox+21,101,sensorReady?"I2C READY":"NO SENSOR");
    ui::caption(ox,118,"OK OPEN");
  }else if(adxlSt==ADXL_LEVEL)drawLevel(ox);
  else if(adxlSt==ADXL_CUBE)drawCube(ox);
  else if(adxlSt==ADXL_BALLS){
    // Sparse reference points make gradual rolls visible on the OLED.
    for(int x:{8,24,40,56})for(int y=16;y<=ballFloor;y+=16)
      display.drawPixel(ox+x,y,WHITE);
    for(const auto &ball:balls){
      int x=ox+roundf(ball.x),y=roundf(ball.y),r=int(ball.radius);
      display.fillCircle(x,y,r,BLACK);
      display.drawCircle(x,y,r,WHITE);
      display.drawCircleHelper(x,y,r-1,12,WHITE);
      display.drawFastHLine(x-r/2,y-r/2,2,WHITE);
      display.drawPixel(x-r/2,y-r/2+1,WHITE);
    }
    display.drawFastHLine(ox+3,117,58,WHITE);
    ui::label(ox+3,121,"BALLS");
    ui::label(ox+34,121,"OK BACK");
  }
}

// Wrap at word boundaries without altering the stored bytes. Only a word
// wider than the 10-character viewport is split across lines.
int noteLineLength(const char *text){
  int n=min(10,int(strlen(text)));
  if(!text[n])return n;
  for(int i=n;i>0;i--)if(text[i]==' ')return i;
  return n;
}
void noteText(int x,int y,const char* s,int n){
  display.setCursor(x,y);
  // An old record may contain a newline. Don't let it move the drawing cursor.
  for(int i=0;i<n;++i)display.print(s[i]>=' ' && s[i]<='~'?s[i]:'?');
}

void noteBody(int ox,const char *text,bool editing){
  byte row[sizeof(nKbdBuf)];
  int lines=0,pos=0;
  do{
    row[lines++]=pos;
    pos+=noteLineLength(text+pos);
    if(text[pos]==' '){
      ++pos;
      // A space immediately after column ten starts a fresh cursor line.
      if(editing && !text[pos] && lines<int(sizeof(row)))row[lines++]=pos;
    }
  }while(text[pos] && lines<int(sizeof(row)));
  if(editing && lines>2 && !noteSaveError)
    for(int i=0;i<3;i++)display.drawPixel(ox+31+2*i,6,WHITE);
  int y=editing?12:33;
  for(int i=editing?max(0,lines-2):0;i<lines;i++,y+=editing?10:12){
    const char* line=text+row[i];
    int n=noteLineLength(line);
    noteText(ox+2,y,line,n);
    if(editing && i==lines-1 && (!motion || (millis()/400)%2==0))
      display.fillRect(ox+2+6*n,y,1,8,WHITE);
  }
}

void noteRule(int ox,int y){
  display.drawFastHLine(ox+3,y,58,WHITE);
}

void noteStatus(int ox,int y,const char *label){
  ui::caption(ox,y,noteSaveError?"SAVE FAILED":label);
  if(noteSaveError)ui::focus(ox+4,y-2,56,9);
}

// Two lines always fit the eleven-byte title, even with Motion disabled.
// Break near the middle, preferring a space when both halves fit.
void noteTitle(int ox,int y,const char *name,bool list){
  name=noteName(name);
  int n=strlen(name),width=list?8:10;
  auto line=[&](int top,const char* s,int len){
    noteText(ox+(list?15:(65-6*len)/2),top,s,len);
  };
  if(n<=width){line(y+5,name,n);return;}
  int first=(n+1)/2,second=first;
  for(int i=1;i<n-1;i++){
    if(name[i]==' ' && i<=width && n-i-1<=width &&
       (first==second || abs(2*i+1-n)<abs(2*first+1-n))){
      first=i;second=i+1;
    }
  }
  line(y,name,first);
  line(y+10,name+second,n-second);
}

void drawNoteConfirm(int ox,const char *name,bool yes){
  ui::heading(ox,5,"DELETE");
  noteRule(ox,17);
  orbit::symbol(ox+27,28,orbit::Trash);
  noteTitle(ox,46,name,false);
  noteStatus(ox,72,"CANNOT UNDO");
  ui::text(ox+10,92,"No");ui::text(ox+39,92,"Yes");
  ui::focus(ox+(yes?33:1),87,30,17);
  ui::caption(ox,115,yes?"OK DELETE":"OK CANCEL");
}

void drawNotes(int ox) {
  display.setTextColor(WHITE);
  if(nSt==N_LIST){
    int count=noteCount();
    // Leave all five rows and shortcuts visible, including after a write error.
    if(noteSaveError)noteStatus(ox,6,"");
    else{
      orbit::icon(ox+3,2,M_NOTES);
      bool saved=toastText && !strcmp(toastText,"Saved") && uint32_t(millis()-toastAt)<1400;
      if(haveStorage)ui::text(ox+16,5,saved?"SAVED":"NOTES");
      else ui::label(ox+16,6,"RAM ONLY");
      char total[]={char('0'+count),'/',char('0'+MAX_NOTES),0};
      ui::label(ox+50,6,total);
    }
    noteRule(ox,16);
    if(!count){
      orbit::hero(ox+20,36,M_NOTES);
      ui::center(ox,72,"No notes");
      ui::action(ox,95,"New",orbit::Add);
      if(!haveStorage)ui::caption(ox,118,"NO STORAGE");
      return;
    }
    // Reserve ten more pixels for the selected row. Others show an ellipsis.
    int y=19;
    for(int i=0;i<=count && i<MAX_NOTES;i++){
      bool selected=i==nSel;
      int mid=y+(selected?12:7);
      if(i==count){
        orbit::symbol(ox+4,mid-5,orbit::Add);
        ui::text(ox+16,mid-4,"New");
      }else{
        ui::checkBox(ox+3,mid-5,notes[i].isTicked);
        const char* name=notes[i].title;
        if(selected)noteTitle(ox,y+3,name,true);
        else{
          name=noteName(name);
          int len=strlen(name);
          noteText(ox+15,mid-4,name,len>8?7:len);
          if(len>8)for(int j=0;j<3;j++)display.drawPixel(ox+57+2*j,mid+2,WHITE);
        }
      }
      if(selected)ui::focus(ox+1,y,62,24);
      y+=selected?25:15;
    }
    noteRule(ox,106);
    if(nSel<count){
      display.drawFastVLine(ox+31,110,15,WHITE);
      ui::label(ox+12,110,"OK");
      ui::label(ox+8,120,"MENU");
      ui::arrow(ox+47,112,1,0);
      ui::label(ox+(notes[nSel].isTicked?34:38),120,notes[nSel].isTicked?"UNCHECK":"CHECK");
    }else ui::caption(ox,115,"OK TO ADD");
    return;
  }
  if(nSt==N_ACTION || nSt==N_LOOK || nSt==N_DEL){
    if(nSt==N_DEL){
      drawNoteConfirm(ox,notes[nSel].title,nActSel==1);
      return;
    }
    noteStatus(ox,2,nSt==N_ACTION?"NOTE ACTIONS":"READ NOTE");
    noteTitle(ox,9,notes[nSel].title,false);
    noteRule(ox,28);
    if(nSt==N_ACTION){
      const char* acts[]={"Edit","Rename","Read","Delete",notes[nSel].isTicked?"Uncheck":"Check"};
      const byte marks[]={orbit::Edit,orbit::Select,orbit::Play,orbit::Trash,orbit::Check};
      for(int i=0;i<5;i++){
        int y=30+i*17;
        if(i==1){
          ui::label(ox+6,y+5,"A");
          display.fillRect(ox+11,y+4,1,7,WHITE);
        }else if(i==2){
          display.drawRect(ox+5,y+3,9,9,WHITE);
          for(int j:{5,7,9})display.fillRect(ox+7,y+j,5,1,WHITE);
        }else orbit::symbol(ox+5,y+2,marks[i]);
        ui::text(ox+19,y+4,acts[i]);
      }
      ui::focus(ox+1,30+17*nActSel,62,15);
    }else{
      const char* text=notes[nSel].text;
      if(text[strspn(text," ")])noteBody(ox,text,false);
      else ui::center(ox,56,"Empty note");
      ui::checkBox(ox+3,99,notes[nSel].isTicked);
      ui::label(ox+18,102,notes[nSel].isTicked?"CHECKED":"OPEN");
    }
    noteRule(ox,115);
    if(nSt==N_LOOK)ui::caption(ox,119,"OK BACK");
    else ui::hint(ox,119,"BACK",-1,0);
    return;
  }
  int length=strlen(nKbdBuf);
  bool title=nSt==N_EDIT_TITLE;
  int limit=noteLimit();
  const char key=N_KBD_LAYOUT[nKbdY][nKbdX];
  const char *hint=key=='X'?"CANCEL":key=='V'?(title && !draft.inUse?"NEXT":haveStorage?"SAVE":"TO RAM"):
                   key=='<'?(length?"ERASE":"EMPTY"):length==limit?"FULL":
                   key=='_'?"SPACE":title?"TITLE":"TEXT";
  if(noteSaveError)noteStatus(ox,2,"");
  else{
    ui::label(ox+3,2,hint);
    char counter[8];
    snprintf(counter,sizeof(counter),"%d/%d",length,limit);
    ui::label(ox+62-4*strlen(counter),2,counter);
    if(length==limit)ui::focus(ox+39,0,24,9);
  }
  noteBody(ox,nKbdBuf,true);
  noteRule(ox,10);
  noteRule(ox,33);
  ui::keyboard(ox,false);
}

// Display an equivalent intermediate step using the generated operands.
// Quotients are exact. Addition and subtraction above 10 split off the units.
void solutionStep(char *out,size_t cap){
  const char *expr=mgOpStr.c_str();
  char *op, *tail;
  long a=strtol(expr,&op,10);
  if(!*op || !op[1])return;
  long b=strtol(op+1,&tail,10);
  char sign=*op=='x'?'*':*op;
  if(sign==':' && b && *tail){
    snprintf(out,cap,"%ld%s",a/b,tail);
  }else if(sign==':' && b){
    snprintf(out,cap,"%ld*%d=%ld",b,mgAns,a);
  }else if((sign=='+' || sign=='-') && b%10){
    long partial=sign=='+' ? a+b-b%10 : a-b+b%10;
    snprintf(out,cap,"%ld%c%ld",partial,sign,b%10);
  }else if(sign=='+' || sign=='-'){
    snprintf(out,cap,"%ld%c%ld",a+(sign=='+'?b/2:-b/2),sign,b/2);
  }else if(sign=='*' && b>=10 && b%10){
    snprintf(out,cap,"%ld+%ld",a*(b-b%10),a*(b%10));
  }else if(sign=='*'){
    snprintf(out,cap,"%ld+%ld",a*(b-1),a);
  }
}

void drawMath(int ox) {
  if(mgSt==MG_PLAY){
    uint32_t elapsed=min(uint32_t(millis())-mgStartTime,uint32_t(15000));
    if(mgLevel>1 && elapsed<720){
      arcade::verdict(ox+5,2,true);
      ui::heading(ox+5,2,"CORRECT");
    }else arcade::score(ox,arcade::BOLT,mgLevel,hiMath);
    int seconds=(15999-elapsed)/1000;
    int width=44-int(elapsed*44/15000);
    display.drawRoundRect(ox+2,15,48,7,2,WHITE);
    if(width)display.fillRect(ox+4,17,width,3,WHITE);
    calcui::stamp(ox+54,16,calcui::small[seconds/10],3,5);
    calcui::stamp(ox+58,16,calcui::small[seconds%10],3,5);
    arcade::equation(ox,34,mgOpStr);
    display.drawLine(ox+9,46,ox+54,46,WHITE);
    for(int i=0;i<4;i++){
      int y=54+i*19;
      calcui::stamp(ox+7,y,ui::caps[i],5,7);
      display.drawLine(ox+16,y,ox+16,y+6,WHITE);
      arcade::number(ox+57,y,mgOpts[i],true);
    }
    ui::focus(ox+2,50+19*mgSel,60,16);
    return;
  }
  ui::heading(ox,4,mathTimedOut?"TIME UP":"REVIEW");
  arcade::equation(ox,27,mgOpStr);
  char step[32]={};
  solutionStep(step,sizeof(step));
  if(*step){
    char line[34];
    // Division can already be explained by an inverse equation.
    snprintf(line,sizeof(line),"%s%s",strchr(step,'=')?"":"=",step);
    if(strlen(line)<=10)ui::center(ox,41,line);
    else calcui::expression(ox+31+2*min(15,int(strlen(line))),43,line,15);
  }
  else ui::caption(ox,43,"ANSWER");
  if(!mathTimedOut){
    arcade::verdict(ox+5,55,false);
    ui::label(ox+17,57,"YOU");
    arcade::counter(ox+32,55,28,mgOpts[mgSel],true);
  }
  int row=mathTimedOut?61:70;
  arcade::verdict(ox+5,row,true);
  ui::label(ox+17,row+2,"ANS");
  arcade::counter(ox+32,row,28,mgAns,true);

  // Keep the run and both session counters visible even after many retries.
  char stats[24];
  snprintf(stats,sizeof(stats),"%d/%d",correct,attempts);
  if(strlen(stats)<=10){
    display.drawLine(ox+5,82,ox+58,82,WHITE);
    ui::label(ox+5,86,"RUN");
    ui::label(ox+5,95,"OK");
    ui::label(ox+60-4*strlen(stats),95,stats);
    ui::countLabel(ox+59,86,mgLevel-1);
  }else{
    const char* names[]={"RUN","OK","ALL"};
    int counts[]={mgLevel-1,correct,attempts};
    for(int i=0;i<3;i++){
      ui::label(ox+5,82+i*7,names[i]);
      ui::countLabel(ox+59,82+i*7,counts[i]);
    }
  }
  ui::action(ox,105,"Retry",orbit::Retry);
}

void drawArenaMap(){
  display.clearDisplay();
  if(invert_screen)display.invertDisplay(false);
  display.drawRect(0,0,64,64,WHITE);
  for(int y=1;y<MAP_SIZE-1;y++)for(int x=1;x<MAP_SIZE-1;x++)
    if(getBlockAt(x,y)==E_WALL)display.fillRect(2*x,2*y,2,2,WHITE);
  int x=int(player.x*2),y=int(player.y*2);
  display.drawCircle(x,y,3,WHITE);
  display.drawPixel(x,y,WHITE);
  display.drawLine(x,y,x+int(player.dir_x*7),y+int(player.dir_y*7),WHITE);
  for(int i=0;i<num_entities;i++){
    const Entity &item=entity[i];
    if(item.type==E_MEDIKIT){
      int a=int(item.x*2),b=int(item.y*2);
      display.drawLine(a-1,b,a+1,b,WHITE);
      display.drawLine(a,b-1,a,b+1,WHITE);
    }
  }
  // Clip the direction marker at the map edge before drawing the controls.
  display.fillRect(64,0,8,64,BLACK);
  ui::heading(64,3,"PAUSED");
  display.drawLine(73,13,118,13,WHITE);
  ui::caption(64,17,arena::foundry?"FOUNDRY":"CLASSIC");
  arena::waveLabel(64,26);
  ui::caption(64,38,"+ MED KIT");
  ui::action(64,46,"Resume",orbit::Play);
}

void runDoomFrame() {
  if(arena::choosing){arena::title();return;}
  if(paused){drawArenaMap();invert_screen=false;return;}
  if (millis() - doomLastFrameTime < 27) return;
  doom_delta = min(uint32_t(80),uint32_t(millis() - doomLastFrameTime)) / 33.3;
  doomLastFrameTime = millis();

  memset(display_buf, 0, 1024);

  double jogging = 0;
  double view_height = 0;

  if (player.health > 0) {
    byte keys=arenaArrows.take();
    if (keys&8) { player.velocity += (0.2 - player.velocity) * 0.4; jogging = abs(player.velocity) * 5.0; }
    else if (keys&4) { player.velocity += (-0.2 - player.velocity) * 0.4; jogging = abs(player.velocity) * 5.0; }
    else { player.velocity *= 0.5; jogging = abs(player.velocity) * 5.0; }

    if(keys&3){
      double rot=(keys&1?0.12:-0.12)*doom_delta;
      double c=cos(rot),s=sin(rot);
      auto rotatePair=[&](double &x,double &y){
        double old=x;
        x=old*c-y*s;
        y=old*s+y*c;
      };
      rotatePair(player.dir_x,player.dir_y);
      rotatePair(player.plane_x,player.plane_y);
    }

    view_height = abs(sin(millis() * JOGGING_SPEED)) * 6.0 * jogging;

    if (gun_pos > GUN_TARGET_POS) gun_pos -= 1;
    else if (gun_pos < GUN_TARGET_POS) gun_pos += 2;
    else if (arenaAction && player.ammo > 0) {
      gun_pos = GUN_SHOT_POS;
      arenaAction=false;
      player.ammo--;
      fire();
    }
  } else {
    if(invert_screen){display.invertDisplay(false);invert_screen=false;}
    arena::sky(10,28);
    display.fillRoundRect(22,0,84,43,5,BLACK);
    ui::heading(32,4,"GAME OVER");
    ui::caption(32,15,arena::foundry?"FOUNDRY":"CLASSIC");
    arena::waveLabel(32,23);
    saveScore(16,hiDoom,current_wave);
    char best[16];
    snprintf(best,sizeof(best),"BEST %d",hiDoom);
    ui::caption(32,34,best);
    ui::action(32,45,"Retry",orbit::Retry);
    return;
  }

  if (abs(player.velocity) > 0.003) {
    updatePosition(player.x, player.y, player.dir_x * player.velocity * doom_delta, player.dir_y * player.velocity * doom_delta, false);
  } else player.velocity = 0;

  updateEntities();

  const float px=player.x,py=player.y;
  const float dx=player.dir_x,dy=player.dir_y,cx=player.plane_x,cy=player.plane_y;
  arena::sky(int(atan2f(dy,dx)*(128.f/PI)),28);
  arena::floorTiles(px,py,dx,dy,cx,cy,view_height);
  // One ray per physical column. DDA supplies the wall distance directly.
  for(int x=0;x<128;x++){
    float camera=(x-63.5f)/64.f;
    float rx=dx+cx*camera,ry=dy+cy*camera;
    int mx=int(px),my=int(py);
    int sx=rx<0?-1:1,sy=ry<0?-1:1;
    float ax=rx==0?1e20f:fabsf(1.f/rx);
    float ay=ry==0?1e20f:fabsf(1.f/ry);
    float nextX=(rx<0?px-mx:mx+1-px)*ax;
    float nextY=(ry<0?py-my:my+1-py)*ay;
    int side;
    float dist;
    do{
      side=nextY<nextX;
      if(side){dist=nextY;nextY+=ay;my+=sy;}
      else {dist=nextX;nextX+=ax;mx+=sx;}
    }while(getBlockAt(mx,my)!=E_WALL);
    dist=max(0.1f,dist);
    zbuffer[x]=dist;
    float impact=side?px+dist*rx:py+dist*ry;
    int material=arena::solid(mx,my)?((mx+my)&1):2;
    arena::wall(x,dist,impact,side,material,view_height);
  }

  // Insertion sort is linear for already ordered frames.
  for(int i=1;i<num_entities;i++){
    Entity item=entity[i];
    int j=i;
    while(j && entity[j-1].distance<item.distance){entity[j]=entity[j-1];--j;}
    entity[j]=item;
  }
  for (int i = 0; i < num_entities; i++) {
    double tx, ty; translateIntoView(entity[i].x, entity[i].y, tx, ty);
    if (ty <= 0.1) continue;
    int sprite_screen_x = (int)(64 * (1.0 + tx / ty));
    int sprite_screen_y = 56 / 2 + (int)(view_height / ty);
    if (sprite_screen_x < -64 || sprite_screen_x > 128 + 64) continue;
    bool visible=ty<=zbuffer[constrain(sprite_screen_x,0,127)];

    if (entity[i].type == E_ENEMY) {
      int sprite = 0;
      if (entity[i].state == S_ALERT) sprite = (millis() / 500) % 2;
      else if (entity[i].state == S_FIRING) sprite = 2;
      else if (entity[i].state == S_HIT) sprite = 3;
      else if (entity[i].state == S_DEAD) {
        if (entity[i].timer == 0) continue;
        sprite = 3;
      }
      int halfWidth=int(16.0/arena::spriteScale(ty));
      int top=sprite_screen_y+int(24.0/ty)-2*halfWidth;
      doomSprite(sprite_screen_x-halfWidth,top,bmp_imp_bits,bmp_imp_mask,32,32,sprite,ty);
      if (visible && entity[i].state != S_DEAD) {
        int marker_y=top-4;
        if (marker_y >= 0 && marker_y < 53) {
          display.fillRect(sprite_screen_x-2,marker_y-1,5,5,BLACK);
          doomPixel(sprite_screen_x, marker_y, 1); doomPixel(sprite_screen_x - 1, marker_y + 1, 1);
          doomPixel(sprite_screen_x + 1, marker_y + 1, 1); doomPixel(sprite_screen_x, marker_y + 2, 1);
        }
      }
    }
    else if (entity[i].type == E_FIREBALL) doomSprite(sprite_screen_x - (int)(8.0 / ty), sprite_screen_y - (int)(8.0 / ty), bmp_fireball_bits, bmp_fireball_mask, 16, 16, 0, ty);
    else if (entity[i].type == E_MEDIKIT) doomSprite(sprite_screen_x - (int)(8.0 / ty), sprite_screen_y + (int)(5.0 / ty), bmp_items_bits, bmp_items_mask, 16, 16, 0, ty);
    else if (entity[i].type == E_AMMO) doomSprite(sprite_screen_x - (int)(8.0 / ty), sprite_screen_y + (int)(5.0 / ty), bmp_items_bits, bmp_items_mask, 16, 16, 1, ty);
  }

  int gx = 48 + sin(millis() * JOGGING_SPEED) * 10 * jogging;
  int gy = 56 - gun_pos + abs(cos(millis() * JOGGING_SPEED)) * 8 * jogging;
  if (gun_pos > GUN_SHOT_POS - 2) display.drawBitmap(gx + 6, gy - 11, bmp_fire_bits, 24, 20, 1);
  int clip_height = max(0, min(gy + 32, 56) - gy);
  display.drawBitmap(gx, gy, bmp_gun_mask, 32, clip_height, 0);
  display.drawBitmap(gx, gy, bmp_gun_bits, 32, clip_height, 1);

  arena::hud(player.health,player.ammo,current_wave);
  if (!enemies_spawned) {
    uint32_t elapsed=uint32_t(millis())-wave_start_time;
    if(elapsed<3000){
      display.fillRoundRect(33,0,62,12,3,BLACK);
      arena::waveLabel(32,2,true);
      display.fillRect(34,11,60-elapsed/50,1,WHITE);
    }
  }

  bool flash=motion && flash_screen>0 && !invert_screen;
  if(flash_screen>0)--flash_screen;
  if(flash!=invert_screen){display.invertDisplay(flash);invert_screen=flash;}
}

void loopMenu() {
  if(info){ if(bp(2)||bp(4))info=false; return; }
  if(settingsOpen){
    if(bp(0)) settingRow=(settingRow+5)%6;
    if(bp(1)) settingRow=(settingRow+1)%6;
    if(bp(0)||bp(1))return;
    if(bp(2)){settingsOpen=false;return;}
    if(bp(4)||bp(3)){
      if(settingRow==5){info=true;return;}
      if(settingRow==0)motion=!motion;
      if(settingRow==1)lowLight=!lowLight;
      if(settingRow==2)autoDim=!autoDim;
      if(settingRow==3)layout=(layout+1)%3;
      if(settingRow==4)theme^=1;
      savePreferences();
    }
    return;
  }
  if(bp(2)||bp(3)){
    menuPage^=1;slide=0;
    mSel=pages[menuPage][menuRow[menuPage]];
    return;
  }
  byte &row=menuRow[menuPage];
  int dir=bp(1)-bp(0),count=pageSize[menuPage];
  if(dir){
    row=(row+count+dir)%count;
    if(layout==2)slide=constrain(slide+dir*10,-12.f,12.f);
  }
  mSel = pages[menuPage][row];
  if(bp(4) && !dir) {
    activeApp = (AppMode)mSel;
    targetCameraX = 64;
    paused = false;
    if (activeApp==M_TIME) clockPage = counting ? 3 : stopRunning ? 1 : 0;
    if(activeApp==M_CALC){
      historyPos=-1;
      cClear(); cEng=false; cMaxRows=5;
    }
    else if(activeApp==M_RACER){racerInit(); startingRace=true;}
    else if(activeApp==M_WIFI) {
      wSt=W_START_SCAN;
      if(!isWifiApStarted) {
        snprintf(setupPassword, sizeof(setupPassword), "%08lu", (unsigned long)(esp_random() % 100000000));
        isWifiApStarted = WiFi.softAP("ESP32-C3-Clock", setupPassword);
        if (isWifiApStarted) server.begin();
      }
    }
    else if(activeApp==M_TETRIS) tetrisInit();
    else if(activeApp==M_SNAKE) snakeInit();
    else if(activeApp==M_BLE) {
      if(!isBleStarted) {
        bleInit();
        isBleStarted = true;
      }
    }
    else if(activeApp==M_ADXL) { readADXL(); adxlSt=ADXL_MENU; }
    else if(activeApp==M_NOTES) notesInit();
    else if(activeApp==M_MATH) mathInit();
    else if(activeApp==M_DOOM){
      // Change orientation at a frame boundary without sliding portrait
      // scanlines through the landscape framebuffer.
      arena::choosing=true;doomRunning=true;
      cameraX=64;
    }
  }
}

void loopTime() {
  // A repeat belongs to one adjustable field. Require a new press after
  // changing pages, confirming hours or pausing a countdown.
  static int repeatStep=0;
  static uint32_t repeatAt=0;
  uint32_t now=millis();
  if(bp(2) || bp(3)){
    repeatStep=0;
    clockPage=(clockPage+(bp(2)?3:1))%4;
    editPart=0;editHr=hr;editMn=mn;
    return;
  }
  bool adjustable=clockPage==2 || (clockPage==3 && !counting);
  int change=int(bp(0))-int(bp(1));
  if(!adjustable || bp(4) || btnState[4] || (btnState[0] && btnState[1])){
    change=repeatStep=0;
  }else if(change){
    repeatStep=change;
    repeatAt=now+420;
  }else if(repeatStep){
    if(!btnState[repeatStep>0?0:1])repeatStep=0;
    else if(int32_t(now-repeatAt)>=0){
      change=repeatStep;
      repeatAt=now+105;
    }
  }

  if(clockPage==3){
    int preset=constrain(minutesSet+change,1,99);
    if(preset!=minutesSet){
      minutesSet=preset;
      remainingMs=minutesSet*60000u;
    }
    if(bp(4)){
      remainingMs=timerLeftAt(now);
      timerAt=now;
      if(!remainingMs){remainingMs=minutesSet*60000u; counting=false;}
      else counting=!counting;
    }
  }else if(clockPage==1){
    if(bp(4)){
      stopElapsed=stopwatchAt(now);
      stopStart=now;
      if(stopElapsed==UINT32_MAX){
        stopRunning=false;
        lapMs=stopElapsed=0;
      }else stopRunning=!stopRunning;
    }else if(bp(0) && stopRunning)lapMs=stopwatchAt(now);
    else if(bp(1) && !stopRunning)lapMs=stopElapsed=0;
  }else if(clockPage==2){
    if(editPart)editMn=(editMn+change+60)%60;
    else editHr=(editHr+change+24)%24;
    if(bp(4)){
      if(!editPart)editPart=1;
      else{
        wifiTimeSynced=false;
        hr=editHr;mn=editMn;sc=0;
        lastSecTick=now;
        clockPage=0;
      }
    }
  }else if(bp(4))clockPage=1;
  else if(!btnState[4] && bp(0)!=bp(1)){digital=!digital;savePreferences();}
}

void loopCalc() {
  if(historyPos>=0){
    if(bp(0))historyPos=(historyPos+1)%historyCount;
    if(bp(1))historyPos=(historyPos+historyCount-1)%historyCount;
    if(bp(4)){
      cClear();
      strcpy(dv,history[historyPos].result);
      resultEntry=historyPos;
    }
    if(bp(2)||bp(4))historyPos=-1;
    return;
  }
  if(bp(0)&&!cRow&&historyCount){
    historyPos=0;
    return;
  }
  cRow=(cRow+cMaxRows+bp(1)-bp(0))%cMaxRows;
  cCol=(cCol+4+bp(3)-bp(2))%4;
  if(bp(4)) cKey(CALC_KEYS[cRow+!cEng][cCol]);
}

void loopRacer() {
  if(startingRace){
    if(!(bp(4)||bp(2)||bp(3)))return;
    startingRace=false;
    raceTick=millis();
  }else if(bp(4)){
    if(rGameOver)racerInit();
    else{
      paused=!paused;
      raceTick=millis();
      clearSteering();
    }
    return;
  }
  if(paused || rGameOver)return;
  raceArrows.scan();
}

void updateRacer() {
  if(paused || startingRace || rGameOver)return;
  uint32_t now=millis();
  float dt=min((uint32_t)50,now-raceTick)/1000.0f;
  raceTick=now;
  readADXL();
  raceControls=raceArrows.take(dt>=0.016f);
  int direction=bool(raceControls&8)-bool(raceControls&4);
  float steer=abs(adxlX)<18 ? 0.0f : constrain(-adxlX,-160,160)/160.0f;
  if (direction) steer=direction;
  steerRate+=(steer*91-steerRate)*min(1.0f,dt*18);
  rX=max(7.0f,min(47.0f,rX+steerRate*dt));

  // Equal speeds preserve a gap between cars as difficulty increases.
  int speed=min(125,48+3*min(26,rScore));
  float step=dt*speed*((raceControls&2)?.68f:(raceControls&1)?1.3f:1.f);
  roadOffset=fmodf(roadOffset+step,24);
  for (auto& car:rObs) car.y+=step;
  for (auto& car:rObs) {
    if (car.y>128) {
      float first=0;
      for (auto& other:rObs) first=min(first,other.y);
      car.y=first-random(54,70);
      car.x=27+random(-1,2)*18;
      if(rScore<INT_MAX)++rScore;
    }
    int y=arcade::trafficY(car.y);
    int dx=arcade::trafficX(car.x,y)-(int(lroundf(rX))+5);
    // Count contact on the bodywork, allowing a one-pixel near miss.
    if(y+9>108 && y<123 && abs(dx)<13){
      rGameOver=true;
      raceRecord=rScore>hiRacer;
      saveScore(0,hiRacer,rScore);
      return;
    }
  }
}

void startWifiJoin(){
  // Always hand the driver the original SSID, never its on-screen abbreviation.
  const String &ssid=wNet[wSel].ssid;
  if(!ssid.length()){
    wifiError="No SSID";
    wSt=W_FAILED;
  }else{
    WiFi.disconnect();
    WiFi.begin(ssid.c_str(),wPwd);
    wTm=millis();
    wSt=W_CONNECTING;
  }
  memset(wPwd,0,sizeof(wPwd));
}

void joinSelectedNetwork(){
  memset(wPwd,0,sizeof(wPwd));
  if(wSel>=wCt || !wNet[wSel].ssid.length()){wSt=W_START_SCAN;return;}
  if(!wNet[wSel].locked){startWifiJoin();return;}
  vkPage=vkR=vkC=0;
  wSt=W_KEYBOARD;
}

void passwordStep(int dr,int dc){
  if(!dr && !dc)return;
  // The final page has fewer characters. Skip holes in the direction of travel.
  for(int n=0;n<5;n++){
    vkR=(vkR+5+dr)%5;
    vkC=(vkC+3+dc)%3;
    if(vkR==4 || (vkR==3 && vkC!=1) || wifiKey(vkR,vkC))return;
  }
  vkR=vkC=0;
}

void loopWifi() {
  // A tap spanning the end of a scan or an arrow press must not confirm a
  // different network or key. Keep navigation responsive and discard that OK.
  static bool cancelOk=false;
  bool navigating=false;
  for(byte i=0;i<4;i++)if(bp(i) || btnState[i])navigating=true;
  if(btnState[4] && (navigating || wSt==W_START_SCAN || wSt==W_SCANNING ||
                    wSt==W_CONNECTING))cancelOk=true;
  bool confirm=bp(4) && !navigating && !cancelOk;
  if(!btnState[4])cancelOk=false;

  if (wSt == W_START_SCAN) {
    wCt=0;
    wSel=0;
    wifiError="Scan error";
    int status = WiFi.scanNetworks(true);
    wSt = status == WIFI_SCAN_FAILED ? W_FAILED : W_SCANNING;
  } else if (wSt == W_SCANNING) {
    int count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) return;
    if (count < 0) { wSt = W_FAILED; return; }
    wCt = min(count, 12);
    for (int i = 0; i < wCt; ++i) {
      wNet[i].ssid = WiFi.SSID(i);
      wNet[i].rssi = WiFi.RSSI(i);
      wNet[i].locked=WiFi.encryptionType(i)!=WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
    wSt = W_LIST;
  } else if (wSt == W_LIST) {
    if (bp(2)) { wSt=W_START_SCAN; return; }
    int step=(bp(1) || bp(3))-bp(0);
    if(step < 0 && wSel > 0)--wSel;
    if(step > 0 && wSel + 1 < wCt)++wSel;
    if(confirm)joinSelectedNetwork();
  } else if (wSt == W_KEYBOARD) {
    passwordStep(bp(1)-bp(0),0);
    passwordStep(0,bp(3)-bp(2));

    if (!confirm) return;
    size_t len = strlen(wPwd);
    if (vkR == 4) {
      if (vkC==1) {
        memset(wPwd,0,sizeof(wPwd));
        wSt=W_LIST;
        return;
      }
      vkPage = (vkPage + (vkC == 0 ? KEY_PAGES - 1 : 1)) % KEY_PAGES;
    } else if (vkR == 3 && vkC == 0) {
      if (len) wPwd[len - 1] = 0;
    } else if (vkR == 3 && vkC == 2) {
      if(len)startWifiJoin();
    } else if (!wifiKey(vkR,vkC)) {
      vkPage=vkR=vkC=0;
    } else if (len < sizeof(wPwd) - 1) {
      wPwd[len] = wifiKey(vkR, vkC);
      wPwd[len + 1] = 0;
    }
  } else if (wSt == W_CONNECTING) {
    uint32_t elapsed = millis() - wTm;
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == wNet[wSel].ssid) {
      configTzTime("MSK-3", "pool.ntp.org");
      wTm=millis();
      wSt = W_CONNECTED;
    } else if (elapsed > 16000) {
      WiFi.disconnect();
      wifiError="Timed out";
      wSt = W_FAILED;
    }
  } else if(wSt==W_CONNECTED){
    // Avoid allocating an SSID on each input poll, but don't show an old
    // network as online if the radio has switched to a different one.
    bool lost=WiFi.status()!=WL_CONNECTED;
    if(!lost && uint32_t(millis()-wTm)>=1000){
      wTm=millis();
      lost=WiFi.SSID()!=wNet[wSel].ssid;
    }
    if(lost){
      cancelOk=btnState[4];
      wifiError="Link lost";
      wSt=W_FAILED;
    }else if(confirm)wSt=W_START_SCAN;
  }else if(wSt==W_FAILED){
    if(bp(2))wSt=W_START_SCAN;
    else if(confirm)joinSelectedNetwork();
  }
}

void loopTetris() {
  if(tDead) { if(bp(4)) tetrisInit(); return; }
  uint32_t now=millis();
  if(bp(4)){
    if(paused){
      uint32_t elapsed=now-tPausedAt;
      tTk+=elapsed;
      tFlash+=elapsed;
      tDir=0;tAwaitRelease=tHeld();
    }else tPausedAt=now;
    paused=!paused;
    return;
  }
  if(paused) return;
  byte held=tHeld();
  tAwaitRelease&=held;
  held&=~tAwaitRelease;
  // When both keys briefly overlap, act on the new direction as soon as
  // it is unambiguous. Releasing just the second key must not double-step.
  int dir=int(bool(held&8))-int(bool(held&4));
  if(!(held&12))tDir=0;
  if(dir){
    bool repeat=now-uint32_t(btnPressTime[dir>0?3:2])>260 && now-tShiftAt>90;
    if(dir!=tDir || repeat){
      if(!tCol(tX+dir,tY,tRot))tX+=dir;
      tShiftAt=now;
      tDir=dir;
    }
  }
  if(bp(0)){
    byte rot=(tRot+1)%4;
    // Lift only enough to clear the floor. Never kick upwards through a stack.
    int y=tY;
    uint16_t shape=TET[tTy][rot];
    for(int r=3;r>=0;r--)if(shape&(0xf000u>>(4*r))){
      y=min(y,19-r);
      break;
    }
    for(int dx:{0,-1,1,-2,2}){
      if(!tCol(tX+dx,y,rot)){ tX+=dx; tY=y; tRot=rot; break; }
    }
  }
  bool down=(held&2) && !btnState[0];
  uint32_t dropSpeed=down?45:max(100,800-90*min(8,tSc/50));
  if((down && bp(1)) || now-tTk>=dropSpeed){
    tTk=now;
    if(!tCol(tX,tY+1,tRot))++tY;
    else tMerge();
  }
}

void loopSnake() {
  const uint32_t now=millis();
  if(snkDead){
    // Only a fresh press should retry after a collision.
    if(snakeWaitRelease){snakeWaitRelease=btnState[4];return;}
    if(bp(4)){snakeInit();snakeReady=false;}
    return;
  }
  if(snakeReady){
    if(!(bp(0)||bp(1)||bp(2)||bp(3)||bp(4)))return;
    snakeReady=false;
    snkTk=foodAt=now;
  }else if(bp(4)){
    if(paused){
      uint32_t elapsed=now-snakePausedAt;
      foodAt+=elapsed;
      snkTk+=elapsed;
    }else snakePausedAt=now;
    paused=!paused;
    return;
  }
  if(paused)return;

  const bool due=now-snkTk>=uint32_t(snakePeriod());
  // One legal turn per cell, plus one queued corner before the deadline.
  // Never replace a committed turn with a late or opposite edge.
  int8_t dx=snkDX?0:bp(3)-bp(2), dy=snkDY?0:bp(1)-bp(0);
  if(dx || dy){
    if(!snakeTurned){snkDX=dx;snkDY=dy;snakeTurned=true;}
    else if(!due && !snakeQueued.x && !snakeQueued.y)snakeQueued={dx,dy};
  }
  if(!due)return;
  snkTk=now;
  int8_t nx=snk[0].x+snkDX, ny=snk[0].y+snkDY;
  bool eating=nx==snkFX && ny==snkFY;
  bool growing=eating && snkLen<100;
  snkDead=nx<0 || nx>14 || ny<0 || ny>26;
  for(int i=0;!snkDead && i<snkLen-(growing?0:1);i++)
    snkDead=snk[i].x==nx && snk[i].y==ny;
  if(snkDead){
    snakeWaitRelease=btnState[4];
    snakeNewBest=snkScore>hiSnake;
    saveScore(12,hiSnake,snkScore);
    return;
  }

  snakeTail=snk[snkLen-1];
  if(growing)snkLen++;
  for(int i=snkLen-1;i>0;i--)snk[i]=snk[i-1];
  snk[0]={nx,ny};
  snakeMoved=true;
  snakeTurned=snakeQueued.x || snakeQueued.y;
  if(snakeTurned){
    snkDX=snakeQueued.x;snkDY=snakeQueued.y;
    snakeQueued={};
  }
  if(eating){
    int points=now-foodAt<5000?2:1;
    snkScore+=min(points,INT_MAX-snkScore);
    foodAt=now;sSpawnFood();
  }
}

int mouseDelta(int tilt){
  int delta=abs(tilt)-DEADZONE;
  if(delta<=0)return 0;
  // Ease in beyond neutral, keeping full travel at large angles.
  int speed=delta*min(delta,32)/32;
  speed+=min(delta,DEADZONE*3)/3;
  return (tilt<0?-speed:speed)/mouseDivisors[mouseSpeed];
}

void mouseReport(byte buttons,int dx,int dy,int wheel){
  uint8_t msg[]={buttons,(uint8_t)dx,(uint8_t)dy,(uint8_t)wheel};
  if(input && isBleConnected){
    input->setValue(msg,sizeof(msg));
    input->notify();
  }
  mouseState.buttons=buttons;
  mouseState.stop=dx || dy || wheel;
}

void resetMouse(){
  mouseState=MouseInput{};
  filteredX=filteredY=0;
}

// Delay the first wheel step briefly so a rolled up+down chord can zero
// the sensor. A quicker tap still scrolls exactly once on release.
int mouseWheel(int dir,uint32_t now){
  auto &m=mouseState;
  int wheel=0;
  if(dir!=m.wheelDir){
    if(m.wheelPending)wheel=m.wheelDir;
    m.wheelDir=dir;
    m.wheelPending=dir!=0;
    m.wheelAt=now+50;
  }else if(dir && int32_t(now-m.wheelAt)>=0){
    wheel=dir;
    m.wheelAt=now+(m.wheelPending?320:92);
    m.wheelPending=false;
  }
  return wheel;
}

void loopBLE() {
  auto &m=mouseState;
  if(bp(2) && !btnState[4]){mouseSpeed=(mouseSpeed+1)%3;savePreferences();}
  if(!isBleConnected){
    if(m.online)resetMouse();
    return;
  }
  uint32_t now=millis();
  byte held=heldArrows();
  if(!m.online){
    m.online=true;
    m.stop=true;
    m.ignore=held; // Never send keys that were held during pairing.
    lastBleTick=now-8;
  }else if(btnJustPressed[4])m.armed=true;
  m.ignore&=held;
  held&=~m.ignore;
  if(bp(2) && m.armed && btnState[4]){
    m.drag=true;
    selLongFired=true; // The drag owns this hold until OK is released.
  }
  if(!btnState[4]){
    if(bp(4) && m.armed && !m.drag)m.click=true;
    m.armed=m.drag=false;
  }
  if(now-lastBleTick<8)return;
  lastBleTick=now;
  readADXL();
  if(m.zeroed && now-m.zeroedAt>=1200)m.zeroed=false;

  if((held&3)==3 && !m.calibrating){
    if(sensorReady){
      zeroX=adxlX;zeroY=adxlY;m.primed=false;
      m.zeroed=true;m.zeroedAt=now;
    }
    m.calibrating=true;
    m.wheelDir=0;
    m.wheelPending=false;
  }
  if(!(held&3))m.calibrating=false;
  int dx=sensorReady?adxlX-zeroX:0,dy=sensorReady?adxlY-zeroY:0;
  filteredX=m.primed?(filteredX*2+dx)/3:dx;
  filteredY=m.primed?(filteredY*2+dy)/3:dy;
  m.primed=sensorReady;

  int moveX=0,moveY=0,wheel=0;
  if(!m.calibrating){
    wheel=mouseWheel(bool(held&1)-bool(held&2),now);
    if(sensorReady){
      moveX=constrain(-mouseDelta(filteredX),-127,127);
      moveY=constrain(mouseDelta(filteredY),-127,127);
    }
  }
  byte buttons=held&8?2:0;
  // A normal click is a down/up pair after a short OK release. Holding
  // OK to leave the app must never click on the paired computer.
  if(m.drag)buttons|=1;
  else if(m.click && !(m.buttons&1)){
    buttons|=1;
    m.click=false;
  }
  if(buttons!=m.buttons || moveX || moveY || wheel || m.stop)
    mouseReport(buttons,moveX,moveY,wheel);
}

void resetBalls(){
  shakeEnergy=0;
  prev_raw_x=adxlX;prev_raw_y=adxlY;
  for(auto &ball:balls)ball.vx=ball.vy=0;
}

void loopADXL() {
  uint32_t now=millis();
  if(adxlSt==ADXL_MENU){
    if(bp(0) && adxlSel>0)--adxlSel;
    if(bp(1) && adxlSel<2)++adxlSel;
    if(now-lastAdxlTick>=300 || bp(4)){
      readADXL();lastAdxlTick=now;
    }
    if(!bp(4))return;
    if(adxlSel==2){
      adxlSt=ADXL_LEVEL;
      levelChord=levelZeroed=false;
      if(sensorReady)sampleLevel(true);
    }else if(adxlSel==0){
      adxlSt=ADXL_CUBE;
      cubePrimed=false;
    }else{
      adxlSt=ADXL_BALLS;
      resetBalls();
    }
    return;
  }
  if(bp(4)){adxlSt=ADXL_MENU;return;}
  if(adxlSt==ADXL_BALLS)return;
  bool chord=adxlSt==ADXL_LEVEL && btnState[0] && btnState[1];
  bool reset=chord && !levelChord;
  levelChord=chord;
  if(levelZeroed && now-levelZeroAt>=1200)levelZeroed=false;
  if(now-lastAdxlTick<40 && !reset)return;
  bool fresh=!sensorReady;
  readADXL();lastAdxlTick=now;
  if(!sensorReady){cubePrimed=levelZeroed=false;return;}
  if(adxlSt!=ADXL_LEVEL)return;
  if(reset && (adxlX || adxlY || adxlZ)){
    levelZeroX=adxlX;levelZeroY=adxlY;levelZeroZ=adxlZ;
    levelZeroAt=now;levelZeroed=true;
  }
  sampleLevel(fresh || reset);
}

void updateBalls() {
    bool fresh=!sensorReady;
    readADXL();
    if(!sensorReady)return;
    if(fresh)resetBalls();
    float jerk_x = adxlX - prev_raw_x; float jerk_y = adxlY - prev_raw_y;
    prev_raw_x = adxlX; prev_raw_y = adxlY;

    float activity = sqrt(jerk_x * jerk_x + jerk_y * jerk_y);
    if (activity > 220.0f) { shakeEnergy += 1.8f; if (shakeEnergy > 100.0f) shakeEnergy = 100.0f; }
    else { shakeEnergy *= 0.96f; }

    float shakeForceMultiplier = 1.0f + (shakeEnergy / 50.0f);
    float currentRestitution = BASE_RESTITUTION + (shakeEnergy / 100.0f) * 0.22f;
    if (currentRestitution > 0.92f) currentRestitution = 0.92f;

    float ax = adxlX; float ay = adxlY;
    if (SWAP_X_Y) { float temp = ax; ax = ay; ay = temp; }
    if (INVERT_X) ax = -ax; if (INVERT_Y) ay = -ay;

    if (abs((int)ax) < 85) ax = 0; if (abs((int)ay) < 85) ay = 0;

    float gx = ax * ACCEL_SCALE_X * shakeForceMultiplier;
    float gy = ay * ACCEL_SCALE_Y * shakeForceMultiplier;

    if (abs((int)ay) > 400) gy *= 1.8f; if (abs((int)ax) > 400) gx *= 1.8f;

    for (int i = 0; i < NUM_BALLS; i++) {
      balls[i].vx += gx; balls[i].vy += gy;
      // Limit travel on each axis to the smallest ball diameter per frame.
      balls[i].vx=max(-8.f,min(8.f,balls[i].vx*FRICTION));
      balls[i].vy=max(-8.f,min(8.f,balls[i].vy*FRICTION));

      if (abs(balls[i].vx) < 0.15f && abs(gx) < 0.1f) balls[i].vx = 0;
      if (abs(balls[i].vy) < 0.15f && abs(gy) < 0.1f) balls[i].vy = 0;

      balls[i].x += balls[i].vx; balls[i].y += balls[i].vy;

      if (balls[i].x < balls[i].radius) { balls[i].x = balls[i].radius; balls[i].vx = -balls[i].vx * currentRestitution; }
      else if (balls[i].x > 63 - balls[i].radius) { balls[i].x = 63 - balls[i].radius; balls[i].vx = -balls[i].vx * currentRestitution; }

      if (balls[i].y < balls[i].radius) { balls[i].y = balls[i].radius; balls[i].vy = -balls[i].vy * currentRestitution; }
      else if (balls[i].y > ballFloor - balls[i].radius) { balls[i].y = ballFloor - balls[i].radius; balls[i].vy = -balls[i].vy * currentRestitution; }
    }

    for (int i = 0; i < NUM_BALLS; i++) {
      for (int j = i + 1; j < NUM_BALLS; j++) {
        float dx = balls[j].x - balls[i].x; float dy = balls[j].y - balls[i].y;
        float distance = sqrt(dx * dx + dy * dy); float minDist = balls[i].radius + balls[j].radius;

        if (distance < minDist) {
          if (distance == 0.0f) { dx = 1.0f; dy = 0.0f; distance = 1.0f; }
          float overlap = minDist - distance; float nx = dx / distance; float ny = dy / distance;

          balls[i].x -= nx * (overlap * 0.5f); balls[i].y -= ny * (overlap * 0.5f);
          balls[j].x += nx * (overlap * 0.5f); balls[j].y += ny * (overlap * 0.5f);

          float rvx = balls[j].vx - balls[i].vx; float rvy = balls[j].vy - balls[i].vy;
          float velAlongNormal = rvx * nx + rvy * ny;

          if (velAlongNormal < 0) {
            float m1 = balls[i].mass; float m2 = balls[j].mass;
            float impulse = -(1.0f + currentRestitution) * velAlongNormal / (1.0f / m1 + 1.0f / m2);
            balls[i].vx -= (impulse / m1) * nx; balls[i].vy -= (impulse / m1) * ny;
            balls[j].vx += (impulse / m2) * nx; balls[j].vy += (impulse / m2) * ny;

            float tx = -ny; float ty = nx;
            float velAlongTangent = rvx * tx + rvy * ty;
            balls[i].vx += velAlongTangent * tx * 0.15f; balls[i].vy += velAlongTangent * ty * 0.15f;
            balls[j].vx -= velAlongTangent * tx * 0.15f; balls[j].vy -= velAlongTangent * ty * 0.15f;
          }
        }
      }
    }
    // Pair separation can push an outer ball through a wall.
    for(auto &b:balls){
      b.x=max(b.radius,min(63.f-b.radius,b.x));
      b.y=max(b.radius,min(float(ballFloor)-b.radius,b.y));
    }
}

void loopDoom() {
  if(!doomRunning)return;
  if(arena::choosing){
    if(bp(2)||bp(3))arena::foundry=!arena::foundry;
    if(bp(4)){doomInit();doomLastFrameTime-=34;}
    return;
  }
  if(paused){
    if(bp(4)){
      paused=false;
      arenaArrows.reset();
      wave_start_time+=uint32_t(millis())-mapOpenedAt;
      doomLastFrameTime=millis()-33;
    }
    return;
  }
  if(player.health>0){
    arenaArrows.scan();
    if(btnState[0] && btnState[1] && !(arenaArrows.blocked&3)){
      paused=true;mapOpenedAt=millis();
      arenaAction=false;
      return;
    }
    if(bp(4) && player.ammo>0)arenaAction=true;
  }
  if (doomRunning && player.health<=0 && bp(4)) {
    saveScore(16,hiDoom,current_wave);
    doomInit();
  }
}

void loopNotes() {
  const bool moving=bp(0)||bp(1)||bp(2)||bp(3);
  if(moving || bp(4))noteSaveError=false;
  if (nSt == N_LIST) {
    int activeCount=noteCount();
    if(bp(0) || bp(1)){
      if(bp(0) && nSel>0)--nSel;
      else if(bp(1) && nSel<min(activeCount,MAX_NOTES-1))++nSel;
      return;
    }
    if (bp(3) && nSel<activeCount) {
      draft=notes[nSel];
      draft.isTicked=!draft.isTicked;
      saveNote(draft);
      return;
    }
    if (bp(4) && !moving) {
      if (nSel == activeCount) {
        draft = Note{};
        nKbdBuf[0] = 0; nKbdX = 0; nKbdY = 0; nSt = N_EDIT_TITLE;
      } else { nActSel = 0; nSt = N_ACTION; }
    }
  }
  else if (nSt == N_ACTION) {
    if (bp(0) && nActSel>0)--nActSel;
    if (bp(1) && nActSel<4)++nActSel;
    if (bp(2)) nSt=N_LIST;
    if(moving)return;
    if (bp(4)) {
      draft = notes[nSel];
      if (nActSel == 0) { strcpy(nKbdBuf, draft.text); nKbdX = 0; nKbdY = 0; nSt = N_EDIT_TEXT; }
      else if (nActSel == 1) { strcpy(nKbdBuf, draft.title); nKbdX = 0; nKbdY = 0; nSt = N_EDIT_TITLE; }
      else if (nActSel == 2) { nSt = N_LOOK; }
      else if (nActSel == 3) { nActSel = 0; nSt = N_DEL; }
      else if (nActSel == 4) { draft.isTicked=!draft.isTicked; saveNote(draft); }
    }
  }
  else if (nSt == N_LOOK) {
    if (bp(2) || bp(4)) { nSt = N_ACTION; }
  }
  else if (nSt == N_DEL) {
    // A direction and an OK release in one poll cannot confirm a new choice.
    if(bp(2))nActSel=0;
    else if(bp(3))nActSel=1;
    if(bp(4) && !moving){
      if(!nActSel)nSt=N_LIST;
      else if(!saveNote(Note{}))nActSel=0;
    }
  }
  else if (nSt == N_EDIT_TITLE || nSt == N_EDIT_TEXT) {
    if (bp(0)) nKbdY = (nKbdY + 7) % 8; if (bp(1)) nKbdY = (nKbdY + 1) % 8;
    if (bp(2)) nKbdX = (nKbdX + 4) % 5; if (bp(3)) nKbdX = (nKbdX + 1) % 5;
    if (bp(4) && !moving) {
      char c = N_KBD_LAYOUT[nKbdY][nKbdX];
      int len = strlen(nKbdBuf);
      if (c == 'V') {
        if (nSt == N_EDIT_TITLE) {
          strcpy(draft.title,noteName(nKbdBuf));
          if (draft.inUse)saveNote(draft);
          else {
            nKbdBuf[0] = 0;
            nKbdX = nKbdY = 0;
            nSt = N_EDIT_TEXT;
          }
        } else {
          strcpy(draft.text, nKbdBuf);
          draft.inUse = true;
          saveNote(draft);
        }
      } else if (c == 'X') { nSt = N_LIST; }
      else if (c == '<') { if (len > 0) nKbdBuf[len - 1] = '\0'; }
      else if (len < noteLimit()) { nKbdBuf[len] = (c == '_') ? ' ' : c; nKbdBuf[len + 1] = '\0'; }
    }
  }
}

void loopMath() {
  if(mgSt!=MG_PLAY){
    if(bp(4))mathInit();
    return;
  }
  mathTimedOut=uint32_t(millis()-mgStartTime)>=15000;
  if(!mathTimedOut){
    if(bp(0) && mgSel>0)--mgSel;
    if(bp(1) && mgSel<3)++mgSel;
    if(!bp(4))return;
  }
  if(attempts<INT_MAX)++attempts;
  if(!mathTimedOut && mgOpts[mgSel]==mgAns){
    if(correct<INT_MAX)++correct;
    if(mgLevel<INT_MAX)++mgLevel;
    mathGenerate();
  }else{
    mgSt=MG_OVER;
    saveScore(20,hiMath,mgLevel);
  }
}

// A portrait scanline occupies one bit in each of eight SSD1306 pages.
// Keep the composed frame on reversal, including the previous theme.
byte sent[1024];
bool firstFrame=true, pageMoving=false;
int pageIdentity(){
  if(!targetCameraX)return info?3:settingsOpen?2:menuPage;
  switch(activeApp){
    case M_TIME:return clockPage==0 && digital?9:10+clockPage;
    case M_NOTES:return 20+nSt;
    case M_ADXL:return 40+adxlSt;
    case M_WIFI:return 60+wSt;
    case M_CALC:return 80+(historyPos>=0);
    case M_MATH:return 82+mgSt;
    case M_DOOM:return 110+(arena::choosing?0:paused?1:player.health<=0?2:3);
    case M_SNAKE:return 86+(snakeReady?0:snkDead?2:paused?3:1);
    case M_TETRIS:return 90+(tDead?2:paused?1:0);
    case M_RACER:return 94+(startingRace?0:rGameOver?2:paused?3:1);
    default:return 100+int(activeApp);
  }
}
// Bind OK and held arrows to the page where each press began. A timeout,
// a scan completing, or a rolling press must never confirm the new screen.
void routeButtons(uint32_t now){
  static uint32_t repeatAt[4];
  static int source[5]={-1,-1,-1,-1,-1};
  const int page=pageIdentity();
  bool repeatNav=!targetCameraX || activeApp==M_CALC ||
    (activeApp==M_WIFI && (wSt==W_LIST || wSt==W_KEYBOARD)) ||
    (activeApp==M_NOTES && nSt!=N_DEL);
  bool cursor=!targetCameraX || activeApp==M_CALC || activeApp==M_MATH ||
    activeApp==M_WIFI || activeApp==M_TIME || activeApp==M_NOTES ||
    (activeApp==M_ADXL && adxlSt==ADXL_MENU) ||
    (activeApp==M_DOOM && arena::choosing);
  if(btnJustPressed[4])source[4]=page;
  bool pressed=btnJustPressed[4];
  for(byte i=0;i<4;i++){
    bool shortcut=i>=2 && (!targetCameraX ||
      (activeApp==M_NOTES && nSt!=N_EDIT_TITLE && nSt!=N_EDIT_TEXT) ||
      (activeApp==M_WIFI && wSt==W_LIST));
    if(btnJustPressed[i]){
      source[i]=page;
      repeatAt[i]=now+360;
      if(cursor && (btnState[4] || btnJustReleased[4]))source[4]=-1;
    }else if(btnState[i] && repeatNav && !shortcut && source[i]==page &&
             !btnState[4] && !btnJustReleased[4] && !btnState[i^1] &&
             int32_t(now-repeatAt[i])>=0){
      btnJustPressed[i]=true;
      repeatAt[i]=now+126;
    }
    pressed|=btnJustPressed[i];
  }
  // Equal-time opposites cancel. In a rolling reversal only the new edge
  // counts, and the original direction cannot start repeating by itself.
  for(byte i=0;i<4;i+=2){
    if(!btnState[i] || !btnState[i+1])continue;
    if(btnJustPressed[i]==btnJustPressed[i+1]){
      if(btnJustPressed[i])source[i]=source[i+1]=-1;
      btnJustPressed[i]=btnJustPressed[i+1]=false;
    }else source[btnJustPressed[i]?i+1:i]=-1;
  }
  if(btnJustReleased[4] && source[4]!=page)btnJustReleased[4]=false;
  if(selLongTriggeredNow)memset(btnJustPressed,0,sizeof(btnJustPressed));
  // On the next input, finish revealing the page before moving its cursor.
  if(pressed){
    pageMoving=false;
    cameraX=targetCameraX;
  }
}
void composePage(bool landscape){
  static byte previous[1024];
  static int last=-1;
  static uint32_t began=0;
  static bool reverse=false;
  int id=pageIdentity();
  bool game=targetCameraX && (activeApp==M_RACER || activeApp==M_SNAKE ||
                             activeApp==M_TETRIS || activeApp==M_MATH);
  if(firstFrame || !motion || game || landscape || cameraX!=targetCameraX){
    pageMoving=false;
  }else if(last!=id){
    memcpy(previous,sent,sizeof(previous));
    began=millis();reverse=id<last;pageMoving=true;
  }
  last=id;
  if(!pageMoving)return;
  uint32_t elapsed=uint32_t(millis())-began;
  if(elapsed>=168){pageMoving=false;return;}
  if(!elapsed){memcpy(display_buf,previous,sizeof(previous));return;}
  unsigned left=168-elapsed;
  unsigned remaining=1+63*left*left/(168*168);
  for(int y=0;y<128;y++){
    uint64_t oldLine=0,newLine=0;
    for(int i=7;i>=0;i--){
      oldLine=(oldLine<<8)|previous[y+128*i];
      newLine=(newLine<<8)|display_buf[y+128*i];
    }
    uint64_t line=reverse ? (oldLine>>(64-remaining))|(newLine<<remaining)
                          : (oldLine<<(64-remaining))|(newLine>>remaining);
    for(int i=0;i<8;i++,line>>=8)display_buf[y+i*128]=byte(line);
  }
}

uint32_t lastRender = 0;

void setup() {
  setCpuFrequencyMhz(160);
  Serial.begin(115200);
  server.on("/", HTTP_GET, handleRoot);
  server.on("/set", HTTP_POST, handleSetTime);
  sntp_set_time_sync_notification_cb([](struct timeval*) { wifiTimeSynced = true; });
  Wire.begin(8, 9);
  Wire.setClock(400000);

  for (byte i=0; i<5; i++) pinMode(PINS[i], INPUT_PULLUP);
#ifdef ARDUINO_ARCH_ESP32
  for(uintptr_t i=0;i<5;i++)
    attachInterruptArg(PINS[i],latchButton,reinterpret_cast<void*>(i),FALLING);
#endif
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false)) {
    Serial.println("OLED init failed");
    while (true) delay(1000);
  }

  display_buf = display.getBuffer();
  display.setRotation(3);
  display.setTextWrap(false);

  haveStorage=EEPROM.begin(512);
  if (haveStorage) { loadScoresAndNotes(); loadPreferences(); }
  else Serial.println("EEPROM unavailable, changes will not persist");
  randomSeed(analogRead(2));

  adxlInit();
  bootAt=millis();
}

// Prefer a temporary header to an overlay on the active key or playfield.
// The smallest headers are nine rows, enough for a 5x7 label and its margins.
void drawNotice(bool landscape){
  if(!toastText)return;
  bool saved=!strcmp(toastText,"Saved");
  if(uint32_t(millis()-toastAt)>=1400 ||
     (saved && (!targetCameraX || activeApp!=M_NOTES || nSt!=N_LIST))){
    toastText=nullptr;
    return;
  }
  if(saved)return; // Shown beside the note count.
  int x=0,y=0,height=11;
  if(landscape){
    x=paused?64:32;height=12;
  }else if(!targetCameraX){
    if(settingsOpen)height=12;
  }else switch(activeApp){
    case M_NOTES:
      height=nSt==N_LIST?15:nSt==N_DEL?14:9;
      break;
    case M_CALC:
      height=historyPos<0?9:11;
      break;
    case M_MATH:height=14;break;
    case M_RACER:height=18;break;
    case M_SNAKE:height=10;break;
    case M_ADXL:
      if(adxlSt==ADXL_BALLS && sensorReady){y=118;height=10;}
      else height=12;
      break;
    case M_BLE:height=12;break;
    default:break;
  }
  display.fillRect(x,y,64,height,BLACK);
  ui::center(x,y+(height-7)/2,toastText);
  display.fillRect(x,y,64,height,SSD1306_INVERSE);
}

void applyPalette(bool landscape){
  if(theme && !landscape)
    for(int i=0;i<1024;i++)display_buf[i]^=255;
}

void loop() {
  updateClock();
  serviceClock();
  if(isWifiApStarted) server.handleClient();
  updateButtons();
  routeButtons(millis());
  for (byte i=0; i<5; ++i) if (btnState[i]) lastActivity=millis();
  static bool dimmed=false;
  bool idle=autoDim && targetCameraX==0 && (uint32_t)millis()-lastActivity>=60000;
  if (dimmed!=(idle || lowLight)) {
    dimmed=idle || lowLight;
    display.dim(dimmed);
  }
  delay(1); // Yield to FreeRTOS between input polls.

  if (selLongTriggeredNow) {
    display.invertDisplay(false);
    if (targetCameraX == 0) {
      info=false; settingsOpen = !settingsOpen;
      settingRow = 0;
    }
    else if (targetCameraX > 0) {
       if(activeApp==M_BLE){
         mouseReport(0,0,0,0);
         resetMouse();
       }
       if (activeApp == M_DOOM) {
           display.setRotation(3);
           doomRunning=false;invert_screen=false;
           paused=false;arenaAction=false;
           firstFrame=true;cameraX=0;
       }
       targetCameraX = 0;
       toastText=nullptr;
       if (activeApp == M_WIFI) {
         if (isWifiApStarted) {
           server.stop();
           WiFi.softAPdisconnect(true);
           isWifiApStarted = false;
         }
         memset(setupPassword,0,sizeof(setupPassword));
         if (wSt == W_CONNECTING) WiFi.disconnect();
         WiFi.scanDelete();
         memset(wPwd, 0, sizeof(wPwd));
         for (int i=0; i<12; i++) wNet[i].ssid = "";
         wCt = 0; wSel = 0; wSt = W_START_SCAN;
       }
    }
  }

  if (targetCameraX == 0) { loopMenu(); }
  else if (targetCameraX == 64) {
    switch (activeApp) {
      case M_TIME: loopTime(); break; case M_CALC: loopCalc(); break; case M_RACER: loopRacer(); break;
      case M_WIFI: loopWifi(); break; case M_TETRIS: loopTetris(); break;
      case M_SNAKE: loopSnake(); break; case M_BLE: loopBLE(); break;
      case M_ADXL: loopADXL(); break;
      case M_DOOM: loopDoom(); break;
      case M_NOTES: loopNotes(); break; case M_MATH: loopMath(); break;
    }
  }

  // Budget 23+ ms per SSD1306 transfer at 400 kHz. Leave time for input.
  bool resting=!targetCameraX && !cameraX && !slide && !pageMoving &&
               !toastText && !settingsOpen && uint32_t(millis()-bootAt)>800 &&
               uint32_t(millis()-lastActivity)>500;
  if (uint32_t(millis()-lastRender) >= (idle?200u:resting?100u:28u)) {
    lastRender = millis();
    updateAnimations();
    if (targetCameraX == 64 && cameraX > 59.0) {
      if (activeApp == M_RACER && !rGameOver && !paused && !startingRace) updateRacer();
      if (activeApp == M_ADXL && adxlSt == ADXL_BALLS) updateBalls();
    }

    bool isDoomFull = (activeApp == M_DOOM && targetCameraX && cameraX == 64);

    if (!isDoomFull) display.clearDisplay();

    if (cameraX < 64.0) drawMenu(-(int)cameraX);

    if (cameraX > 0.0) {
      int aOx = 64 - (int)cameraX;
      switch (activeApp) {
        case M_TIME: drawTime(aOx); break; case M_CALC: drawCalc(aOx); break; case M_RACER: drawRacer(aOx); break;
        case M_WIFI: drawWifi(aOx); break; case M_TETRIS: drawTetris(aOx); break;
        case M_SNAKE: drawSnake(aOx); break; case M_BLE: drawBLE(aOx); break;
        case M_ADXL: drawADXL(aOx); break;
        case M_NOTES: drawNotes(aOx); break; case M_MATH: drawMath(aOx); break;
        case M_DOOM:
          display.setRotation(0);
          runDoomFrame();
          break;
      }
    }
    if(btnState[4] && !selLongFired && !isDoomFull){
      uint32_t progress=millis()-btnPressTime[4];
      if(progress>160){
        display.fillRect(0,126,64,2,BLACK);
        display.fillRect(0,126,min(64,int(progress-160)*64/440),2,WHITE);
      }
    }
    uint32_t age=uint32_t(millis())-bootAt;
    if(motion && age<640 && !lastActivity && !targetCameraX && !settingsOpen){
      display.clearDisplay();
      const char* name="TRXN";
      for(int i=0;i<4;i++){
        int travel=constrain(220-int(age)+i*65,0,220);
        int y=54+travel*travel/1800;
        calcui::stamp(4+i*15,y,ui::caps[name[i]-'A'],5,7,2);
      }
      ui::meter(0,81,age,640);
    }
    drawNotice(isDoomFull);
    applyPalette(isDoomFull);
    composePage(isDoomFull);
    if(firstFrame || memcmp(sent,display_buf,sizeof(sent))){
      display.display();
      memcpy(sent,display_buf,sizeof(sent));
      firstFrame=false;
    }
  }
}
