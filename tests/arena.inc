void testArenaReview(){
  auto step=[](unsigned elapsed,byte mask){
    tick+=elapsed;gpioPressed=0;
    for(int i=0;i<5;i++)if(mask&(1<<i))gpioPressed|=1u<<PINS[i];
    loop();
  };
  const byte ok=16,right=8,left=4,chord=3;
  auto tap=[&](byte key){step(32,key);step(32,0);};
  motion=true;theme=1;
  menuPage=1;menuRow[1]=3;mSel=M_DOOM;
  tick=2000;step(32,0);tap(ok);
  assert(activeApp==M_DOOM && cameraX==64 && doomRunning && arena::choosing);
#ifdef SIM_DISPLAY
  assert(display.getRotation()==0 && display.width()==128 && display.height()==64);
#endif
  bool district=arena::foundry;tap(left);assert(arena::foundry!=district);
  tap(right);assert(arena::foundry==district);
  tap(ok);assert(!arena::choosing && !paused);
  for(int n=0;n<12;n++)step(32,0);
  // A tap that starts and ends between two frames still changes direction.
  double angle=player.dir_y;
  step(1,1);step(16,0);step(15,0);
  assert(player.dir_y>angle);
  double position=player.x;
  step(1,right);step(16,0);step(15,0);
  assert(player.x>position);
  // Holding both movement directions must not move forward.
  player.velocity=0;position=player.x;
  step(32,left|right);assert(player.x==position);
  step(32,0);

  tick=UINT32_MAX-400;
  wave_start_time=tick-1000;
  step(32,chord);assert(paused);
  uint32_t opened=mapOpenedAt,started=wave_start_time;
  const auto pausedPlayer=player;
  byte frame[1024];memcpy(frame,display_buf,sizeof(frame));
  Entity saved[MAX_ENTITIES];memcpy(saved,entity,sizeof(saved));
  step(4500,chord|right);
  assert(paused && !memcmp(frame,display_buf,sizeof(frame)));
  assert(!memcmp(saved,entity,sizeof(saved)) && !memcmp(&pausedPlayer,&player,sizeof(player)));
  step(32,chord|ok);step(32,chord);
  assert(!paused && wave_start_time-started==tick-opened && !enemies_spawned);
  step(32,chord);assert(!paused);
  angle=player.dir_y;step(32,1);assert(!paused && player.dir_y==angle);
  step(32,0);
  step(32,chord);assert(paused);step(32,0);tap(ok);assert(!paused);

  const int atStart=player.ammo;
  step(32,ok);step(210,ok);step(389,ok);
  assert(doomRunning && player.ammo==atStart);
  step(1,ok);step(32,0);
  assert(!targetCameraX && !doomRunning && player.ammo==atStart);
#ifdef SIM_DISPLAY
  assert(display.getRotation()==3 && !display.inverse && display.width()==64 && display.height()==128);
#endif
  tap(ok);tap(ok);assert(doomRunning && !arena::choosing && !paused);
  for(int n=0;n<12;n++)step(32,0);
  step(1,ok);step(16,0);step(15,0);step(32,0);
  assert(player.ammo==atStart-1);
  current_wave=INT_MAX;
#ifdef SIM_DISPLAY
  // The map's marker never spills onto buttons or text in the right pane.
  player.x=30.9;player.y=16;player.dir_x=1;player.dir_y=0;
  drawArenaMap();memcpy(frame,display_buf,sizeof(frame));
  player.x=12;drawArenaMap();
  for(int page=0;page<8;page++)
    assert(!memcmp(frame+128*page+64,display_buf+128*page+64,64));
  display.clearDisplay();arena::hud(100,INT_MAX,current_wave);
  memcpy(frame,display_buf,sizeof(frame));
  display.clearDisplay();arena::hud(100,INT_MAX,current_wave-1);
  assert(memcmp(frame,display_buf,sizeof(frame)));
  for(int y=0;y<53;y++)for(int x=0;x<128;x++)
    assert(!(display_buf[(y>>3)*128+x]&(1<<(y&7))));
#endif
  player.health=0;step(32,0);assert(hiDoom==INT_MAX);
  tap(ok);assert(player.health>0 && current_wave==1 && !paused);
}
