// Exercise the same keypad handler as the sketch, including sign changes
// while an operand is still being typed and after a computed result.
void testCalculatorReview(){
  keys("C12n3");
  assert(!strcmp(dv,"-123"));
  keys("n4");
  assert(!strcmp(dv,"1234"));
  keys("Cn05.200");
  assert(!strcmp(dv,"-5.200"));
  keys("n<n");
  assert(!strcmp(dv,"-5.20"));
  keys("Cn.25+3n=");
  assert(!strcmp(dv,"-3.25"));
  keys("C3+n2=");
  assert(!strcmp(dv,"1") && !cEng);
  keys("C4*2=n");
  assert(!strcmp(dv,"-8"));
  keys("7");
  assert(!strcmp(dv,"7"));
  keys("C5+9Rn=");
  assert(!strcmp(dv,"2"));
  keys("Cn12345678901234");
  assert(!strcmp(dv,"-123456789012"));
  keys("n");
  assert(!strcmp(dv,"123456789012"));
  keys("C9nR");
  assert(!strcmp(dv,"ERR") && !strcmp(calcError,"Domain"));
  keys(".5*2=");
  assert(!strcmp(dv,"1"));
  keys("C8/0=");
  assert(!strcmp(dv,"ERR") && !strcmp(calcError,"Div zero"));
  keys("C");

  // Long operands remain visible without relying on the ticker.
  motion=false;
  const char *wide="-1.2345678e-102*-1.2345678e+102";
  assert(calcui::formulaBreak(wide)==15);
  assert(calcui::formulaBreak("SIN-1.2345678e-102")==3);
  assert(calcui::formulaBreak("-123456789012/-123456789012")==14);
  keys("C123456789012n*123456789012=");
  assert(!strcmp(history[0].expression,"-123456789012*123456789012"));
  assert(atof(dv)<-1.52e22);
  keys("C8/0=");
  assert(!strcmp(failedExpression,"8/0") && !strcmp(dv,"ERR"));
  keys("C");
  for(int science=0;science<2;science++){
    if(science)keys("f");
    for(byte row=0;row<cMaxRows;row++)for(byte col=0;col<4;col++){
      cRow=row;cCol=col;
      display.clearDisplay();drawCalc(0);
#ifdef SIM_DISPLAY
      for(byte i=0;i<cMaxRows;i++)for(byte j=0;j<4;j++){
        int x=calcui::keyX(j),y=calcui::keyY(i,cEng);
        // One row just inside the key border, above the tallest legend.
        int lit=0;
        for(int k=3;k<11;k++){
          int v=63-x-k;
          lit+=(display.getBuffer()[y+1+128*(v/8)]>>(v%8))&1;
        }
        assert(lit==((row==i && col==j)?8:0));
      }
#endif
    }
  }
#ifdef SIM_DISPLAY
  display.clearDisplay();
  assert(calcui::formula(0,3,wide,false));
  byte still[1024];memcpy(still,display.getBuffer(),1024);
  tick+=3100;display.clearDisplay();calcui::formula(0,3,wide,false);
  assert(!memcmp(still,display.getBuffer(),1024));
  display.clearDisplay();calcui::formula(0,3,"-1.2345678e-102*-1.2345678e+103",false);
  assert(memcmp(still,display.getBuffer(),1024));
#endif
  keys("C");
}
