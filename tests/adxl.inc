void testAdxlReview(){
  auto setAxes=[](int x,int y,int z){
    int16_t axes[]={int16_t(x),int16_t(y),int16_t(z)};
    memcpy(Wire.data,axes,6);
  };
  auto frame=[](int dt=50){tick+=dt;loopADXL();};
  auto ok=[&](){btnJustReleased[4]=true;frame();btnJustReleased[4]=false;};
  auto chord=[&](bool held,int step=50){
    btnState[0]=btnState[1]=held;frame(step);
  };
  tick=UINT32_MAX-200;
  adxlSel=0;setAxes(-90,155,190);ok();assert(adxlSt==ADXL_CUBE);
  for(int n=0;n<10;n++)frame();
  ok();assert(adxlSt==ADXL_MENU);
  setAxes(0,0,256);adxlSel=2;ok();
  assert(adxlSt==ADXL_LEVEL && levelX==0 && levelY==0);
  // A short chord is sampled immediately, including between sensor polls.
  setAxes(181,0,181);chord(true,8);
  assert(levelZeroX==181 && levelZeroY==0);
  setAxes(0,0,256);chord(true);
  assert(levelZeroX==181 && zeroX==0 && zeroY==0);
  chord(false);
  for(int n=0;n<28;n++)frame();
  assert(fabs(levelX+181)<1 && fabs(levelY)<1);
  // A bus error must blank stale values and require reconfiguration on return.
  int writes=Wire.writes;
  Wire.error=2;frame();
  assert(!sensorReady && !adxlX && !adxlY && !adxlZ);
  Wire.error=0;Wire.count=3;frame();assert(!sensorReady);
  Wire.count=6;setAxes(181,0,181);frame();
  assert(sensorReady && Wire.writes>=writes+2 && fabs(levelX)<0.1);
  ok();ok();setAxes(0,0,256);chord(true);
  assert(levelZeroX==0 && levelZeroY==0 && !toastText);
  chord(false);ok();
  adxlSel=1;ok();assert(adxlSt==ADXL_BALLS);
  // Hard shakes cannot push a ball outside the display or into the legend.
  for(int i=0;i<500;i++){
    setAxes(i%2?-4096:4095,i%3?-4096:4095,0);
    tick+=32;updateBalls();
    for(auto &b:balls){
      assert(isfinite(b.x) && isfinite(b.y));
      assert(b.x>=b.radius && b.x<=63-b.radius);
      assert(b.y>=b.radius && b.y<=114-b.radius);
    }
  }
  Wire.count=0;updateBalls();
  float before=balls[0].x;
  updateBalls();assert(!sensorReady && balls[0].x==before);
  Wire.count=6;setAxes(0,0,256);updateBalls();
  assert(sensorReady && shakeEnergy==0);
  ok();assert(adxlSt==ADXL_MENU);
  setAxes(INT16_MIN,INT16_MAX,-1);adxlSel=0;ok();
  assert(adxlX==INT16_MIN && adxlY==INT16_MAX && adxlZ==-1);
  display.clearDisplay();drawADXL(0);
}
