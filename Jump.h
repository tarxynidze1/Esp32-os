#pragma once
namespace jump {
struct Ledge { float x,y; };
Ledge ledges[7];
float x,y,vx,vy,climb;
int best;
bool lost;
uint32_t last;
inline void reset(){
  x=32; y=104; vx=0; vy=-144; climb=0;
  lost=paused=false; last=millis();
  for(int i=0;i<7;i++) ledges[i]={float(i?random(9,55):32),float(108-i*17)};
}
inline void step(){
  uint32_t now=millis();
  if(bp(4)){
    if(lost) reset();
    else paused=!paused;
    last=now;
  }
  if(lost||paused||now-last<12) return;
  float dt=min(uint32_t(48),now-last)*.001f;
  last=now;
  vx+=(95*(btnState[3]-btnState[2])-vx)*dt*16;
  x+=vx*dt;
  if(x<0)x+=64;
  if(x>=64)x-=64;
  float before=y;
  vy+=320*dt;
  y+=vy*dt;
  for(auto &p:ledges){
    if(vy>0 && before<=p.y && y>=p.y && fabsf(p.x-x)<11){
      y=p.y; vy=-144; break;
    }
  }
  if(y<55){
    float delta=55-y;
    climb+=delta; y=55;
    for(auto &p:ledges){
      p.y+=delta;
      if(p.y>130){p.y-=119; p.x=random(9,55);}
    }
  }
  if(y>137){ lost=true; saveScore(324,best,int(climb/10)); }
}
inline void draw(int ox){
  for(int i=0;i<32;i++)
    display.drawPixel(ox+(i*19)%64,14+(i*37+int(climb/3))%114,WHITE);
  for(auto p:ledges){
    display.fillRoundRect(ox+int(p.x)-8,int(p.y),17,3,1,WHITE);
    display.drawLine(ox+p.x-5,p.y+4,ox+p.x+5,p.y+4,WHITE);
  }
  for(int dx=-64;dx<=64;dx+=64){
    int a=ox+int(x)+dx,b=int(y)-9;
    if(a<ox-5||a>ox+68)continue;
    display.fillRoundRect(a-5,b,11,8,3,WHITE);
    display.fillRoundRect(a-3+(vx>0)-(vx<0),b+2,7,3,1,BLACK);
    for(int s:{-1,1}){
      display.drawPixel(a+s+(vx>0)-(vx<0),b+3,WHITE);
      display.drawLine(a+s*2,b+7,a+s*4,b+(vy<0?9:7),WHITE);
    }
  }
  display.fillRect(ox,0,64,14,BLACK);
  ui::score(ox,int(climb/10),best);
  if(lost||paused)ui::dialog(ox,lost?"FALL":"PAUSED",int(climb/10),lost?"Retry":"Resume");
}
}
