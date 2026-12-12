// Inspect real OLED pixels, without exposing firmware internals to the test.
const {chromium}=require('playwright');
const fs=require('node:fs');
const assert=require('node:assert/strict');
(async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined});
  try {
    const page=await browser.newPage();
    await page.context().setOffline(true);
    await page.evaluate(()=>window.requestAnimationFrame=()=>0);
    await page.setContent(fs.readFileSync(__dirname+'/pocket.html','utf8'));
    await page.waitForFunction(()=>ready,null,{polling:50});
    const result=await page.evaluate(()=>{
      const frames=[], rows=[];
      function run(n,measure=false){
        while(n--){
          draw(last+28);
          frames.push(canvas.toDataURL().split(',')[1]);
          if(measure){
            const pixels=ctx.getImageData(2,0,1,128).data;
            const lit=[];
            for(let y=13;y<110;y++)if(pixels[4*y+3])lit.push(y);
            rows.push(lit[0]);
          }
        }
      }
      function key(k,n=3){press(k,true);run(n);press(k,false);run(9)}
      run(32);key(4,24);key(1);key(1);key(1);key(4);key(2);
      run(1,true);
      press(1,true);run(2,true);press(1,false);run(1,true);
      press(0,true);run(3,true);press(0,false);run(4,true);
      press(0,true);run(3,true);press(0,false);run(4,true);
      key(1);key(1);key(4);
      if(screenId!==1)throw Error('Incorrect selection');
      key(2);key(3);key(1);key(3);key(4);key(4,24);
      key(1);key(4);key(4);key(0);key(2);key(3);key(4,24);
      key(3);key(2);key(4,24);key(1);key(1);key(1);key(4);key(2);
      key(1);key(1);key(0);key(0);key(4,24);key(1);key(1);key(1);key(4);key(2);
      key(1);key(0);
      return {frames,rows};
    });
    const {rows,frames}=result;
    console.log('List y at 28 ms intervals:',rows.join(', '));
    assert.equal(rows[0],rows[1]);
    assert(rows[1]<rows[2] && rows[2]<rows[3] && rows[3]===rows[4]);
    assert(rows[5]<rows[4] && rows[6]<rows[5]);
    assert.equal(rows[9],rows[0]);
    assert.equal(rows[16]-rows[0],80);
    for(let i=12;i<=16;i++)assert(rows[i]>rows[i-1]);
    if(process.argv[2]){
      fs.mkdirSync(process.argv[2],{recursive:true});
      frames.forEach((f,i)=>fs.writeFileSync(process.argv[2]+'/'+String(i).padStart(4,'0')+'.png',Buffer.from(f,'base64')));
    }
    console.log(frames.length+' frames, 28 ms each');
  } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
