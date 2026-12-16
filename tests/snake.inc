// Test button edges on either side of a movement tick. Existing regressions
// separately exercise a late second turn and a long interval between apples.
void testSnakeReview(){
  const uint32_t previousTick=tick;
  const bool previousMotion=motion,previousPause=paused;
  const int previousBest=hiSnake;
  int savedBest;
  EEPROM.get(12,savedBest);
  auto tap=[](int key){
    bool &edge=key==4?btnJustReleased[4]:btnJustPressed[key];
    edge=true;loopSnake();edge=false;
  };
  auto step=[](uint32_t elapsed){tick+=elapsed;loopSnake();};
  motion=true;paused=false;

  // Fast L, D, R forms exactly two turns over two cells. A direct reversal
  // is never applied, and a third tap cannot displace an accepted turn.
  snakeInit();tap(2);
  step(40);tap(1);
  step(40);tap(3);
  step(151);
  assert(!snkDead && snk[0].x==6 && snk[0].y==15);
  tap(0);step(231);
  assert(!snkDead && snk[0].x==6 && snk[0].y==16);

  // Pause crosses the millis() wrap with 20 ms left before the next step.
  tick=UINT32_MAX-260;
  snakeInit();tap(4);
  snkFX=7;snkFY=14;
  step(210);tap(4);
  assert(paused);
  display.clearDisplay();drawSnake(0);
  byte before[1024];memcpy(before,display_buf,sizeof(before));
  step(9000);tap(2);step(5000);
  display.clearDisplay();drawSnake(0);
  assert(!memcmp(before,display_buf,sizeof(before)));
  assert(paused && snk[0].y==15 && snkScore==0);
  tap(4);step(19);
  assert(!paused && snk[0].y==15);
  step(1);
  assert(snk[0].x==7 && snk[0].y==14 && snkScore==2);

  // Apples are worth +2 strictly before the five second boundary.
  for(int ms:{4999,5000}){
    snakeInit();tap(0);snkFX=7;snkFY=14;
    step(ms);assert(snkScore==(ms==4999?2:1));
  }

  // A collision while OK is already held must not auto-retry on release.
  hiSnake=0;
  snk[0].y=0;snkScore=1240;btnState[4]=true;
  step(300);assert(snkDead && hiSnake==1240);
  int record;EEPROM.get(12,record);assert(record==1240);
  btnState[4]=false;tap(4);assert(snkDead);
  tap(4);
  assert(!snakeReady && !snkDead && snkScore==0 && hiSnake==1240);

  // Large scores saturate at the storage limit. Speed also has a floor.
  snkScore=INT32_MAX-1;hiSnake=INT32_MAX;
  snkFX=7;snkFY=14;step(100);
  assert(snkScore==INT32_MAX && snakePeriod()==72);
  for(int value:{0,123,1234,12345,123456,INT32_MAX}){
    hiSnake=snkScore=value;
    display.clearDisplay();drawSnake(0);
    paused=true;display.clearDisplay();drawSnake(0);paused=false;
  }
#ifdef SIM_DISPLAY
  auto lit=[](int x,int y){
    return bool(display_buf[y+128*((63-x)/8)] & (1<<((63-x)%8)));
  };
  // The old tail moves vertically at this corner. Its interior stays dark.
  snakeInit();tap(4);step(230);display.clearDisplay();drawSnake(0);
  assert(lit(18,90) && lit(22,86) && !lit(22,90));
  // Check actual glyph bounds on the two games sharing this result panel.
  for(auto game:{M_SNAKE,M_RACER})for(int score:{888888888,1888888888}){
    display.clearDisplay();arcade::panel(0,game,score,false);
    int left=64,right=-1;
    for(int y=66;y<86;y++)for(int x=0;x<64;x++)if(lit(x,y)){
      left=min(left,x);right=max(right,x);
    }
    assert(left>=5 && right<=58 && abs(left+right-63)<=1);
  }
#endif
  EEPROM.put(12,savedBest);hiSnake=previousBest;
  tick=previousTick;motion=previousMotion;paused=previousPause;
}
