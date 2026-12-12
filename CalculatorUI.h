#pragma once
#include "PocketUI.h"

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

// Draw the moving fill over the legends first, then outline every key.
// This keeps a continuous silhouette even on the selected key's corners.
inline void keycaps(int ox,int rows,int x,int y,bool pressed){
  if(pressed)display.fillRoundRect(ox+x+1,y+1,size-2,size-2,2,SSD1306_INVERSE);
  else ui::focus(ox+x,y,size,size);
  for(int r=0;r<rows;r++)for(int c=0;c<4;c++){
    int left=keyX(c), up=keyY(r,rows==6);
    if(pressed && x==left && y==up)continue;
    display.drawRoundRect(ox+left,up,size,size,3,SSD1306_WHITE);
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
    int phase=(millis()/400)%(travel*2+6);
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
  readout(ox+62,bottom-2,s,true);
}

inline void badge(int x,int y,bool science){
  static const uint16_t mode[2][5] PROGMEM={
    {0x7247,0x4544,0x4744,0x4544,0x7577},
    {0x626,0x555,0x675,0x555,0x556}
  };
  stamp(x,y,mode[science],science?11:15,5);
}

inline void recall(int x,int y){
  static const byte clock[] PROGMEM={0x1c,0x22,0x49,0x4d,0x41,0x22,0x1c};
  stamp(x,y,clock,7,7);
}
}
