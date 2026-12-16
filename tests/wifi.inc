// Drive the same Wi-Fi state machine used by the board. No network traffic.
void testWifiReview(){
  memset(btnJustPressed,0,sizeof(btnJustPressed));
  memset(btnJustReleased,0,sizeof(btnJustReleased));
  memset(btnState,0,sizeof(btnState));
  selLongFired=false;
  auto press=[](int key){
    btnJustPressed[key]=true;
    loopWifi();
    btnJustPressed[key]=false;
  };
  auto ok=[](){
    btnState[4]=false;
    btnJustReleased[4]=true;
    loopWifi();
    btnJustReleased[4]=false;
  };

  // Control characters cannot move the GFX cursor. Count display cells,
  // including Russian UTF-8 and the truncated final sequence, not bytes.
  wifiui::Name name("Ёж_сеть_01");
  assert(name.length==10 && name.glyphs[0]==192 && name.glyphs[1]==166);
  wifiui::Name unsafe("A\nB\rC\tD\xd0");
  assert(unsafe.length==8 && !memcmp(unsafe.glyphs,"A?B?C?D?",8));

  // OK pressed during a scan must not select the first result on release.
  wSt=W_START_SCAN;wCt=12;wSel=11;WiFi.result=3;
  loopWifi();
  assert(wSt==W_SCANNING && !wCt && !wSel);
  tick+=1000;
  btnState[4]=true;press(4);ok();
  assert(wSt==W_LIST && wCt==3 && !wSel);
  press(0);assert(wSel==0);
  press(1);press(1);press(1);assert(wSel==2);
  press(0);press(1);assert(wSel==2);
  btnState[4]=true;press(0);ok();
  assert(wSt==W_LIST && wSel==1);
  btnJustPressed[1]=true;ok();btnJustPressed[1]=false;
  assert(wSt==W_LIST && wSel==2);

  const String ssid="123456789012345678901234567890AB";
  wNet[2].ssid=ssid;
#ifdef SIM_DISPLAY
  // The last character of a 32-byte name must fit in the details area,
  // including for names with identical prefixes and Motion disabled.
  display.setRotation(3);display.setTextColor(WHITE);
  byte original[1024];
  display.clearDisplay();
  wifiui::Name(ssid).full(0,87);
  memcpy(original,display.getBuffer(),sizeof(original));
  String other=ssid;other[31]='C';
  display.clearDisplay();
  wifiui::Name(other).full(0,87);
  bool different=false;
  for(int y=0;y<128;y++)for(int page=0;page<8;page++){
    int address=128*page+y;
    byte value=display.getBuffer()[address];
    if(y<71 || y>105)assert(!value && !original[address]);
    if(original[address]!=value){
      assert(y>=98 && page==1);
      different=true;
    }
  }
  assert(different);
#endif
  ok();assert(wSt==W_KEYBOARD && wSel==2);
  btnState[4]=true;press(3);ok();
  assert(vkC==1 && !wPwd[0]);
  vkR=3;vkC=2;ok();assert(wSt==W_KEYBOARD && !wPwd[0]);
  vkR=0;vkC=1;
  ok();assert(!strcmp(wPwd,"2"));
  vkR=3;vkC=1;
  btnJustPressed[3]=true;ok();btnJustPressed[3]=false;
  assert(wSt==W_KEYBOARD && vkC==2 && !strcmp(wPwd,"2"));
  vkR=4;vkC=0;ok();assert(vkPage==KEY_PAGES-1);
  press(2);ok();assert(vkPage==0);
  press(2);ok();assert(wSt==W_LIST && wSel==2);
  for(char c:wPwd)assert(!c);

  // The actual request must retain the complete name and clear all 64 key bytes.
  ok();
  for(int n=0;n<64;n++)ok();
  assert(strlen(wPwd)==63);
  vkR=3;vkC=2;ok();
  assert(wSt==W_CONNECTING && WiFi.network==ssid);
  for(char c:wPwd)assert(!c);
  int requests=syncRequests;
  btnState[4]=true;press(4);ok();
  assert(wSt==W_CONNECTED && syncRequests==requests+1);
  WiFi.network="other";tick+=1000;loopWifi();
  assert(wSt==W_FAILED && wSel==2);
  ok();assert(wSt==W_KEYBOARD && wSel==2 && !wPwd[0]);
  vkR=4;vkC=1;ok();
  press(0);assert(wSel==1);
  tick=UINT32_MAX-400;
  ok();assert(wSt==W_CONNECTING && WiFi.network==wNet[1].ssid);
  WiFi.network="other";tick+=1400;loopWifi();
  assert(wSt==W_CONNECTING && syncRequests==requests+1);
  tick+=15000;loopWifi();
  assert(wSt==W_FAILED && wSel==1 && !strcmp(wifiError,"Timed out"));
  ok();assert(wSt==W_CONNECTING && WiFi.network==wNet[1].ssid);
  loopWifi();assert(wSt==W_CONNECTED && syncRequests==requests+2);
  WiFi.disconnect();loopWifi();assert(wSt==W_FAILED);
  press(2);assert(wSt==W_START_SCAN);
  WiFi.result=WIFI_SCAN_FAILED;loopWifi();tick+=1000;loopWifi();
  assert(wSt==W_FAILED && !wCt && !wSel);
  ok();assert(wSt==W_START_SCAN);
  WiFi.result=0;loopWifi();tick+=1000;loopWifi();
  assert(wSt==W_LIST && !wCt);
  ok();assert(wSt==W_START_SCAN);

  // A hidden row has no usable target. Never solicit a key for it.
  wSt=W_LIST;wCt=1;wSel=0;wNet[0].ssid="";wNet[0].locked=true;
  const String previous=WiFi.network;
  ok();
  assert(wSt==W_START_SCAN && WiFi.network==previous && !wPwd[0]);
}
