void testMathReview(){
  auto ok=[](){
    btnJustReleased[4]=true;loopMath();btnJustReleased[4]=false;
  };
  auto evaluate=[](const char *expr){
    char *op,*end;
    long value=strtol(expr,&op,10);
    while(*op && *op!='='){
      long rhs=strtol(op+1,&end,10);
      assert(end>op+1);
      switch(*op){
        case '+':value+=rhs;break;
        case '-':value-=rhs;break;
        case '*':case 'x':value*=rhs;break;
        case ':':assert(rhs && value%rhs==0);value/=rhs;break;
        default:assert(false);
      }
      op=end;
    }
    if(*op=='=')assert(value==strtol(op+1,nullptr,10));
    return value;
  };
  mathInit();
  // A correct answer should leave all four new rows and the timer visible.
  mgOpts[0]=mgAns;ok();
  assert(mgSt==MG_PLAY && correct==1 && attempts==1 && !toastText);
  for(int level:{1,3,4,7,8,90,1000,INT_MAX}){
    mgLevel=level;
    for(int round=0;round<300;round++){
      mathGenerate();assert(mgOpStr.length()<=7 && mgAns==evaluate(mgOpStr.c_str()));
      int matches=0;
      for(int i=0;i<4;i++){
        matches+=mgOpts[i]==mgAns;
        assert(mgOpts[i]>=0 && mgOpts[i]<=9999);
        for(int j=0;j<i;j++)assert(mgOpts[j]!=mgOpts[i]);
      }
      assert(matches==1);
      char step[32]={};solutionStep(step,sizeof(step));
      assert(*step && strlen(step)<=10);
      long end=evaluate(step);
      if(!strchr(step,'='))assert(end==mgAns);
    }
  }
  correct=attempts=mgLevel=INT_MAX;
  mgOpts[mgSel]=mgAns;ok();
  assert(mgLevel==INT_MAX && attempts==INT_MAX && correct==INT_MAX);
  tick=UINT32_MAX-900;
  mathInit();tick+=14999;loopMath();assert(mgSt==MG_PLAY);
  tick++;ok();assert(mgSt==MG_OVER && mathTimedOut && attempts==INT_MAX);
  ok();assert(mgSt==MG_PLAY && !mathTimedOut && mgLevel==1);
  while(mgOpts[mgSel]==mgAns)mgSel++;
  ok();assert(mgSt==MG_OVER && !mathTimedOut && mgLevel==1);
#ifdef SIM_DISPLAY
  display.setRotation(3);motion=false;
  byte frame[1024];
  auto render=[](){display.clearDisplay();drawMath(0);};
  correct=1234567890;attempts=INT_MAX;mgLevel=INT_MAX;
  render();memcpy(frame,display_buf,sizeof(frame));
  attempts--;render();assert(memcmp(frame,display_buf,sizeof(frame)));
  memcpy(frame,display_buf,sizeof(frame));
  mgLevel--;render();assert(memcmp(frame,display_buf,sizeof(frame)));
  mgSt=MG_PLAY;hiMath=INT_MAX;
  mgOpStr="9604:98";mgOpts[0]=9604;
  tick+=1000;render();memcpy(frame,display_buf,sizeof(frame));
  hiMath--;render();assert(memcmp(frame,display_buf,sizeof(frame)));
  auto ink=[](int x,int y){return (display_buf[y+128*((63-x)/8)]>>((63-x)%8))&1;};
  for(auto expr:{"98x98","896+897","9604:98","81:9+42"}){
    mgOpStr=expr;
    for(mgSel=0;mgSel<4;mgSel++){
      render();
      for(int y=23;y<45;y++)assert(!ink(0,y) && !ink(63,y));
      for(int i=0;i<4;i++)assert(ink(3,54+19*i)==(i==mgSel));
    }
  }
#endif
}
