// Feed edge and level inputs as the main loop does, including opposite-key suppression.
void testBlocksReview() {
  tick=UINT32_MAX-900;
  paused=false;
  selLongFired=false;
  memset(btnState,0,sizeof(btnState));
  memset(btnJustPressed,0,sizeof(btnJustPressed));
  memset(btnJustReleased,0,sizeof(btnJustReleased));
  auto step=[](unsigned elapsed, unsigned mask=0, bool ok=false){
    tick+=elapsed;
    for(int i=0;i<4;i++){
      bool held=mask&(1u<<i);
      btnJustPressed[i]=held && !btnState[i];
      if(btnJustPressed[i])btnPressTime[i]=tick;
      btnState[i]=held;
    }
    for(int i:{0,2})if(btnState[i] && btnState[i+1])
      btnJustPressed[i]=btnJustPressed[i+1]=false;
    btnJustReleased[4]=ok;
    loopTetris();
    btnJustReleased[4]=false;
  };

  // Pause crosses the millis() rollover. Neither the gravity deadline nor
  // a clear effect should restart or consume the time spent on the panel.
  tetrisInit();
  tFlash=tick+690;
  step(730,0,true);
  step(7200,10);
  assert(paused && tY==0);
  int x=tX;
  step(20,10,true);
  assert(!paused && tick-tFlash==40);
  step(69,10);
  assert(tX==x && tY==0);
  step(1);
  assert(tY==1);

  // A short soft-drop tap registers once even just after a gravity step.
  step(20,2); assert(tY==2);
  step(20); assert(tY==2);
  step(30,3); assert(tY==2 && tRot==0);
  step(20);
  // Overlap during reversal must not defer the new direction until repeat.
  tTy=3;tRot=0;tX=4;
  step(20,4); assert(tX==3);
  step(20,12); assert(tX==3);
  step(20,8); assert(tX==4);
  step(240,8); assert(tX==4);
  step(30,8); assert(tX==5);
  step(40,8); assert(tX==5);
  step(60,8); assert(tX==6);
  step(20);
  tDead=true;
  step(20,2,true);
  step(100,2); assert(!tDead && tY==0);
  step(20);

  // The maximum representable multiple of ten must not wrap on a clear.
  tetrisInit();
  tTy=0;tRot=0;tX=3;tY=18;tBrd[19]=0x387;tSc=2147483640;
  tMerge();
  assert(tSc==2147483640 && !tBrd[19]);
  step(99);assert(tY==0);
  step(1);assert(tY==1);
#ifdef SIM_DISPLAY
  // Sample the real SSD1306 page buffer. Long scores must stay static and
  // never intrude on the four 3x3 preview cells or the board.
  display.setRotation(3);
  auto lit=[](int x,int y){
    int row=63-x;
    return (display_buf[y+128*(row/8)]>>(row%8))&1;
  };
  auto render=[](){display.clearDisplay();drawTetris(0);};
  int savedBest=hiTetris;
  tetrisInit();
  for(tNext=0;tNext<7;tNext++){
    for(int score:{0,90,120,1240,99990,100000,120000000,2147483640}){
      tSc=hiTetris=score;
      render();
      int count=0;
      for(int y=11;y<25;y++)for(int x=45;x<63;x++)count+=lit(x,y);
      assert(count==36);
      byte first[1024];
      memcpy(first,display_buf,sizeof(first));
      tick+=1600;render();
      assert(!memcmp(first,display_buf,sizeof(first)));
      paused=true;render();paused=false;
      tDead=true;render();tDead=false;
    }
  }
  hiTetris=savedBest;
#endif
  tetrisInit();
}
