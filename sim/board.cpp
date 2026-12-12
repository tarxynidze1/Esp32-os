#include "../tests/hardware.h"
#include "../Esp32os.ino"

extern "C" {
void initBoard(int h,int m,int s){
  WiFi.result=3;
  WiFi.link=0;
  setup();
  hr=h; mn=m; sc=s;
}
int frame(int elapsed,int buttons,int ax,int ay,int connected,int sensor){
  tick+=elapsed;
  Wire.count=sensor?6:0;
  gpioPressed=0;
  for(int i=0;i<5;i++) if(buttons & (1<<i)) gpioPressed|=1u<<PINS[i];
  int16_t axes[3]={(int16_t)ax,(int16_t)ay,256};
  memcpy(Wire.data,axes,6);
  isBleConnected=isBleStarted && connected;
  loop();
  return display.getRotation() | (display.inverse ? 4 : 0) | (display.dimmed ? 8 : 0);
}
uint8_t* pixels(){return display.getBuffer();}
int currentApp(){return targetCameraX==0 ? (settingsOpen ? -2 : -1) : (int)activeApp;}
}

#ifdef PROOF
#include "proof.inc"
#endif
