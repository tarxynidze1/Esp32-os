// Run after sim/build.sh with Node.js and Playwright.
const {chromium}=require('playwright');
const fs=require('node:fs');
const path=require('node:path');
(async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined});
  try {
    const page=await browser.newPage({viewport:{width:390,height:844}});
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
      run(5);shot('home');
      key(4,22);shot('settings');key(2);
      for(const id of [0,1,10,3,7,8,2,4,5,6,9,11]){
        if(id===2){key(3);shot('games')}
        key(4);
        if(screenId!==id)throw Error('Expected '+id+' got '+screenId);
        if(id===3)run(24);
        if(id===2)run(36);
        shot('app'+id);
        if(id===0){key(3);key(4);shot('timer');key(4)}
        if(id===10){key(4);shot('editor')}
        if(id===3){key(4);shot('password')}
        if(id===8){key(1);key(1);key(4);shot('level')}
        if(id===4){key(4);shot('pause')}
        if(id===5){key(4);shot('place');key(4,22)}
        key(4,22);
        if(screenId!==-1) throw Error('Exit failed for '+id);
        key(1);
      }
      return shots;
    });
    if(errors.length)throw Error(errors.join('\n'));
    if(process.argv[2]){
      fs.mkdirSync(process.argv[2],{recursive:true});
      for(const [name,png] of Object.entries(shots))
        fs.writeFileSync(path.join(process.argv[2],name+'.png'),Buffer.from(png,'base64'));
    }
    console.log('Opened and exited 12 apps. Checked '+Object.keys(shots).length+' frames.');
  } finally {await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
