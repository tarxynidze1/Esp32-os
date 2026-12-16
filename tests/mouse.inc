void testMouseReview(){
  BLECharacteristic mouse;
  input=&mouse;isBleStarted=true;isBleConnected=true;
  tick=2000;motion=false;
  activeApp=M_BLE;targetCameraX=cameraX=64;
  auto step=[](unsigned elapsed,byte mask){
    tick+=elapsed;gpioPressed=0;
    for(int i=0;i<5;i++)if(mask&(1<<i))gpioPressed|=1u<<PINS[i];
    loop();
  };
  const byte ok=16,right=8,left=4,up=1,down=2;
  step(20,0);
  // Long OK exits. It must not click whatever is under the desktop pointer.
  step(32,ok);step(599,ok);
  assert(!mouse.clicks && !mouse.report[0]);
  step(1,ok);step(32,0);assert(!targetCameraX && !mouse.clicks);
  targetCameraX=cameraX=64;activeApp=M_BLE;step(32,0);
  step(32,ok);step(32,0);assert(mouse.report[0]==1 && mouse.clicks==1);
  step(8,0);assert(!mouse.report[0] && mouse.clicks==1);
  // A release between two radio ticks is queued.
  step(32,ok);step(15,0);step(1,0);step(8,0);
  assert(mouse.clicks==2 && mouse.report[0]==1);
  step(8,0);assert(mouse.report[0]==0);

  byte previous=mouseSpeed;
  step(32,ok);step(32,ok|left);step(800,ok);
  assert(targetCameraX==64 && mouse.report[0]==1 && mouseSpeed==previous);
  step(32,0);assert(!mouse.report[0] && mouse.clicks==3);
  step(32,left);step(32,0);assert(mouseSpeed==(previous+1)%3);

  // The host never sees a key held during pairing, or residual tilt.
  Wire.data[1]=1;step(32,right);
  assert(mouse.report[0]==2 && mouse.report[1]);
  isBleConnected=false;step(32,ok|right);
  Wire.data[1]=0;isBleConnected=true;step(32,ok|right);step(32,0);
  assert(!mouse.report[0] && !mouse.report[1] && mouse.clicks==3);
  // The second half of a calibration chord must not emit a wheel step.
  Wire.data[0]=45;Wire.data[2]=30;
  step(32,up);step(32,up|down);assert(zeroX==45 && zeroY==30);
  Wire.data[0]=52;step(400,up|down);assert(zeroX==45);
  step(32,down);step(32,0);assert(!mouse.scrolls);
  step(32,up);step(32,0);assert(mouse.scrolls==1 && mouse.report[3]==1);
  step(32,down);step(60,down);assert((int8_t)mouse.report[3]==-1);
  step(320,down);assert(mouse.scrolls==3);
  step(32,0);Wire.count=0;step(32,0);
  assert(!sensorReady && !mouse.report[1] && !mouse.report[2]);
  step(32,right);assert(mouse.report[0]==2);
  step(32,ok|right);step(600,ok|right);assert(mouse.report[0]==0);
  input=nullptr;
}
