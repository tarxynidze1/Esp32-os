// Feed debounced edges to the clock app, including releases on overlapping keys.
void testClockReview() {
  const unsigned up=1,down=2,left=4,right=8,ok=16;
  auto step=[](unsigned elapsed,unsigned keys){
    tick+=elapsed;
    gpioPressed=0;
    for(int i=0;i<5;i++)if(keys & (1u<<i))gpioPressed|=1u<<PINS[i];
    updateButtons();
    loopTime();
  };
  auto tap=[&](unsigned key){step(30,key);step(30,0);};
  gpioPressed=0;tick+=40;updateButtons();
  clockPage=0;
  hr=23;mn=59;sc=45;
  tap(right);tap(right);
  assert(clockPage==2 && !editPart && editHr==23 && editMn==59);
  step(30,up);assert(editHr==0);
  step(419,up);assert(editHr==0);
  step(1,up);assert(editHr==1);
  step(105,up);assert(editHr==2);
  step(30,up|ok);step(30,up);step(600,up);
  assert(editPart && editMn==59); // Holding across Next cannot change minutes.
  step(30,0);tap(up);assert(editMn==0);
  tap(down);assert(editMn==59);
  tap(ok);
  assert(clockPage==0 && hr==2 && mn==59 && !sc && lastSecTick==tick);
  tap(left);assert(clockPage==3);
  minutesSet=99;remainingMs=12345;counting=false;
  tap(up);assert(minutesSet==99 && remainingMs==12345);
  step(30,up|down);step(500,up|down);step(30,0);
  assert(minutesSet==99 && remainingMs==12345);
  minutesSet=1;tap(down);assert(remainingMs==12345);
  tap(ok);assert(counting);
  step(30,up);step(450,up);step(30,up|ok);step(30,up);
  assert(!counting && remainingMs==11805);
  step(450,up);assert(remainingMs==11805); // Pausing cannot also change the preset.
  step(30,0);tap(up);
  assert(minutesSet==2 && remainingMs==120000);
  step(30,up);step(40,up|left);step(500,up);
  assert(clockPage==2 && editHr==hr);
  step(30,0);tap(down);tap(left);
  assert(clockPage==1 && hr==2); // Navigating away discards the edit.
  stopElapsed=lapMs=0;stopRunning=false;
  tick=UINT32_MAX-200;
  tap(ok);assert(stopRunning);
  step(300,up);step(30,0);assert(lapMs==300);
  tap(ok);assert(!stopRunning && stopwatchMs()==390);
  step(600,0);assert(stopwatchMs()==390 && lapMs==300);
  tap(ok);step(1000,0);tap(ok);assert(stopwatchMs()==1450);
  tap(down);assert(!lapMs && !stopwatchMs());

  // Background elapsed time is accumulated across millis() wrap and stops
  // at the actual storage limit instead of starting from zero again.
  tick=UINT32_MAX-30;
  stopStart=tick;stopRunning=true;stopElapsed=6000000;
  tick+=75;serviceClock();assert(stopwatchMs()==6000075 && stopRunning);
  stopElapsed=UINT32_MAX-10;tick+=50;serviceClock();
  assert(!stopRunning && stopwatchMs()==UINT32_MAX);
  tap(ok);assert(!stopRunning && !stopwatchMs());

#ifdef SIM_DISPLAY
  // 100 minutes must show the same MM:SS.cc and lap digits as 40 minutes,
  // with an additional hour in both headers.
  display.setRotation(3);
  display.clearDisplay();
  stopElapsed=lapMs=6000000;drawTime(0);
  byte hours[1024];memcpy(hours,display.getBuffer(),sizeof(hours));
  display.clearDisplay();
  stopElapsed=lapMs=2400000;drawTime(0);
  auto changed=[&](int y,int n){
    for(int p=0;p<1024;p+=128)
      if(memcmp(hours+p+y,display.getBuffer()+p+y,n))return true;
    return false;
  };
  assert(changed(23,7) && !changed(37,32));
  assert(changed(74,5) && !changed(83,7));
  stopElapsed=lapMs=0;
#endif

  // Keep the on-screen Reset key visible. Notify only when elsewhere.
  AppMode priorApp=activeApp;
  float priorTarget=targetCameraX;
  activeApp=M_TIME;targetCameraX=64;clockPage=3;
  toastText=nullptr;
  remainingMs=1;timerAt=tick;counting=true;tick+=1;
  serviceClock();assert(!counting && remainingMs==0 && !toastText);
  tap(ok);assert(!counting && remainingMs==minutesSet*60000u);
  targetCameraX=0;timerAt=tick;counting=true;tick+=remainingMs;
  serviceClock();assert(!counting && !remainingMs && toastText);
  toastText=nullptr;targetCameraX=priorTarget;activeApp=priorApp;
  minutesSet=5;remainingMs=300000;clockPage=0;
}
