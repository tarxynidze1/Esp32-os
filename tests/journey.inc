// Vary controller and frame timing deterministically, independently of rand()
// used by the sketch. Enter every app through the menu and exit by holding OK.
void testJourneyReview(){
  uint32_t seed=0x5EED345u;
  auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
  auto step=[](unsigned elapsed,byte mask){
    tick+=elapsed;gpioPressed=0;
    for(byte i=0;i<5;i++)if(mask&(1<<i))gpioPressed|=1u<<PINS[i];
    loop();
    assert(menuPage<2 && menuRow[0]<6 && menuRow[1]<5);
    assert(cameraX>=0 && cameraX<=64);
    assert(hr<24 && mn<60 && sc<60);
    assert(cRow<cMaxRows && cCol<4 && cMaxRows==(cEng?6:5));
    assert(historyCount<=5 && historyPos<historyCount && resultEntry<historyCount);
    assert(memchr(dv,0,sizeof(dv)) && memchr(wPwd,0,sizeof(wPwd)));
    assert(wCt>=0 && wCt<=12 && wSel<max(1,wCt));
    assert(vkR<5 && vkC<3 && vkPage<KEY_PAGES);
    assert(nSel>=0 && nSel<MAX_NOTES && nSel<=noteCount());
    assert(nKbdY>=0 && nKbdY<8 && nKbdX>=0 && nKbdX<5);
    assert(mgSel>=0 && mgSel<4 && adxlSel>=0 && adxlSel<3);
    assert(tTy<7 && tNext<7 && tRot<4 && snkLen>=3 && snkLen<=100);
    for(auto line:tBrd)assert(line<=0x3ff);
    assert(!memcmp(EEPROM.data,EEPROM.committed,sizeof(EEPROM.data)));
  };
  auto tap=[&](byte mask){step(29,mask);step(20,0);};
  WiFi.result=12;
  for(byte pass=0;pass<2;pass++){
    theme=pass;motion=!pass;
    for(int page=0;page<2;page++){
      if(menuPage!=page)tap(8);
      for(int row=0;row<pageSize[page];row++){
        assert(menuPage==page && menuRow[page]==row);
        AppMode wanted=pages[page][row];
        tick=UINT32_MAX-4000;
        tap(16);step(190,0);
        assert(targetCameraX==64 && activeApp==wanted);
        for(int i=0;i<256;i++){
          int16_t axes[]={int16_t(int(next()%1024)-512),int16_t(int(next()%1024)-512),256};
          memcpy(Wire.data,axes,sizeof(axes));
          Wire.count=next()%21?6:0;
          isBleConnected=isBleStarted && next()%9;
          EEPROM.commitOK=next()%13;
          byte mask=1u<<(next()%5);
          step(1+next()%32,mask);
          // Roll over to another key, hold, or release within the same frame.
          if(i%3==0)mask|=1u<<(next()%5);
          step(1+next()%460,mask);
          step(17+next()%29,0);
          assert(targetCameraX==64 && activeApp==wanted);
#ifdef SIM_DISPLAY
          assert(display.getRotation()==(wanted==M_DOOM?0:3));
#endif
        }
        EEPROM.commitOK=true;
        step(12,16);step(610,16);step(21,0);step(190,0);
        assert(!targetCameraX && !settingsOpen && !isWifiApStarted);
#ifdef SIM_DISPLAY
        assert(display.width()==64 && display.height()==128);
#endif
        tap(2);
      }
    }
  }
}
