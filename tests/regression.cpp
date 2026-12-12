#include "hardware.h"
#include "../Esp32os.ino"

void keys(const char* sequence) {
  while (*sequence) cKey(*sequence++);
}

int main() {
  setup();
  keys("1.52<+2.5=");
  assert(!strcmp(dv,"4"));
  keys("Cf9R");
  assert(cEng && cMaxRows==6 && !strcmp(dv,"3"));
  keys("C1=2+9R=");
  assert(cEng && !strcmp(dv, "5"));
  keys("C8/0+");
  assert(!oper && !strcmp(dv, "ERR"));
  keys("C999999999999*999999999999=");
  assert(atof(dv) > 9e23);
  keys("^^^^");
  assert(!strcmp(dv, "ERR"));

  assert(clockField("00",24)==0 && clockField("24",24)==-1);
  assert(clockField("",60)==-1 && clockField("4a",60)==-1);
  handleSetTime();
  assert(server.code==403);
  isWifiApStarted=true;
  tick=UINT32_MAX-500;
  handleSetTime();
  assert(server.code==200 && hr==23 && mn==59 && sc==59);
  tick+=3500;
  updateClock();
  assert(hr==0 && mn==0 && sc==2);
  tick+=500;
  updateClock();
  assert(sc==3);

  wSt=W_SCANNING;
  WiFi.result=WIFI_SCAN_FAILED;
  loopWifi();
  assert(wSt==W_FAILED);
  btnJustReleased[4]=true;
  wSt=W_LIST; wCt=0;
  loopWifi();
  assert(wSt==W_START_SCAN);
  wSt=W_KEYBOARD;
  for (int i=0; i<80; ++i) loopWifi();
  assert(strlen(wPwd)==63);
  for(int c=32;c<127;++c) assert(strchr(wifiKeys,c));
  wNet[0].ssid="test";
  vkR=3; vkC=2;
  loopWifi();
  btnJustReleased[4]=false;
  loopWifi(); loopWifi();
  assert(wSt==W_CONNECTED && syncRequests==1 && !wifiTimeSynced);

  BLECharacteristic mouse;
  input=&mouse; isBleConnected=true;
  Wire.data[1]=1; Wire.data[3]=1;
  tick+=10; loopBLE();
  assert((int8_t)mouse.report[1]==-127 && mouse.report[2]==127);
  Wire.count=3;
  tick+=10; loopBLE();
  assert(!mouse.report[1] && !mouse.report[2]);

  btnJustReleased[4]=true;
  notesInit(); loopNotes();
  strcpy(nKbdBuf,"title");
  nKbdY=7; nKbdX=3; loopNotes();
  strcpy(nKbdBuf,"body");
  nKbdY=7; nKbdX=3; loopNotes();
  memset(notes,0,sizeof(notes)); loadScoresAndNotes();
  assert(notes[0].inUse && !strcmp(notes[0].text,"body"));
  nSt=N_DEL; nActSel=1; loopNotes();
  loopNotes(); nKbdY=7; nKbdX=3; loopNotes();
  assert(nSt==N_EDIT_TEXT && !nKbdBuf[0]);
  nKbdY=7; nKbdX=4; loopNotes();
  assert(!notes[0].inUse && !notes[0].title[0]);
  btnJustReleased[4]=false;

  // Simulate a gap followed by a damaged, unterminated record.
  Note damaged;
  memset(&damaged, 'x', sizeof(damaged));
  damaged.inUse=true;
  damaged.isTicked=false;
  EEPROM.put(30+sizeof(Note),damaged);
  loadScoresAndNotes();
  assert(notes[0].inUse && strlen(notes[0].title)==11 && strlen(notes[0].text)==31);
  assert(!notes[1].inUse);

  snakeInit();
  btnJustPressed[2]=true; loopSnake();
  btnJustPressed[2]=false; btnJustPressed[1]=true;
  snkFX=6; snkFY=15; tick+=300; loopSnake();
  assert(!snkDead && snkLen==5 && snkScore==1);
  for(int i=0;i<snkLen;i++) assert(snkFX!=snk[i].x || snkFY!=snk[i].y);
  btnJustPressed[1]=false;
  doomInit();
  num_entities=0;
  spawnEntity(E_ENEMY,player.x+2,player.y);
  entity[0].health=0; entity[0].state=S_DEAD;
  tick+=40; runDoomFrame();
  spawnWave(100);
  tick+=3100; current_wave=100; updateEntities();
  assert(enemies_spawned && num_entities<=MAX_ENTITIES);
  btnJustReleased[4]=true;
  clockPage=1;
  loopTime();
  tick+=1234; loopTime();
  assert(!stopRunning && stopwatchMs()==1234);
  motion=false; lowLight=true; savePreferences();
  motion=true; lowLight=false; loadPreferences();
  assert(!motion && lowLight && EEPROM.read(500)==0x47);
  motion=true; lowLight=false;
  racerInit(); loopRacer();
  assert(paused);
  loopRacer();
  assert(!paused);
  btnJustReleased[4]=false;
  btnState[3]=true; tick+=32; updateRacer(); btnState[3]=false;
  assert(rX>27);
  tetrisInit();
  byte expected=tNext; tSpawn(); assert(tTy==expected);
  // Exercise transitions and rendering for the apps without a live BLE stack.
  for (int app=0; app<NUM_APPS; ++app) {
    if (app==M_BLE) continue; // No real BLE stack on the host.
    cameraX=targetCameraX=0;
    for (byte group=0; group<2; ++group) for (byte row=0; row<6; ++row)
      if (pages[group][row]==app) {menuPage=group; menuRow[group]=row;}
    btnJustReleased[4]=true; loopMenu();
    btnJustReleased[4]=false;
    for(int i=0; i<120; ++i){ tick+=38; loop(); }
    assert(cameraX==64 && activeApp==app);
    display.setRotation(3);
  }
  puts("Regression tests passed");
}
