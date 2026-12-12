#pragma once
#include "CalculatorUI.h"

// Both arenas share the original sprites, waves and player state.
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

// A repeating 256-column skyline. The moon moves more slowly than the roofs.
inline void sky(int heading,int horizon){
  int moon=((98+heading/2+16)&127)-16;
  display.fillCircle(moon,horizon-17,8,SSD1306_WHITE);
  display.fillCircle(moon-4,horizon-20,7,SSD1306_BLACK);
  for(int x=0;x<128;++x){
    int u=(x-heading)&255,tower=u/11;
    int top=horizon-3-((tower*29 ^ (tower>>1))%9);
    int column=u%11;
    if(column==2 && (tower&1))top-=5;
    if(column==3 && (tower&1))top-=4;
    if((u*37%31)==0)display.drawPixel(x,(u*17%12)+1,SSD1306_WHITE);
    for(int y=top;y<horizon;y++){
      bool edge=y==top || (column==0 && (tower&2));
      bool window=y>top+1 && column%3==2 && y%4==0;
      display.drawPixel(x,y,edge||window?SSD1306_WHITE:SSD1306_BLACK);
    }
  }
}

inline void title(){
  display.clearDisplay();
  display.invertDisplay(false);
  sky(26,30);
  display.fillRoundRect(27,1,74,29,5,SSD1306_BLACK);
  const byte type[4][9]={
    {124,126,103,99,99,99,103,126,124},
    {62,127,99,99,99,99,99,127,62},
    {62,127,99,99,99,99,99,127,62},
    {99,119,127,107,99,99,99,99,99}
  };
  for(int i=0;i<4;i++)calcui::stamp(33+16*i,6,type[i],7,9,2);
  display.drawLine(31,27,96,27,SSD1306_WHITE);
  ui::tab(32,35,foundry?"FOUNDRY":"CLASSIC");
  ui::center(32,51,"Start");
  ui::focus(39,47,50,15);
  for(int i=0;i<5;i++){
    display.drawLine(i*7,63,22+i*2,34,SSD1306_WHITE);
    display.drawLine(127-i*7,63,105-i*2,34,SSD1306_WHITE);
  }
}

// Perspective-correct floor. One division per row, then only integer
// additions across each scan line. World coordinates use 12 fraction bits.
inline void floorTiles(float px,float py,float dx,float dy,float cx,float cy,float bob){
  for(int y=32;y<56;y++){
    float s=(28.f+bob)*4096.f/(y-28);
    int u=int(px*4096+(dx-cx)*s),v=int(py*4096+(dy-cy)*s);
    int du=int(cx*s/64),dv=int(cy*s/64);
    int edgeX=max(85,abs(du)),edgeY=max(85,abs(dv));
    for(int x=0;x<128;x++,u+=du,v+=dv){
      // Offset the joints from the spawn point and sample both axes
      // at a width of approximately one pixel on each scan line.
      int a=(u+2048)&4095,b=(v+2048)&4095;
      bool joint=(a<edgeX && (b&1024)) || (b<edgeY && (a&1024));
      bool bolt=(a<270 && b<270);
      if(joint || bolt)
        display_buf[x+128*(y>>3)]|=1u<<(y&7);
    }
  }
}

const uint16_t panels[3][16] PROGMEM={
  {0xffff,0x8001,0xbffd,0xa005,0xa005,0xaff5,0xa005,0xaff5,
   0xa005,0xaff5,0xa005,0xaff5,0xa005,0xbffd,0x8001,0xffff},
  {0xffff,0x8001,0xbffd,0x9999,0x9999,0x9999,0x9999,0x9999,
   0x9999,0x9999,0x9999,0xbffd,0x8001,0xb6db,0xadb5,0xffff},
  {0xffff,0x0000,0x7f7f,0x7f7f,0x7f7f,0x0000,0xf7f7,0xf7f7,
   0xf7f7,0x0000,0x7f7f,0x7f7f,0x7f7f,0x0000,0xffff,0x0000}
};
inline void wall(int x,float distance,float impact,int side,int material,float bob){
  int u=int((impact-floorf(impact))*16);
  int height=int(56.f/distance);
  int start=28-height/2+int(bob/distance);
  int end=start+height;
  int advance=4096/max(1,height);
  int t=max(0,-start)*advance;
  for(int y=max(0,start);y<min(56,end);y++,t+=advance){
    bool rim=y==start || y==end-1;
    bool ink=height<9 ? (x%5==1 && y%2==0) :
       (panels[material][t>>8] & (0x8000>>u))!=0;
    if(side && ((x+y)&1))ink=false;
    byte &cell=display_buf[x+128*(y>>3)];
    if(ink||rim)cell|=1u<<(y&7);
    else cell&=~(1u<<(y&7));
  }
}

inline void hud(int health,int ammo,int wave){
  display.fillRect(0,55,128,9,SSD1306_BLACK);
  static const byte heart[]={0x6c,0xfe,0xfe,0xfe,0x7c,0x38,0x10};
  display.drawBitmap(1,57,heart,7,7,SSD1306_WHITE);
  ui::text(11,57,String(health));
  for(int i=0;i<10;i++)
    display.fillRect(31+i*2,health>i*10?58:62,1,health>i*10?5:1,SSD1306_WHITE);
  for(int i=0;i<3;i++)display.fillRect(57+i*3,58,2,6,SSD1306_WHITE);
  ui::text(68,57,String(min(ammo,9999)));
  ui::text(128-6*(1+int(String(min(wave,9999)).length())),57,"W"+String(min(wave,9999)));
}
}
