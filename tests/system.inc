// Exercise complete loop() dispatch, including GPIO edges, navigation and hold.
void testSystemReview(){
  auto step=[](uint32_t dt, unsigned mask){
    tick+=dt;
    gpioPressed=0;
    for(byte i=0;i<5;i++)if(mask&(1u<<i))gpioPressed|=1u<<PINS[i];
    loop();
  };
  const unsigned up=1,down=2,left=4,right=8,ok=16;
  auto tap=[&](unsigned mask){step(32,mask);step(32,0);};
  tick=2000;
  motion=false;
  menuPage=menuRow[0]=menuRow[1]=0;
  layout=0;
  step(32,0);
  // A captured tap can already be over when the CPU polls after I2C.
  sampleButtons(down,tick+=23);
  routeButtons(tick);assert(bp(1));loopMenu();
  assert(menuRow[0]==1);
  step(3,0);step(4,down);step(5,0);step(16,0);
  assert(menuRow[0]==1 && !btnState[1]);
  // Rolling a thumb across adjacent buttons cannot open the next item.
  step(32,ok);step(32,ok|down);step(32,0);
  assert(!targetCameraX && menuRow[0]==2);
  tap(ok|up);
  assert(!targetCameraX && menuRow[0]==1);
  // A reversal with a short physical overlap counts once, with no phantom repeat.
  step(32,down);step(32,up|down);step(32,up);step(32,0);
  assert(menuRow[0]==1);
  tap(up|down);assert(menuRow[0]==1);
  tap(up);tap(up);assert(menuRow[0]==5);
  step(32,down);assert(menuRow[0]==0);
  step(359,down);assert(menuRow[0]==0);
  step(1,down);assert(menuRow[0]==1);
  step(126,down);assert(menuRow[0]==2);
  step(32,0);
  step(32,right);step(800,right);step(32,0);
  assert(menuPage==1 && menuRow[1]==0);
  tap(left);assert(menuPage==0 && menuRow[0]==2);
  // Confirming while a direction is held cannot carry a repeat into a new app.
  step(32,up);step(32,up|ok);step(32,up);
  assert(targetCameraX==64 && activeApp==M_CALC);
  int row=cRow;step(550,up);assert(cRow==row);
  step(32,0);
  // A hold through millis() rollover is a single exit. No select on release.
  tick=UINT32_MAX-350;
  step(32,ok);step(599,ok);assert(targetCameraX==64);
  step(1,ok);assert(!targetCameraX && !settingsOpen);
  step(700,ok);step(32,0);assert(!targetCameraX && !settingsOpen);
  step(32,ok);step(600,ok);step(32,0);assert(settingsOpen && settingRow==0);
  tap(up);assert(settingRow==5);
  tap(ok);assert(info);
  tap(left);assert(!info && settingsOpen);
  tap(left);assert(!settingsOpen);
  // No skip to Retry if the question expires while OK is held.
  activeApp=M_MATH;targetCameraX=cameraX=64;mathInit();
  mgStartTime=tick-14900;
  step(32,ok);step(90,ok);assert(mgSt==MG_OVER);
  step(32,0);assert(mgSt==MG_OVER);
  tap(ok);assert(mgSt==MG_PLAY);
  // Validation of records and failure isolation across the shared EEPROM image.
  EEPROM.put(8,123456);EEPROM.put(324,987654);
  EEPROM.put(0,-1);EEPROM.put(4,INT32_MAX);loadScoresAndNotes();
  assert(hiRacer==0 && hiTetris==INT32_MAX);
  EEPROM.commitOK=false;
  auto before=EEPROM;
  theme^=1;savePreferences();
  assert(!memcmp(before.data,EEPROM.data,512) && !strcmp(toastText,"Save error"));
  saveScore(0,hiRacer,23);
  assert(hiRacer==23 && !memcmp(before.data,EEPROM.data,512));
  EEPROM.commitOK=true;
  savePreferences();int unused;
  EEPROM.get(8,unused);assert(unused==123456);
  EEPROM.get(324,unused);assert(unused==987654);
  assert(EEPROM.read(500)==0x47);
}
