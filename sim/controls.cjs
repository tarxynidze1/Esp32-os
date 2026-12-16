// Test the deliverable (no PROOF) without an HTTP server or a live network.
const {chromium}=require('playwright');
const fs=require('node:fs');
const assert=require('node:assert/strict');

(async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined});
  try{
    const context=await browser.newContext({viewport:{width:1180,height:800},hasTouch:true});
    const page=await context.newPage();
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    page.on('request',r=>{if(/^https?:/.test(r.url()))errors.push(r.url())});
    await page.context().setOffline(true);
    await page.evaluate(()=>window.requestAnimationFrame=()=>0);
    await page.setContent(fs.readFileSync(__dirname+'/pocket.html','utf8'));
    const run=n=>page.evaluate(n=>{while(n--)draw(last+32)},n);
    const boot=async()=>{
      await page.waitForFunction(()=>ready,null,{polling:50,timeout:6000});
      await run(32);
    };
    const app=()=>page.evaluate(()=>screenId);
    const keys=(...sequence)=>page.evaluate(sequence=>{
      function step(n){while(n--)draw(last+32)}
      for(const k of sequence){
        const key=k==='hold'?4:k;
        press(key,true);step(k==='hold'?22:3);press(key,false);step(12);
      }
    },sequence);
    const pixels=()=>page.evaluate(()=>canvas.toDataURL());
    const layout=async(width,height,wide)=>{
      await page.setViewportSize({width,height});
      const valid=await page.evaluate(wide=>{
        const bounds=el=>el.getBoundingClientRect();
        const oled=bounds(canvas),glass=bounds($('.screen'));
        const pad=keys.map(bounds);
        return canvas.width===(wide?128:64) && canvas.height===(wide?64:128) &&
          Math.abs(oled.width/oled.height-(wide?2:0.5))<.01 &&
          oled.left>=glass.left+5 && oled.right<=glass.right-5 &&
          oled.top>=glass.top+5 && oled.bottom<=glass.bottom-5 &&
          document.documentElement.scrollWidth<=innerWidth &&
          pad.every(b=>b.height>=44 && b.width>=44 && b.bottom<=innerHeight &&
            (b.left>glass.right || b.top>glass.bottom));
      },wide);
      assert(valid,`Device bounds at ${width} × ${height} / ${wide?'landscape':'portrait'}`);
    };
    await boot();
    assert.equal(await app(),-1);
    const sizes=[[320,568],[375,667],[390,844],[480,320],[667,375],[831,600],[1366,768]];
    for (const [w,h] of sizes)await layout(w,h,false);
    await keys(3,1,1,1,4);
    assert.equal(await app(),8);
    for (const [w,h] of sizes)await layout(w,h,true);
    await keys('hold',2);
    assert.match(await page.innerText('#shortcuts'),/настройки/i);
    // Both taps occur before the next animation frame.
    await page.keyboard.press('ArrowDown');
    await page.keyboard.press('ArrowDown');
    await run(12);await keys(4);
    assert.equal(await app(),9,'Two quick taps must select Notes');
    assert(await page.evaluate(()=>!Module._proof),'Build without PROOF for this test');
    await keys('hold',0,0);

    // Loss of focus and cancelled touches must not trigger confirmation.
    await page.keyboard.down('Enter');await run(3);
    await page.evaluate(()=>window.dispatchEvent(new Event('blur')));
    await page.keyboard.up('Enter');await run(24);
    assert.equal(await app(),-1);
    const ok=page.locator('[data-k="4"]');
    await ok.hover();await page.mouse.down();await run(3);
    await ok.dispatchEvent('pointercancel',{pointerId:1});
    await page.mouse.up();await run(22);assert.equal(await app(),-1);
    // Releasing one source must not release another for the same key.
    await ok.hover();await page.keyboard.down('Enter');
    await page.mouse.down();await page.mouse.up();
    assert(await page.evaluate(()=>held[4]));
    await run(24);await page.keyboard.up('Enter');await run(14);
    assert.equal(await app(),-2);await keys(2);
    await page.focus('#ax');
    await page.keyboard.press('ArrowRight');await run(8);
    assert.equal(await page.inputValue('#ax'),'1');
    await page.focus('#zero');await page.keyboard.press('Enter');await run(13);
    assert.equal(await page.inputValue('#ax'),'0');
    assert.equal(await app(),-1,'Enter on a form control must not launch an app');
    await page.focus('canvas');

    // Make and tick a note via the board controls, then start a new WASM
    // instance using only the 512 bytes committed to the virtual EEPROM.
    await keys(1,1,4,4,4,0,2,2,4,3,4,0,2,2,2,4,3);
    await run(50);
    const noteList=await pixels();
    const slot=()=>page.evaluate(()=>Array.from(Module.HEAPU8.slice(Module._stored()+30,Module._stored()+76)));
    const saved=await slot();
    assert.equal(saved[0],97);assert.equal(saved[12],98);
    assert.deepEqual(saved.slice(-2),[1,1]);
    await page.locator('#fault').check();
    await keys(3);
    assert.deepEqual(await slot(),saved);
    assert.notEqual(await pixels(),noteList);
    await page.locator('#fault').uncheck();
    await page.locator('#reboot').click();await boot();
    assert.equal(await app(),-1);await keys(1,1,4);
    assert.equal(await pixels(),noteList);
    assert.deepEqual(await slot(),saved);
    await keys('hold',1);
    const scenes=new Set();
    for(let i=0;i<6;i++){
      await page.selectOption('#networks',String(i));
      await keys(4);await run(30);
      assert.equal(await app(),3);
      if(i===1){
        const first=await pixels();
        await keys(1);assert.notEqual(first,await pixels());
      }
      if(i>3){await keys(1,4);await run(i===4?515:22)}
      scenes.add(await pixels());await keys('hold');
    }
    assert.equal(scenes.size,6,'Virtual network scenarios must be distinct');
    page.once('dialog',d=>d.dismiss());
    await page.locator('#reset').click();await run(12);
    assert.deepEqual(await slot(),saved);
    page.once('dialog',d=>d.accept());
    await page.locator('#reset').click();await boot();
    assert.notDeepEqual(await slot(),saved);
    await keys('hold',1,4);
    assert.equal(await page.evaluate(()=>canvas.style.opacity),'0.42');
    await keys(4);
    assert.equal(await page.evaluate(()=>canvas.style.opacity),'1');
    // An actual animation loop must boot and accept a touch without manual frames.
    const live=await context.newPage();
    live.on('pageerror',e=>errors.push(e.message));
    await live.setContent(fs.readFileSync(__dirname+'/pocket.html','utf8'));
    await live.waitForFunction(()=>screenId===-1 && last>800);
    await live.tap('[data-k="4"]');
    await live.waitForFunction(()=>screenId===0,null,{timeout:5000});
    assert.deepEqual(errors,[]);
    console.log('Offline controls, 14 layouts, live touch, queues, focus, dim, reboot, reset, storage faults and 6 Wi-Fi scenarios passed.');
  }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
