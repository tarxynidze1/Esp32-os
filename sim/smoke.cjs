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
    await page.evaluate(()=>{window.requestAnimationFrame=()=>0});
    await page.setContent(fs.readFileSync(path.join(__dirname,'pocket.html'),'utf8'));
    await page.waitForFunction(()=>ready,null,{polling:50,timeout:5000});
    const shots=await page.evaluate(()=>{
      const shots={};
      function run(n){while(n--)draw(last+32)}
      function key(k,n=3){press(k,true);run(n);press(k,false);run(15)}
      function shot(name){
        const data=ctx.getImageData(0,0,canvas.width,canvas.height).data;
        if(!data.some(x=>x)) throw Error('Empty screen '+name);
        shots[name]=canvas.toDataURL().split(',')[1];
      }
      run(10);shot('boot');run(16);shot('home');
      key(4,22);shot('settings');key(0);key(4);shot('system');key(2);
      key(0);key(4);shot('paper');key(4);key(2);
      for(const id of [0,1,10,3,7,8,2,4,5,6,9,11,12]){
        if(id===2){key(3);shot('games')}
        key(4);
        if(screenId!==id)throw Error('Expected '+id+' got '+screenId);
        if(id===3){shot('scan');run(24)}
        if(id===2){shot('start');key(4);run(36)}
        shot('app'+id);
        if(id===0){key(0);shot('digital');key(3);key(4);shot('chrono');key(4);key(3);shot('set');key(3);shot('timer')}
        if(id===1){
          key(4);key(1);key(1);key(1);key(2);key(4);key(3);
          key(1);key(1);key(4);key(0);key(0);key(2);key(2);key(4);
          shot('result');key(1);key(3);key(4);shot('scientific');key(0);shot('history');
        }
        if(id===10){
          key(4);shot('editor');
          for(let n=0;n<2;n++){key(4);key(0);key(2);key(2);key(4)}
          key(3);run(48);shot('done');key(4);shot('actions');
          key(1);key(1);key(4);shot('read');key(2);key(1);key(4);shot('delete');
        }
        if(id===3){key(4);shot('password');key(0);key(4);shot('symbols');key(3);key(4);
          key(1);key(4);shot('network')}
        if(id===7){$('#ble').checked=true;run(10);shot('mouse');$('#ble').checked=false}
        if(id===8){key(4);shot('cube');key(4);key(1);key(4);shot('balls');key(4);key(1);key(4);shot('level');$('#sensor').checked=false;run(12);shot('missing');$('#sensor').checked=true}
        if(id===11){run(480);shot('solution')}
        if(id===2){key(4);shot('racePause');key(4);run(350);shot('raceEnd')}
        if(id===9){run(140);shot('wave')}
        if(id===4){key(4);shot('pause')}
        if(id===5){key(4);shot('place');key(4,22)}
        key(4,22);
        if(screenId!==-1) throw Error('Exit failed for '+id);
        key(1);
      }
      return shots;
    });
    await page.locator('[data-k="4"]').tap();
    await page.evaluate(()=>{for(let i=0;i<20;i++)draw(last+32)});
    if(await page.evaluate(()=>screenId!==2))throw Error('Touch input failed');
    for(const [width,height] of [[320,568],[390,844],[768,1024]]){
      await page.setViewportSize({width,height});
      if(await page.evaluate(()=>document.documentElement.scrollWidth>innerWidth))
        throw Error('Horizontal overflow at '+width);
    }
    if(errors.length)throw Error(errors.join('\n'));
    if(process.argv[2]){
      fs.mkdirSync(process.argv[2],{recursive:true});
      for(const [name,png] of Object.entries(shots))
        fs.writeFileSync(path.join(process.argv[2],name+'.png'),Buffer.from(png,'base64'));
    }
    console.log('Opened and exited 13 apps. Checked '+Object.keys(shots).length+' frames.');
  } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
