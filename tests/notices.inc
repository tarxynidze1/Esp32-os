void testNoticesReview(){
#ifdef SIM_DISPLAY
  // A background timer or save failure must not mask a keyboard, the selected
  // answer, a dialog's action or a paused game's Resume button.
  motion=false;tick=3000;
  auto exercise=[](AppMode app,int top){
    activeApp=app;targetCameraX=cameraX=64;
    byte before[1024];
    toastText=nullptr;
    tick+=32;loop();memcpy(before,display_buf,sizeof(before));
    notifyUser("Time up!");
    tick+=32;loop();
    assert(memcmp(before,display_buf,sizeof(before)));
    for(int page=0;page<8;page++)for(int y=top;y<128;y++)
      if(before[128*page+y]!=display_buf[128*page+y]){
        fprintf(stderr,"Notice covered app %d at row %d, page %d\n",app,y,page);
        assert(false);
      }
    tick+=1500;loop();assert(!toastText);
  };
  for(int paper:{0,1}){
    theme=paper;
    cClear();cEng=true;cMaxRows=6;exercise(M_CALC,9);
    nSt=N_EDIT_TITLE;nKbdBuf[0]=0;exercise(M_NOTES,9);
    nSt=N_DEL;nSel=0;nActSel=1;exercise(M_NOTES,14);
    wSt=W_KEYBOARD;wCt=1;wSel=0;wNet[0].ssid="Library";exercise(M_WIFI,11);
    mathInit();exercise(M_MATH,14);
    racerInit();paused=true;exercise(M_RACER,18);
    tetrisInit();exercise(M_TETRIS,11);
    snakeInit();snakeReady=false;snakePausedAt=tick;exercise(M_SNAKE,10);
    paused=false;
  }
#endif
}
