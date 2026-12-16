// Exercise the real Notes handlers and the whole 512-byte EEPROM image.
void testNotesReview() {
  const auto savedEEPROM=EEPROM;
  const bool priorStorage=haveStorage;
  haveStorage=true;
  memset(notes,0,sizeof(notes));
  EEPROM.put(30,notes);
  notesInit();
  auto tap=[](byte key){
    bool &button=key==4?btnJustReleased[4]:btnJustPressed[key];
    button=true;loopNotes();button=false;
  };
  auto type=[&](const char *text){
    for(;*text;++text){
      char symbol=*text==' '?'_':*text;
      int index=0;
      while(index<40 && N_KBD_LAYOUT[index/5][index%5]!=symbol)++index;
      assert(index<40);
      nKbdX=index%5;nKbdY=index/5;tap(4);
    }
  };
  tap(4);assert(nSt==N_EDIT_TITLE);
  tap(0);tap(2);assert(nKbdX==4 && nKbdY==7);
  tap(1);tap(3);assert(!nKbdX && !nKbdY);
  type("sketchbook9overflow");
  assert(!strcmp(nKbdBuf,"sketchbook9"));
  type("V");assert(nSt==N_EDIT_TEXT && !nKbdBuf[0]);
  const char* text="abcde fghij klmno pqrst uvwxy z";
  type(text);type("too long");
  assert(!strcmp(nKbdBuf,text));
  type("<z");
  const auto pristine=EEPROM;
  EEPROM.commitOK=false;
  type("V");
  assert(nSt==N_EDIT_TEXT && !notes[0].inUse && !strcmp(nKbdBuf,text));
  assert(!memcmp(pristine.data,EEPROM.data,sizeof(EEPROM.data)));
  drawNotes(0);
  EEPROM.commitOK=true;tap(4);
  memset(notes,0,sizeof(notes));loadScoresAndNotes();
  assert(nSt==N_LIST && nSel==0 && notes[0].inUse);
  assert(!strcmp(notes[0].title,"sketchbook9") && !strcmp(notes[0].text,text));
#ifdef SIM_DISPLAY
  // At 64 pixels the 11th title byte used to disappear in all four views.
  const bool priorMotion=motion;
  motion=false;display.setRotation(3);
  for(auto view:{N_LIST,N_ACTION,N_LOOK,N_DEL}){
    byte image[1024];
    nSt=view;nActSel=0;
    display.clearDisplay();drawNotes(0);
    memcpy(image,display.getBuffer(),sizeof(image));
    notes[0].title[10]='8';
    display.clearDisplay();drawNotes(0);
    assert(memcmp(image,display.getBuffer(),sizeof(image)));
    notes[0].title[10]='9';
  }
  motion=priorMotion;notesInit();
#endif
  tap(3);loadScoresAndNotes();assert(notes[0].isTicked);
  tap(4);tap(4);type("<X"); // cancel an edit
  assert(nSt==N_LIST && !strcmp(notes[0].text,text));
  tap(4);tap(1);tap(4);type("<8V"); // rename, preserving body + check
  loadScoresAndNotes();
  assert(!strcmp(notes[0].title,"sketchbook8") && !strcmp(notes[0].text,text) && notes[0].isTicked);
  for(int i=1;i<MAX_NOTES;++i){
    tap(1);tap(4);assert(nSt==N_EDIT_TITLE);
    char name[]={'n',char('0'+i),'V','V',0};
    type(name);assert(nSel==i && nSt==N_LIST);
  }
  tap(1);assert(nSel==MAX_NOTES-1);
  tap(0);tap(0);assert(nSel==2);
  const auto full=EEPROM;
  EEPROM.commitOK=false;
  tap(3);assert(!notes[2].isTicked);
  assert(!memcmp(full.data,EEPROM.data,sizeof(EEPROM.data)));
  drawNotes(0);
  tap(4);tap(1);tap(1);tap(1);tap(4);
  assert(nSt==N_DEL && nActSel==0);
  // An arrow and OK in the same poll can move focus but never delete.
  btnJustPressed[3]=true;tap(4);btnJustPressed[3]=false;
  assert(nSt==N_DEL && !strcmp(notes[2].title,"n2"));
  tap(2);tap(4);assert(nSt==N_LIST && !strcmp(notes[2].title,"n2"));
  tap(4);tap(1);tap(1);tap(1);tap(4);tap(3);tap(4);
  assert(nSt==N_DEL && nActSel==0 && !strcmp(notes[2].title,"n2"));
  assert(!memcmp(full.data,EEPROM.data,sizeof(EEPROM.data)));
  drawNotes(0);
  EEPROM.commitOK=true;
  tap(3);tap(4);loadScoresAndNotes();
  assert(nSt==N_LIST && !strcmp(notes[2].title,"n3") && !strcmp(notes[3].title,"n4"));
  assert(!notes[4].inUse && !notes[4].title[0]);
  for(size_t i=0;i<sizeof(EEPROM.data);i++)
    if(i<30 || i>=30+5*46)assert(EEPROM.data[i]==savedEEPROM.data[i]);

  // A device without EEPROM still supports temporary notes.
  const auto beforeRam=EEPROM;
  haveStorage=false;notesInit();tap(3);
  assert(!notes[0].isTicked && !memcmp(beforeRam.data,EEPROM.data,sizeof(EEPROM.data)));
  drawNotes(0);
  tap(1);tap(1);tap(1);tap(1);tap(4);
  type("   VV");assert(!strcmp(notes[4].title,"note") && !notes[4].text[0]);
  assert(!memcmp(beforeRam.data,EEPROM.data,sizeof(EEPROM.data)));
  EEPROM=savedEEPROM;haveStorage=priorStorage;
  loadScoresAndNotes();notesInit();toastText=nullptr;
}
