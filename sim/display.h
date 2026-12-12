#pragma once
// Adapt Adafruit GFX's generic drawing code to a page-addressed SSD1306 buffer.
class __FlashStringHelper;
using boolean = bool;
struct Print {
  virtual size_t write(uint8_t) = 0;
  void print(const String& s){ for (char ch : s) write(ch); }
  void print(const char* s){while (*s) write(*s++);}
  void print(char ch){write(ch);}
  void print(int n){print(String(n));}
};
#include <Adafruit_GFX.cpp>

struct Adafruit_SSD1306 : Adafruit_GFX {
  byte buffer[1024]{};
  bool inverse=false, dimmed=false;
  Adafruit_SSD1306(int w,int h,void*,int,int,int):Adafruit_GFX(w,h){}
  bool begin(int,int,bool,bool){return true;}
  byte* getBuffer(){return buffer;}
  void clearDisplay(){memset(buffer,0,sizeof(buffer));}
  void display(){}
  void dim(bool value){dimmed=value;}
  void invertDisplay(bool value) override {inverse=value;}
  void drawPixel(int16_t x,int16_t y,uint16_t color) override {
    if (x<0 || x>=width() || y<0 || y>=height()) return;
    if (getRotation()==3) {int t=x; x=y; y=63-t;}
    byte &cell=buffer[x+128*(y/8)];
    byte mask=1<<(y%8);
    if (color==SSD1306_INVERSE) cell^=mask;
    else if(color==SSD1306_WHITE) cell|=mask;
    else cell&=~mask;
  }
};
