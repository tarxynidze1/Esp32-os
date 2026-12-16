#include "hardware.h"
#include "../Esp32os.ino"

void keys(const char* sequence) {
  while (*sequence) cKey(*sequence++);
}

#include "system.inc"
#include "journey.inc"
#include "notices.inc"
#include "arena.inc"
#include "adxl.inc"
#include "mouse.inc"
#include "math.inc"
#include "racer.inc"
#include "snake.inc"
#include "blocks.inc"
#include "wifi.inc"
#include "notes.inc"
#include "calculator.inc"
#include "clock.inc"

int main(int argc, char **argv) {
  setup();
  // Separate processes give every suite a fresh power-on state.
  if(argc==2){
    if(!strcmp(argv[1],"system"))testSystemReview();
    else if(!strcmp(argv[1],"clock"))testClockReview();
    else if(!strcmp(argv[1],"calculator"))testCalculatorReview();
    else if(!strcmp(argv[1],"notes"))testNotesReview();
    else if(!strcmp(argv[1],"wifi"))testWifiReview();
    else if(!strcmp(argv[1],"blocks"))testBlocksReview();
    else if(!strcmp(argv[1],"snake"))testSnakeReview();
    else if(!strcmp(argv[1],"racer"))testRacerReview();
    else if(!strcmp(argv[1],"math"))testMathReview();
    else if(!strcmp(argv[1],"mouse"))testMouseReview();
    else if(!strcmp(argv[1],"adxl"))testAdxlReview();
    else if(!strcmp(argv[1],"arena"))testArenaReview();
    else if(!strcmp(argv[1],"notices"))testNoticesReview();
    else if(!strcmp(argv[1],"journey"))testJourneyReview();
    else return 2;
    printf("Passed %s\n",argv[1]);
    return 0;
  }
  keys("1/3="); assert(fabs(atof(dv)-1.0/3)<1e-8);
  keys("C1/10000="); assert(atof(dv)==.0001);
  keys("C9nR"); assert(!strcmp(dv,"ERR") && !strcmp(calcError,"Domain")); keys("C");
  keys("1.52<+2.5=");
  assert(!strcmp(dv,"4"));
  keys("Cf9R");
  assert(cEng && cMaxRows==6 && !strcmp(dv,"3"));
  keys("C1=2+9R=");
  assert(cEng && !strcmp(dv, "5"));
  keys("C8/0+");
  assert(!strcmp(calcError,"Div zero"));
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
  tick+=6000;loopSnake();
  assert(snakeReady && !snkDead && snk[0].y==15);
  int startLength=snkLen;
  btnJustPressed[2]=true; loopSnake();
  btnJustPressed[2]=false; btnJustPressed[1]=true;
  snkFX=6; snkFY=15; tick+=300; loopSnake();
  assert(!snkDead && snkLen==startLength+1 && snkScore==2);
  for(int i=0;i<snkLen;i++) assert(snkFX!=snk[i].x || snkFY!=snk[i].y);
  btnJustPressed[1]=false;
  snkFX=5;snkFY=15;tick+=5100;loopSnake();
  assert(snkScore==3 && snkLen==startLength+2);
  arena::foundry=false;
  for(int y=0;y<32;y++)for(int x=0;x<32;x++)assert(getBlockAt(x,y)==level_map[y*32+x]);
  arena::choosing=true;doomRunning=true;
  btnJustPressed[3]=true;loopDoom();btnJustPressed[3]=false;
  assert(arena::foundry && getBlockAt(19,14)==E_WALL);
  btnJustReleased[4]=true;loopDoom();btnJustReleased[4]=false;
  assert(!arena::choosing && getBlockAt(int(player.x),int(player.y))==E_FLOOR);
  assert(arenaVisible(22.5,15.5));
  assert(!arenaVisible(22.5,12.5));
  assert(arenaVisible(16,16));
  for(int i=0;i<num_entities;i++)assert(getBlockAt(int(entity[i].x),int(entity[i].y))==E_FLOOR);
  btnState[0]=btnState[1]=true;loopDoom();
  assert(paused);uint32_t waveAt=wave_start_time;
  tick+=2000;btnState[0]=btnState[1]=false;btnJustReleased[4]=true;loopDoom();
  assert(!paused && wave_start_time-waveAt==2000);
  btnJustReleased[4]=false;doomRunning=false;
  num_entities=0;
  spawnEntity(E_ENEMY,player.x+2,player.y);
  entity[0].health=0; entity[0].state=S_DEAD;
  tick+=40; runDoomFrame();
  spawnWave(100);
  tick+=3100; current_wave=100; updateEntities();
  assert(enemies_spawned && num_entities<=MAX_ENTITIES);
  for(int i=0;i<80;i++){
    btnState[0]=(i%2)!=0;btnState[3]=(i%3)!=0;
    tick+=32;runDoomFrame();
    for(float z:zbuffer)assert(isfinite(z) && z>0);
    assert(getBlockAt(int(player.x),int(player.y))==E_FLOOR);
  }
  btnState[0]=btnState[3]=false;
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
  racerInit();rObs[0].y=99;rObs[0].x=27;tick+=32;updateRacer();
  assert(rGameOver);
  racerInit();rObs[0].y=99;rObs[0].x=9;tick+=32;updateRacer();
  assert(!rGameOver);
  rObs[0].y=128;tick+=32;updateRacer();
  assert(rScore==1 && rObs[0].y<0);
  tetrisInit();
  byte expected=tNext; tSpawn(); assert(tTy==expected);
  layout=1;savePreferences();layout=2;loadPreferences();assert(layout==1);
  EEPROM.put(322,byte(255)); loadPreferences();assert(layout==2);
  theme=1;digital=true;mouseSpeed=2;savePreferences();
  theme=0; digital=false; mouseSpeed=0;loadPreferences();
  assert(theme==1 && digital && mouseSpeed==2);
  assert(!strcmp(notes[0].title,"xxxxxxxxxxx"));
  clockPage=3;remainingMs=60000;tick=UINT32_MAX-399;
  btnJustReleased[4]=true;loopTime();tick+=800;loopTime();
  assert(!counting && remainingMs==59200);
  tick+=1000;loopTime();btnJustReleased[4]=false;
  tick+=59201;loop();assert(!counting && remainingMs==0);
  keys("C7*8=");
  assert(!strcmp(history[0].expression,"7*8") && !strcmp(history[0].result,"56"));
  keys("C1/0="); assert(!strcmp(history[0].result,"56"));
  keys("C48*12=");
  assert(resultEntry==0 && !strcmp(dv,"576"));
  keys("fR");
  assert(cEng && resultEntry==0 && !strcmp(dv,"24"));
  assert(!strcmp(history[0].expression,"v576") && !strcmp(history[1].result,"576"));
  keys("^");
  assert(!strcmp(history[0].expression,"24^") && !strcmp(dv,"576"));
  historyPos=0;
  btnJustPressed[0]=true;loopCalc();btnJustPressed[0]=false;
  assert(historyPos==1);
  btnJustReleased[4]=true;loopCalc();btnJustReleased[4]=false;
  assert(historyPos==-1 && !strcmp(dv,"24") && resultEntry==1);
  keys("C9nR");
  assert(!strcmp(dv,"ERR") && !strcmp(history[0].result,"576"));
  keys("C");
  assert(!cEng && resultEntry==-1 && !strcmp(dv,"0"));
  bagLeft=0;
  for(int bag=0;bag<20;bag++){
    int seen=0;
    for(int i=0;i<7;i++)seen|=1<<nextPiece();
    assert(seen==127);
  }
  tetrisInit();tTy=0;tRot=1;tX=-2;tY=3;
  btnJustPressed[0]=true;loopTetris();btnJustPressed[0]=false;
  assert(tRot==2 && tX==0 && !tCol(tX,tY,tRot));
  // At the floor a horizontal bar can turn, but cannot overwrite a stack.
  tetrisInit(); tTy=0;tX=3;tY=18;tRot=0;
  btnJustPressed[0]=true;
  tBrd[16]=0x3ff;
  loopTetris();
  assert(tRot==0 && tY==18);
  tBrd[16]=0;
  loopTetris();btnJustPressed[0]=false;
  assert(tRot==1 && tY==16 && !tCol(tX,tY,tRot));
  // Try every legal placement on an empty board, including both walls.
  tetrisInit();
  for(int piece=0;piece<7;piece++)for(int rot=0;rot<4;rot++)
    for(int col=-3;col<10;col++){
      tTy=piece;tRot=rot;tX=col;tY=0;
      if(tCol(tX,tY,tRot))continue;
      while(!tCol(tX,tY+1,tRot))++tY;
      int oldY=tY;
      btnJustPressed[0]=true;loopTetris();btnJustPressed[0]=false;
      assert(!tCol(tX,tY,tRot) && tY<=oldY && oldY-tY<=2);
    }
  tetrisInit(); tTy=0;tX=3;tY=18;tRot=0;tBrd[19]=0x387;
  tBrd[18]=finish[1][18]=1;
  tMerge();
  assert(tRows==(1u<<19) && tSc==10 && tBrd[19]==1 && finish[1][19]==1);
  assert(!tBrd[18] && !finish[1][18]);
  Wire.count=6;btnState[0]=btnState[1]=true;tick+=32;loopBLE();
  assert(zeroX==256 && zeroY==256 && !mouse.report[3]);
  btnState[0]=btnState[1]=false;
  tick+=32;loopBLE();assert(!mouse.report[1]&&!mouse.report[2]);
  mathInit();
  btnJustPressed[1]=true;loopMath();btnJustPressed[1]=false;
  assert(mgSel==1);
  btnJustPressed[0]=true;loopMath();btnJustPressed[0]=false;
  assert(mgSel==0);
  mgOpts[0]=mgAns;btnJustReleased[4]=true;
  loopMath(); assert(correct==1 && attempts==1 && mgLevel==2);
  btnJustReleased[4]=false;tick+=15000;loopMath();
  assert(mgSt==MG_OVER && attempts==2 && mathTimedOut);
  mathInit();
  while(mgOpts[mgSel]==mgAns)mgSel++;
  btnJustReleased[4]=true;loopMath();btnJustReleased[4]=false;
  assert(mgSt==MG_OVER && !mathTimedOut && attempts==3 && correct==1);
  adxlSt=ADXL_LEVEL; btnState[0]=btnState[1]=true;tick+=50;loopADXL();
  assert(levelZeroX==256 && levelZeroY==256);btnState[0]=btnState[1]=false;
  // Exercise transitions and rendering for the apps without a live BLE stack.
  for (int app=0; app<NUM_APPS; ++app) {
    if (app==M_BLE) continue; // No real BLE stack on the host.
    cameraX=targetCameraX=0;
    for (byte group=0; group<2; ++group) for (byte row=0; row<pageSize[group]; ++row)
      if (pages[group][row]==app) {menuPage=group; menuRow[group]=row;}
    btnJustReleased[4]=true; loopMenu();
    btnJustReleased[4]=false;
    for(int i=0; i<120; ++i){ tick+=38; loop(); }
    assert(cameraX==64 && activeApp==app);
    display.setRotation(3);
  }
  motion=true; cCol=0; historyPos=-1;
  btnJustPressed[2]=true; loopCalc(); btnJustPressed[2]=false;
  assert(cCol==3);
  UiTrack track; uint32_t origin=0xfffffff0u;
  assert(track.move(100,origin)==0);
  float mid=track.move(100,origin+56); assert(mid>60 && mid<70);
  assert(track.move(0,origin+56)==mid);
  assert(track.move(0,origin+84)<mid && track.move(0,origin+196)==0);
  motion=false; assert(track.move(80,0)==80);
  motion=true; tick=10000;
  assert(ui::ticker("ABCDEFGHIJK",6)=="ABCDEF");
  tick+=1400;assert(ui::ticker("ABCDEFGHIJK",6)=="CDEFGH");
  assert(ui::ticker("Network",6)=="Networ");
  cEng=false; cMaxRows=5; cRow=4; cCol=3;
  strcpy(dv,"14");
  for(int i=0;i<2;++i){
    btnJustReleased[4]=true; loopCalc(); btnJustReleased[4]=false;
    assert(cEng==(i==0) && cRow==cMaxRows-1 && cCol==3);
    assert(!strcmp(dv,"14"));
  }
  // An empty final keyboard slot must not be a dead end for OK.
  vkPage=KEY_PAGES-1;vkR=2;vkC=2;wSt=W_KEYBOARD;
  strcpy(wPwd,"abc");btnJustReleased[4]=true;loopWifi();btnJustReleased[4]=false;
  assert(!strcmp(wPwd,"abc") && vkPage==0 && vkR==0 && vkC==0);
  // A failed join offers a second attempt without losing the selected network.
  wCt=3;wSel=1;wSt=W_FAILED;wNet[1].ssid="Studio";wNet[1].locked=true;
  btnJustReleased[4]=true;loopWifi();btnJustReleased[4]=false;
  assert(wSt==W_KEYBOARD && wSel==1 && !wPwd[0]);
  // Page 10 has five characters. Every arrow movement must land on a
  // character or on a real control, including moves across the empty row.
  vkPage=KEY_PAGES-1;
  for(byte row=0; row<5; ++row)for(byte col=0;col<3;++col){
    for(int dir:{-1,1})for(int axis:{0,1}){
      vkR=row;vkC=col;passwordStep(axis?dir:0,axis?0:dir);
      assert(vkR<5 && vkC<3);
      assert(vkR==4 || (vkR==3 && vkC!=1) || wifiKey(vkR,vkC));
    }
  }
  // Check intermediate steps independently of their 3x5 presentation.
  const char* questions[]={"81:9+42","96:8","22+28","22-18","16+20","32x24","6x8"};
  const char* steps[]={"9+42","8*12=96","42+8","12-8","26+10","640+128","42+6"};
  for(int i=0;i<7;i++){
    mgOpStr=questions[i];mgAns=12;
    char step[32]={};solutionStep(step,sizeof(step));assert(!strcmp(step,steps[i]));
  }
  // Test scientific display with both signs and long decimal input.
  for(double val:{1.0/7,-1.23456789e-102,1e250,-1e-300,0.0}){
    cFormat(val);
    assert(strlen(dv)<sizeof(dv));
    assert(!val || fabs((atof(dv)-val)/val)<1e-6);
    calcui::value(0,25,2,dv);calcui::value(0,41,3,dv);
  }
  assert(noteLineLength("draw a new clock face")==10);
  assert(noteLineLength("clock face")==10);
  assert(noteLineLength("the last line")==8);
  assert(noteLineLength("12345678901")==10);
  assert(noteLineLength("")==0);
  // Full storage, a full editor and an empty note must remain renderable.
  memset(nKbdBuf,'a',31);nKbdBuf[31]=0;nSt=N_EDIT_TEXT;drawNotes(0);
  nSt=N_LIST;nSel=4;
  for(auto &note:notes){
    note.inUse=true;
    strcpy(note.title,"longestname");
    strcpy(note.text,"aaa bbbbb ccc ddddd eee fffff g");
  }
  drawNotes(0);nSt=N_LOOK;drawNotes(0);
  notes[4].text[0]=0;drawNotes(0);
  tetrisInit();tTy=0;tRot=1;tX=2;tY=16;
  for(int i=16;i<20;i++)tBrd[i]=0x3ef;
  tMerge();
  assert(tSc==40 && tRows==0xf0000);
  for(auto row:tBrd)assert(row==0);
  for(int i=0;i<10;i++){drawTetris(0);tick+=28;}
  puts("Regression tests passed");
}
