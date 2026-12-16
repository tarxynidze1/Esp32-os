// Run after sim/build.sh with Node.js and Playwright.
const {chromium}=require('playwright');
const fs=require('node:fs');
const path=require('node:path');
(async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined});
  try {
    const page=await browser.newPage({viewport:{width:390,height:844},hasTouch:true});
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    // Advance virtual time explicitly, independent of host rendering speed.
    await page.context().setOffline(true);
    await page.evaluate(()=>{window.requestAnimationFrame=()=>0});
    await page.setContent(fs.readFileSync(path.join(__dirname,"pocket.html"),"utf8"));
    await page.waitForFunction(()=>ready,null,{polling:50,timeout:5000});
    const sketch=await page.evaluate(async()=>{
      const response=await fetch(document.querySelector('#sketch').href);
      return response.text();
    });
    if(sketch!==fs.readFileSync(path.join(__dirname,'../Esp32os.ino'),'utf8'))
      throw Error('Embedded sketch differs from firmware source');
    const shots=await page.evaluate(light=>{
      const shots={};
      function run(n){while(n--)draw(last+32)}
      function key(k,n=3){press(k,true);run(n);press(k,false);run(15)}
      function shot(name){
        const data=ctx.getImageData(0,0,canvas.width,canvas.height).data;
        if(!data.some(x=>x)) throw Error('Empty screen '+name);
        shots[name]=canvas.toDataURL().split(',')[1];
      }
      // Check the actual GFX framebuffer. Each key sits in a 16-by-16
      // cell with an unlit one-pixel margin on all four sides.
      function checkKeys(rows){
        const top=rows===6?30:46;
        const alpha=ctx.getImageData(0,0,64,128).data;
        const lit=(x,y)=>(alpha[(y*64+x)*4+3]!==0)!==light;
        let selected=0;
        for(let r=0;r<rows;r++)for(let c=0;c<4;c++){
          let left=16,up=16,right=-1,down=-1,ink=0;
          for(let y=0;y<16;y++)for(let x=0;x<16;x++){
            if(!lit(c*16+x,top-1+16*r+y))continue;
            left=Math.min(left,x);up=Math.min(up,y);
            right=Math.max(right,x);down=Math.max(down,y);
            if(x>=3 && x<=12 && y>=3 && y<=12)ink++;
          }
          if(left!==1||up!==1||right!==14||down!==14)
            throw Error('Key bounds '+[rows,r,c,left,up,right,down]);
          if(ink===0||ink===100)throw Error('Missing legend '+[rows,r,c]);
          if(ink>50)selected++;
        }
        if(selected!==1)throw Error('Expected one highlighted key');
      }
      run(10);shot('boot');run(16);shot('home');
      key(4,22);shot('settings');key(0);key(4);shot('system');key(2);
      key(0);key(4);shot('paper');
      // Match the refresh count across palettes, including cursor blink.
      if(!light)key(4);else run(18);
      key(2);
      key(4,22);key(1);key(1);key(1);
      for(const style of ['list','grid','orbit']){
        key(4);key(2);shot(style);key(4,22);key(1);key(1);key(1);
      }
      key(2);
      for(const id of [0,1,9,3,6,7,2,4,5,8,10]){
        if(id===2){key(3);shot('games')}
        if(id===4)shot('blocksMenu');
        key(4);
        if(screenId!==id)throw Error('Expected '+id+' got '+screenId);
        if(id===3){shot('scan');run(24)}
        if(id===2){shot('start');key(4);run(36);shot('raceFar');run(19)}
        shot('app'+id);
        if(id===0){key(0);shot('digital');key(3);key(4);shot('chrono');key(0);shot('lap');key(4);key(3);shot('set');key(4);shot('minutes');key(3);shot('timer');key(4);run(32);shot('counting');key(4);shot('timerPaused')}
        if(id===1){
          checkKeys(5);
          key(4);key(1);key(1);key(1);key(2);key(4);key(3);
          key(1);key(1);key(4);key(0);key(0);key(2);key(2);key(4);
          shot('result');key(1);key(3);key(4);shot('scientific');
          checkKeys(6);
          // fx stays focused on the bottom row. Wrap down to the functions,
          // square 14, take the root, then recall 196 from the middle row.
          const value=()=>ctx.getImageData(0,9,64,16).data.join(',');
          const original=value();
          key(1);key(2);key(2);key(4);
          const squared=value();shot('squared');
          key(2);key(4);
          if(original===squared || value()!==original)throw Error('Square/root round trip failed');
          key(0);shot('history');
          const focusRow=()=>{
            const alpha=ctx.getImageData(1,0,1,128).data;
            return [23,54,85].map(y=>(alpha[y*4+3]!==0)!==light).join();
          };
          if(focusRow()!=='false,false,true')throw Error('Latest answer not selected');
          key(0);shot('recall');
          if(focusRow()!=='false,true,false')throw Error('Middle answer not selected');
          key(4);shot('recalled');checkKeys(6);
          if(value()!==squared)throw Error('Recalled answer differs from selected result');
        }
        if(id===9){
          key(4);shot('editor');
          // Exercise the real 5x8 keyboard, including space and wrapped travel.
          function typeNote(text,name){
            let row=0,col=0;
            const layout='abcdefghijklmnopqrstuvwxyz0123456789 <VX';
            for(const ch of text+'V'){
              const index=layout.indexOf(ch),r=Math.floor(index/5),c=index%5;
              if(index<0)throw Error('Missing keyboard character');
              while(row!==r){
                const down=(r-row+8)%8<=4;
                key(down?1:0);row=(row+(down?1:7))%8;
              }
              while(col!==c){
                const right=(c-col+5)%5<=2;
                key(right?3:2);col=(col+(right?1:4))%5;
              }
              if(ch==='V')shot(name);
              key(4);
            }
          }
          typeNote('ideas','noteTitle');
          $('#fault').checked=true;
          typeNote('draw a new clock face','noteBody');shot('saveFailed');
          const draft=()=>ctx.getImageData(0,11,64,116).data.join(',');
          const before=draft();run(25);
          if(draft()!==before)throw Error('Failed save lost draft or selection');
          $('#fault').checked=false;key(4);
          shot('saved');key(3);
          // The save notice can change the heading, never cover the two shortcuts.
          const footer=()=>ctx.getImageData(0,106,64,22).data.join(',');
          const withNotice=footer();
          run(48);shot('done');
          if(withNotice!==footer())throw Error('Note confirmation obscures shortcuts');
          key(4);shot('actions');
          key(1);key(1);key(4);shot('read');key(2);key(1);key(4);shot('delete');key(3);shot('confirm');key(2);key(4);shot('cancelled');
        }
        if(id===3){
          key(4);shot('password');key(4);key(3);key(4);key(2);shot('masked');
          key(0);key(4);shot('symbols');key(3);key(4);
          key(1);key(4);shot('network');
          const scan=(scene,k=2)=>{$('#networks').value=scene;key(k);run(32)};
          // Both names use all 32 bytes. Only the last digit changes.
          const detail=y=>ctx.getImageData(0,y,64,34).data.join(',');
          scan(1,4);shot('ssid1');const first=detail(71);
          key(1);shot('ssid2');const second=detail(71);
          if(first===second)throw Error('SSID suffix missing in details');
          key(1);shot('cyrillic');key(1);shot('cyrillicNext');
          key(0);key(0);
          if(detail(71)!==second)throw Error('Wrong SSID after reversing across pages');
          key(4);shot('ssidOnline');
          if(detail(20)!==second)throw Error('Online SSID differs from selection');
          scan(2,4);shot('emptyScan');
          scan(3,4);shot('scanError');
          scan(4,4);key(1);key(4);run(230);shot('joining');
          run(280);shot('timeout');
          $('#networks').value=0;key(4);shot('retried');
          if(shots.retried!==shots.network)throw Error('Retry switched networks');
          $('#networks').value=5;run(15);shot('linkLost');
          if(new Set(['emptyScan','scanError','joining','timeout','linkLost','retried']
             .map(k=>shots[k])).size!==6)throw Error('Missing Wi-Fi status');
          $('#networks').value=0;
        }
        if(id===6){
          $('#ble').checked=true;run(10);shot('mouse');
          for(const [button,name] of [[3,'rightButton'],[4,'leftButton'],[0,'scrollUp'],[1,'scrollDown']]){
            press(button,true);run(4);shot(name);press(button,false);run(3);
          }
          if(new Set(['mouse','leftButton','rightButton','scrollUp','scrollDown'].map(k=>shots[k])).size!==5)
            throw Error('Indistinguishable mouse controls');
          press(4,true);run(3);press(2,true);run(3);press(2,false);run(20);
          if(screenId!==6)throw Error('Drag exited the mouse app');
          shot('mouseDrag');press(4,false);run(4);
          press(0,true);press(1,true);run(5);shot('mouseZero');
          press(0,false);press(1,false);run(40);
          $('#sensor').checked=false;run(5);shot('mouseNoTilt');
          $('#sensor').checked=true;run(5);shot('mouseRecovered');
          if(shots.mouseRecovered!==shots.mouse || shots.mouseZero===shots.mouse ||
             shots.mouseDrag===shots.leftButton || shots.mouseNoTilt===shots.mouse)
            throw Error('Wrong drag, calibration or sensor status');
          key(2);shot('speed');$('#ble').checked=false;
        }
        if(id===7){
          key(4);shot('cube');
          $('#ax').value=-60;$('#ay').value=110;run(16);shot('rotated');
          $('#ax').value=$('#ay').value=0;key(4);key(1);key(4);shot('balls');
          $('#ax').value=170;$('#ay').value=-150;run(36);shot('roll');
          if(shots.balls===shots.roll)throw Error('Stationary balls under tilt');
          $('#ax').value=$('#ay').value=0;
          key(4);key(1);key(4);shot('level');
          $('#ax').value=120;$('#ay').value=-80;run(16);shot('tilted');
          press(0,true);press(1,true);run(4);shot('zeroLevel');
          press(0,false);press(1,false);run(40);shot('calibrated');
          if(shots.level!==shots.calibrated || shots.tilted===shots.level)
            throw Error('Level did not return to neutral after calibration');
          $('#sensor').checked=false;run(12);shot('missing');
          $('#sensor').checked=true;run(6);shot('sensorRecovered');
          if(shots.sensorRecovered!==shots.level)throw Error('Stale reading on recovery');
          $('#ax').value=$('#ay').value=0;
        }
        if(id===10){
          key(1);shot('answer');run(480);shot('solution');
          key(4);key(4);shot('attempt');
        }
        if(id===5){
          key(4);run(36);key(3);shot('snakePlay');key(4);shot('snakePause');
          key(2);run(165);shot('snakePauseStable');
          if(shots.snakePlay===shots.snakePause || shots.snakePause!==shots.snakePauseStable)
            throw Error('Snake failed to freeze during pause');
          key(4);run(80);shot('snakeEnd');
          // Retry in one tap. Turn twice before the first movement tick.
          press(4,true);run(3);press(4,false);run(1);
          press(2,true);run(1);press(2,false);run(1);
          press(1,true);run(1);press(1,false);run(18);shot('snakeCorner');
          const point=(x,y)=>!!ctx.getImageData(x,y,1,1).data[3]!==light;
          if(!point(27,83) || point(23,79) || point(31,75))
            throw Error('Snake missed rapid left/down after Retry');
        }
        if(id===2){
          function playerX(){
            const pixels=ctx.getImageData(0,122,64,1).data;
            const points=[];
            for(let x=3;x<61;x++)if(!!pixels[x*4+3]!==light)points.push(x);
            return points.reduce((a,b)=>a+b,0)/points.length;
          }
          key(4);shot('racePause');key(4);run(350);shot('raceEnd');
          key(4);shot('raceRetry');
          if(shots.raceEnd===shots.raceRetry)throw Error('Racer did not retry');
          const initial=playerX();
          press(2,true);run(7);press(2,false);run(5);
          const left=playerX();
          if(!(left<initial-5))throw Error('Racer did not steer left');
          press(3,true);run(14);press(3,false);run(5);
          if(!(playerX()>left+10))throw Error('Racer did not steer right');
          key(4);shot('raceSteeredPause');run(10);shot('racePauseStable');
          if(shots.raceSteeredPause!==shots.racePauseStable)throw Error('Racer advanced while paused');
        }
        if(id===8){
          const box=canvas.getBoundingClientRect();
          if(box.width<290 || Math.abs(box.width-2*box.height)>1)throw Error('Landscape display size');
          key(3);shot('classicTitle');key(4);shot('classic');
          key(4,22);key(4);key(2);key(4);shot('foundry');
          if(canvas.width!==128 || canvas.height!==64)throw Error('Landscape lost after reopening DOOM');
          press(0,true);press(1,true);run(6);shot('map');
          press(3,true);run(100);press(3,false);run(5);shot('mapStill');
          if(shots.map!==shots.mapStill)throw Error('Pause map changed while paused');
          key(4);shot('mapResume');
          if(shots.map===shots.mapResume)throw Error('Pause chord triggered twice');
          press(0,false);press(1,false);run(115);shot('wave');
          press(3,true);run(12);press(3,false);run(7);shot('passage');
          key(0);shot('turn');
        }
        if(id===4){
          // Measure the first falling piece, excluding the walls and ghost.
          function piece(){
            const data=ctx.getImageData(0,26,64,50).data;
            let left=64,top=50;
            for(let y=0;y<50;y++)for(let x=2;x<61;x++){
              if(!!data[(x+y*64)*4+3]===light)continue;
              left=Math.min(left,x);top=Math.min(top,y);
            }
            if(left===64)throw Error('Missing falling piece');
            return {left,top};
          }
          const first=piece();
          press(2,true);run(1);
          if(piece().left!==first.left-6)throw Error('Block did not move left');
          press(3,true);run(1);press(2,false);run(1);press(3,false);run(2);
          if(piece().left!==first.left)throw Error('Lost block reversal');
          press(1,true);run(1);press(1,false);run(2);
          if(piece().top!==first.top+5)throw Error('Soft drop was not one row');
          shot('blockTap');key(4);shot('blockPaused');
          press(3,true);press(1,true);run(36);shot('blockStill');
          if(shots.blockPaused!==shots.blockStill)throw Error('Unstable block pause');
          key(4);shot('blockResume');press(3,false);press(1,false);run(1);
          if(shots.blockTap!==shots.blockResume)throw Error('Block advanced in pause');
          key(2,18);
          if(piece().left!==2)throw Error('Block did not repeat to wall');
          key(1,40);key(3,18);key(1,40);key(0);key(1,38);
          shot('stack');key(4);shot('pause');
        }
        key(4,22);
        if(screenId!==-1) throw Error('Exit failed for '+id);
        if(canvas.width!==64 || canvas.height!==128)
          throw Error('Portrait not restored on exit from '+id);
        key(1);
      }
      for(const [a,b] of [['delete','confirm'],['set','minutes'],['mouse','rightButton'],
                        ['password','masked'],['cube','rotated'],['timer','counting']]){
        if(shots[a]===shots[b])throw Error('No visible response: '+b);
      }
      return shots;
    },!!process.env.PAPER);
    await page.locator('[data-k="4"]').tap();
    await page.evaluate(()=>{draw(last+100);for(let i=0;i<20;i++)draw(last+32)});
    if(await page.evaluate(()=>screenId!==2))throw Error('Touch input failed');
    // Exercise real keyboard events, including overlapping keys and hold-to-exit.
    const advance=n=>page.evaluate(n=>{while(n--)draw(last+32)},n);
    await page.keyboard.down('ArrowLeft');
    await page.keyboard.down('ArrowUp');
    await advance(5);
    if(!await page.evaluate(()=>held[0]&&held[2]))throw Error('Missing chord');
    await page.keyboard.up('ArrowUp');
    await page.keyboard.up('ArrowLeft');
    await page.keyboard.down('Enter');await advance(23);
    await page.keyboard.up('Enter');await advance(12);
    if(await page.evaluate(()=>screenId!==-1))throw Error('Keyboard exit failed');
    for(const [width,height] of [[320,568],[390,844],[768,1024]]){
      await page.setViewportSize({width,height});
      if(await page.evaluate(()=>document.documentElement.scrollWidth>innerWidth ||
        document.querySelector('.pad').getBoundingClientRect().bottom>innerHeight))
        throw Error('Device overflow at '+width);
    }
    // Diagnostic fixtures can mutate game state. Capture them only after
    // normal navigation, gestures and return-to-menu checks are finished.
    Object.assign(shots,await page.evaluate(light=>{
      const shots={};
      if(Module._proof){
        const previews=new Set();
        for(let i=0;i<Module._proofCount();i++){
          window.proofPage=i;
          draw(last+32);
          const data=ctx.getImageData(0,0,canvas.width,canvas.height).data;
          if(!data.some(x=>x))throw Error('Empty fixture '+i);
          shots['proof'+i]=canvas.toDataURL().split(',')[1];
          if(i>=35 && i<42){
            // Compare only the preview, not the changing score or board.
            const area=ctx.getImageData(45,11,18,14).data;
            const bits=area.filter((_,k)=>k%4===3);
            if(bits.filter(alpha=>!!alpha!==light).length!==36)
              throw Error('Wrong palette or clipped preview '+i);
            previews.add(bits.join(','));
          }
        }
        if(previews.size!==7)throw Error('Repeated next-piece preview');
        if(shots.proof44===shots.proof45)throw Error('Both skylines look identical');
        if(shots.proof23!==shots.proof24)throw Error('Masked passwords differ');
      }
      window.proofPage=null;
      return shots;
    },!!process.env.PAPER));
    if(errors.length)throw Error(errors.join('\n'));
    if(process.argv[2]){
      fs.mkdirSync(process.argv[2],{recursive:true});
      for(const [name,png] of Object.entries(shots))
        fs.writeFileSync(path.join(process.argv[2],name+'.png'),Buffer.from(png,'base64'));
    }
    console.log('Opened and exited 11 apps. Checked '+Object.keys(shots).length+' frames.');
  } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
