#include "../tests/hardware.h"
#include "../Esp32os.ino"

extern "C" {
uint8_t* stored(){return EEPROM.committed;}
void initBoard(int h,int m,int s){
  memcpy(EEPROM.data,EEPROM.committed,sizeof(EEPROM.data));
  WiFi.result=3;
  WiFi.link=0;
  setup();
  hr=h; mn=m; sc=s;
}
// A cancelled gesture (pointer loss, blur, hidden tab) is not an OK release.
void cancelInput(){
  gpioPressed=0;
  memset(btnState,0,sizeof(btnState));
  memset(btnJustPressed,0,sizeof(btnJustPressed));
  memset(btnJustReleased,0,sizeof(btnJustReleased));
  raceArrows.reset();arenaArrows.reset();arenaAction=false;
  resetMouse();
}
int frame(int elapsed,int buttons,int ax,int ay,int connected,int sensor,int scenario,int fault){
  static const char *const longNames[]={
    "TRXN_Test_Network_0123456789_AB1",
    "TRXN_Test_Network_0123456789_AB2",
    "Домашняя_сеть_01","Домашняя_сеть_02","Ёлка","Pocket Studio"
  };
  WiFi.names=scenario==1?longNames:nullptr;
  WiFi.result=scenario==1?6:scenario==2?0:scenario==3?WIFI_SCAN_FAILED:3;
  WiFi.joinBlocked=scenario==4;
  if(scenario==5 && wSt==W_CONNECTED)WiFi.disconnect();
  EEPROM.commitOK=!fault;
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
