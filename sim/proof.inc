// Optional framebuffer specimen pages. Never linked into the device.
extern "C" int proof(int page){
  display.clearDisplay();
  display.setRotation(3);
  if(page<3){
    hr=10;mn=28;byte restore=menuPage; menuPage=0;
    launcher(0,page);menuPage=restore;
  }else if(page<6){
    for(int i=0;i<4;i++){
      int id=4*(page-3)+i;
      orbit::hero(3,4+32*i,id);
      orbit::icon(31,10+32*i,id);
      orbit::icon(48,10+32*i,id);
      ui::focus(46,8+32*i,16,16);
    }
  }else if(page==6){
    for(int i=0;i<20;i++)orbit::symbol(3+16*(i%4),7+24*(i/4),i);
  }else if(page<9){
    const int pairs[]={1,23,45,67,89,8};
    for(int i=0;i<3;i++)orbit::pair(0,4+40*i,pairs[3*(page-7)+i]);
  }else if(page<12){
    for(int r=0;r<6;r++)for(int c=0;c<4;c++)
      calcui::legend(1+c*16,30+r*16,CALC_KEYS[r][c]);
    calcui::value(0,24,2,page==9?"-3.5":page==10?"123456789012345":"-1.23e-12");
    if(page==9)calcui::keycaps(0,6,-32,0,false);
    if(page>9)for(int r=0;r<6;r++)for(int c=0;c<4;c++)
      calcui::highlight(1+c*16,30+r*16,page==11);
  }
  if(page==12){
    tetrisInit(); tTy=0;tX=3;tY=18;tRot=0;tBrd[19]=0x387;
    tMerge();tick+=90;drawTetris(0);
  }else if(page==13){
    strcpy(notes[0].title,"Project");strcpy(notes[0].text,"test the screen and save a note");
    nSel=0;nSt=N_LOOK;drawNotes(0);
  }else if(page==14){
    wSt=W_FAILED;wifiError="Timed out";drawWifi(0);
  }else if(page==15){
    wSt=W_KEYBOARD;strcpy(wPwd,"example");drawWifi(0);
  }
  if(page==16){mgSt=MG_PLAY;mgOpStr="81:9+42";mgStartTime=tick;mgOpts[0]=51;mgOpts[1]=49;mgOpts[2]=81;mgOpts[3]=56;mgSel=0;mgSelAnimY=0;drawMath(0);}
  if(page==17){mgSt=MG_OVER;mathTimedOut=false;mgSel=2;mgAns=51;drawMath(0);}
  if(page==18){
    cClear();cEng=false;cMaxRows=5;historyPos=-1;calcX=1;calcY=46;
    cKey('8');cKey('/');cKey('0');cKey('=');drawCalc(0);
  }
  if(page==19){
    cClear();cEng=false;cMaxRows=5;
    cFormat(1.0/7);drawCalc(0);
  }
  if(page==20){
    cFormat(-1.23456789e-102);drawCalc(0);
  }
  if(page==21){
    const char* names[]={"travel","run","sketchbook","music","project"};
    for(int i=0;i<MAX_NOTES;i++){
      strcpy(notes[i].title,names[i]);
      notes[i].inUse=true;notes[i].isTicked=i%2;
    }
    nSt=N_LIST;nSel=4;nSelAnimY=68;drawNotes(0);
  }
  if(page==22){
    nSt=N_EDIT_TEXT;strcpy(nKbdBuf,"1234567890123456789012345678901");
    kbdAnimX=36;kbdAnimY=77;drawNotes(0);
  }
  if(page==23 || page==24){
    wSt=W_KEYBOARD;wNet[0].ssid="Library";wSel=0;vkPage=0;vkX=5;vkY=30;
    memset(wPwd,page==23?'a':'z',63);wPwd[63]=0;drawWifi(0);
  }
  if(page==25){
    wSt=W_LIST;wCt=0;drawWifi(0);
  }
  if(page==26){
    wSt=W_CONNECTING;wTm=tick-8000;drawWifi(0);
  }
  if(page==27){
    wSt=W_LIST;wCt=12;wSel=11;networkY.reset(51);
    for(int i=8;i<12;i++){
      wNet[i].ssid=String("Net ")+String(i+1);
      wNet[i].rssi=-32-(i-8)*18;wNet[i].locked=i%2;
    }
    drawWifi(0);
  }
  if(page==28){
    clockPage=3;remainingMs=0;counting=false;drawTime(0);
  }
  if(page==29){
    stopRunning=false;stopElapsed=5999999;lapMs=5999910;clockPage=1;drawTime(0);
  }
  if(page==30){
    mgSt=MG_PLAY;mgOpStr="9604:98";mgStartTime=tick-14500;
    mgOpts[0]=100;mgOpts[1]=98;mgOpts[2]=108;mgOpts[3]=88;
    mgSel=3;mgSelAnimY=57;drawMath(0);
  }
  if(page==31){
    mgSt=MG_OVER;mgAns=98;mathTimedOut=false;drawMath(0);
  }
  if(page==32){
    tetrisInit();tNext=0;tSc=1240;hiTetris=2020;
    for(int i=13;i<20;i++)tBrd[i]=0x3ef;
    tTy=0;tRot=1;tX=2;tY=8;drawTetris(0);
  }
  if(page==33){
    sensorReady=false;isBleConnected=true;drawBLE(0);
  }
  if(page==34){
    clockPage=3;minutesSet=99;remainingMs=2970000;counting=false;drawTime(0);
  }
  return 3;
}
