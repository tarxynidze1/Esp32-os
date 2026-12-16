void testRacerReview(){
  Wire.count=0;
  paused=false;
  auto arrow=[](byte key){
    btnState[key]=btnJustPressed[key]=true;
    loopRacer();
    btnState[key]=btnJustPressed[key]=false;
    loopRacer();
  };
  auto ok=[](){
    btnJustReleased[4]=true;loopRacer();btnJustReleased[4]=false;
  };
  auto frame=[](){tick+=32;updateRacer();};
  // One short pulse entirely between frames must still steer the car.
  racerInit();startingRace=true;
  arrow(2);frame();
  assert(!startingRace && rX<26.5f);
  frame();
  assert(steerRate<0 && steerRate>-30);
  racerInit();arrow(3);arrow(2);frame();
  assert(rX<26.5f);
  racerInit();arrow(0);frame();
  assert(roadOffset>1.9f);
  racerInit();arrow(1);frame();
  assert(roadOffset>0.95f && roadOffset<1.10f);

  // The time of a pause is never added to movement. A held key must be
  // released before it can steer on resume or after a retry.
  tick=UINT32_MAX-50;
  racerInit();frame();arrow(3);ok();assert(paused);
  float oldRoad=roadOffset,oldY=rObs[0].y;
  btnState[2]=true;tick+=5000;loopRacer();frame();
  assert(roadOffset==oldRoad && rX==27 && oldY==rObs[0].y);
  ok();frame();assert(!paused && rX==27 && roadOffset-oldRoad<2.f);
  rGameOver=true;ok();frame();assert(!rGameOver && rX==27);
  btnState[2]=false;loopRacer();
  arrow(2);frame();assert(rX<27);
  // A record near the signed limit must never overflow the speed or score.
  racerInit();rScore=INT_MAX;rObs[0].y=128;
  frame();
  assert(rScore==INT_MAX && fabs(roadOffset-4)<0.001f);
#ifdef SIM_DISPLAY
  for(bool moving:{false,true}){
    motion=moving;
    display.setRotation(3);
    byte first[1024];
    auto scores=[](int score){display.clearDisplay();arcade::racerScores(0,score,INT_MAX);};
    scores(1234567890);
    memcpy(first,display_buf,sizeof(first));
    tick+=1600;scores(1234567890);
    assert(!memcmp(first,display_buf,sizeof(first)));
    scores(1234567891);assert(memcmp(first,display_buf,sizeof(first)));
    for(int x=0;x<8;x++)for(int y=19;y<128;y++)assert(display_buf[128*x+y]==0);
  }
#endif
}
