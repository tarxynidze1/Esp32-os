#pragma once
#include <Adafruit_SSD1306.h>

// Shared drawing primitives for the 64 x 128 portrait viewport.
extern Adafruit_SSD1306 display;
namespace ui {
inline void text(int x, int y, const String& s) {
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(x, y);
  display.print(s);
}

inline void center(int ox, int y, const String& s) {
  text(ox + (64 - 6 * (int)s.length()) / 2, y, s);
}

// Invert the finished pixels so text stays legible while the cursor slides.
inline void focus(int x, int y, int w, int h) {
  display.fillRoundRect(x, y, w, h, 3, SSD1306_INVERSE);
}

inline void title(int ox, const String& s) {
  center(ox, 3, s);
  display.fillRoundRect(ox+2,13,16,2,1,SSD1306_WHITE);
  for(int x=21;x<63;x+=3) display.drawPixel(ox+x,14,SSD1306_WHITE);
}

inline void tab(int ox, int y, const String& label) {
  center(ox, y, label);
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

inline String ticker(String s, int width) {
  if ((int)s.length() <= width) return s;
  s += "   ";
  int start = (millis()/380) % s.length();
  String shifted = s.substring(start) + s.substring(0,start);
  return shifted.substring(0,width);
}

inline void meter(int ox, int y, int value, int total) {
  int fill=60*constrain(value,0,total)/total;
  for(int i=0;i<60;i+=3){
    int h=i<fill ? 5 : 1;
    display.fillRect(ox+2+i,y+(5-h)/2,2,h,SSD1306_WHITE);
  }
}
}
