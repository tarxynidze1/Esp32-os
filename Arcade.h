#pragma once
#include "CalculatorUI.h"
#include "Orbit.h"

namespace arcade {
// Bitmaps in road order, from the horizon towards the driver.
const byte distant[] PROGMEM={0x70,0xf8,0x88};
const byte middle[] PROGMEM={
  0x3e,0x00,0x63,0x00,0xff,0x80,0x9c,0x80,0xff,0x80,0x41,0x00
};
const byte close[] PROGMEM={
  0x1f,0xc0,0x30,0x60,0x60,0x30,0xff,0xf8,0x8f,0x88,
  0xff,0xf8,0x60,0x30,0x7f,0xf0,0x60,0x30
};
const byte coupe[] PROGMEM={
  0x0f,0xf0,0x18,0x18,0x32,0x0c,0x64,0x06,0xff,0xff,0x7f,0xfe,
  0xff,0xff,0x80,0x01,0xb6,0x6d,0x80,0x01,0xff,0xff,0x73,0xce,
  0x7f,0xfe,0x60,0x06,0x60,0x06
};

inline int trafficY(float depth){return 37+int(depth*0.68f);}
inline int trafficX(int carX,int y){
  int scale=min(76,10+(y-37)*66/74);
  return 32+(carX-27)*scale/76;
}
inline void traffic(int ox,int carX,float depth){
  int y=trafficY(depth);
  int x=ox+trafficX(carX,y);
  int w=y<56?5:y<83?9:13;
  int h=y<56?3:y<83?6:9;
  display.fillRect(x-w/2-1,y-1,w+2,h+2,SSD1306_BLACK);
  display.drawBitmap(x-w/2,y,y<56?distant:y<83?middle:close,w,h,SSD1306_WHITE);
}

inline void road(int ox,int offset){
  // Two ridges and a striped setting sun.
  display.fillCircle(ox+44,25,9,SSD1306_WHITE);
  for(int y=24;y<34;y+=3)display.drawLine(ox+35,y,ox+53,y,SSD1306_BLACK);
  const byte ridge[][2]={{0,28},{6,31},{16,21},{27,32},{33,26},{40,33},{52,28},{57,31},{63,25}};
  for(int i=1;i<9;i++){
    int x0=ridge[i-1][0],y0=ridge[i-1][1],x1=ridge[i][0],y1=ridge[i][1];
    for(int x=x0;x<x1;x++){
      int y=y0+(y1-y0)*(x-x0)/(x1-x0);
      display.drawLine(ox+x,y,ox+x,36,SSD1306_BLACK);
      display.drawPixel(ox+x,y,SSD1306_WHITE);
    }
  }
  display.drawLine(ox+16,23,ox+11,31,SSD1306_WHITE);
  display.drawLine(ox+33,28,ox+30,33,SSD1306_WHITE);
  display.drawLine(ox,36,ox+63,36,SSD1306_WHITE);
  for(int d:{-1,1}){
    display.drawLine(ox+32+d*3,37,ox+32+d*32,127,SSD1306_WHITE);
    // Markings grow and move faster as they approach the bottom edge.
    for(int i=offset;i<120;i+=24){
      int y=37+i*i/160;
      int span=max(1,i/9);
      int x=ox+32+d*(1+(y-37)/9);
      display.drawLine(x,y,x+d*(span/9),min(127,y+span),SSD1306_WHITE);
      if(i>48){
        int post=ox+32+d*(7+(y-37)/3);
        display.drawLine(post,y,post,y-span/2,SSD1306_WHITE);
        display.drawPixel(post+d,y-span/2,SSD1306_WHITE);
      }
    }
  }
}

inline void racerLogo(int ox){
  static const byte letters[5][7] PROGMEM={
    {30,17,17,30,20,18,17},{14,17,17,31,17,17,17},{15,16,16,16,16,16,15},
    {31,16,16,30,16,16,31},{30,17,17,30,20,18,17}
  };
  display.fillRect(ox+1,43,62,47,SSD1306_BLACK);
  for(int k=0;k<5;k++)for(int j=0;j<7;j++)for(int i=0;i<5;i++)
    if(letters[k][j]&(16>>i))display.fillRect(ox+1+k*12+2*i+(6-j)/2,48+j*2,2,2,SSD1306_WHITE);
  for(int i=0;i<20;i++)display.fillRect(ox+2+i*3,65+(i%2)*2,3,2,SSD1306_WHITE);
  ui::center(ox,77,"Start");
  ui::focus(ox+10,73,44,15);
}

const byte apple[] PROGMEM={0x0c,0x18,0x6c,0xfc,0xbc,0xfc,0x78};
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
enum Badge { FLAG, BRICKS, FRUIT, BOLT };
inline void score(int ox,Badge id,int value,int best){
  static const byte badges[4][8] PROGMEM={
    {0xff,0xb3,0xcd,0xcd,0xb3,0xff,0x80,0x80},
    {0,0x66,0x66,0,0x1e,0x1e,0x06,0x06},
    {0x0c,0x18,0x66,0xfe,0xbe,0xfe,0x7c,0x28},
    {0x0e,0x1c,0x38,0x7e,0x1c,0x18,0x30,0x20}
  };
  static const byte crown[]={0x10,0x92,0xba,0xfe,0x7c,0x7c,0,0x7c};
  display.drawBitmap(ox,3,badges[id],8,8,SSD1306_WHITE);
  display.drawBitmap(ox+(best<10?46:best<100?38:33),3,crown,8,8,SSD1306_WHITE);
  number(ox+(value<10?18:value<100?26:32),3,value);
  number(ox+63,3,best);
}

// A compact overlay leaves the horizon and the bottom of the field visible.
// Reuse each game's own mark on the final scorecard.
inline void panel(int ox,int id,int score,bool paused,const char* result="GAME OVER"){
  display.fillRoundRect(ox,34,64,69,6,SSD1306_BLACK);
  display.drawRoundRect(ox+2,36,60,65,5,SSD1306_WHITE);
  display.fillRect(ox+21,31,22,15,SSD1306_BLACK);
  if(paused){
    for(int x:{25,34})display.fillRoundRect(ox+x,33,5,12,1,SSD1306_WHITE);
  }else orbit::icon(ox+26,33,id);
  ui::center(ox,47,paused?"PAUSED":result);
  char buf[12];
  int len=snprintf(buf,sizeof(buf),"%d",score);
  int scale=len<=4?2:1;
  int x=ox+(64-(7*len-1)*scale)/2;
  for(int i=0;i<len;i++)
    calcui::stamp(x+i*7*scale,60,calcui::digits[buf[i]-'0'],6,8,scale);
  ui::text(ox+(paused?19:21),86,paused?"Resume":"Retry");
  static const byte replay[]={0x3c,0x42,0xc1,0xe1,0x01,0x42,0x3c};
  if(paused){
    for(int i=0;i<4;i++)display.drawLine(ox+10+i,86+i,ox+10+i,92-i,SSD1306_WHITE);
  }else display.drawBitmap(ox+10,86,replay,8,7,SSD1306_WHITE);
  ui::focus(ox+6,82,52,15);
}

inline void verdict(int x,int y,bool correct){
  static const byte icons[][8] PROGMEM={
    {0xc3,0xe7,0x7e,0x3c,0x3c,0x7e,0xe7,0xc3},
    {0x01,0x03,0x06,0x8c,0xd8,0x70,0x20,0}
  };
  display.drawBitmap(x,y,icons[correct],8,8,SSD1306_WHITE);
}

inline void equation(int ox,int cy,const String& text){
  int len=text.length();
  int scale=len<=5?2:1, pitch=scale==2?13:7;
  int width=(len-1)*pitch+8+(scale==2?2:0);
  int x=ox+(64-width)/2;
  for(int i=0;i<len;i++){
    char k=text[i];
    if(k>='0' && k<='9'){
      calcui::stamp(x,cy-4*scale,calcui::digits[k-'0'],6,8,scale);
      x+=pitch;
    }else{
      calcui::legend(x-(scale==2?2:3),cy-7,k=='x'?'*':k==':'?'/':k);
      x+=scale==2?10:9;
    }
  }
}
}
