// Run against a normal offline build. All measurements are from the rendered
// canvas. No mock state injection or knowledge of the firmware's UI tracks.
const {chromium}=require('playwright');
const fs=require('node:fs');
(async()=>{
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined});
  try {
    const page=await browser.newPage();
    await page.context().setOffline(true);
    await page.evaluate(()=>window.requestAnimationFrame=()=>0);
    await page.setContent(fs.readFileSync(__dirname+'/pocket.html','utf8'));
    await page.waitForFunction(()=>ready,null,{polling:50});
    const result=await page.evaluate(({record,paper})=>{
      const frames=[],traces={},chapters=[];
      let frame=0;
      function run(n){
        while(n--){
          draw(last+28);
          if(record)frames.push(canvas.toDataURL().split(',')[1]);
          frame++;
        }
      }
      function key(k,n=3){press(k,true);run(n);press(k,false);run(9)}
      function home(){key(4,24);if(screenId!==-1)throw Error('Exit failed')}
      function enter(id){
        key(4);
        if(screenId!==id)throw Error('Launch '+id+' got '+screenId);
        chapters.push([frame,id]);
      }
      // The highlight is dark on Paper, except on the landscape display.
      function position(horizontal,fixed,lo,hi){
        const {data}=ctx.getImageData(0,0,canvas.width,canvas.height);
        let best=0,at=-1,span=0;
        for(let i=lo;i<hi;i++){
          let index=horizontal?fixed*canvas.width+i:i*canvas.width+fixed;
          const ink=(data[4*index+3]!==0)!==(paper && canvas.width===64);
          span=ink?span+1:0;
          if(span>best){best=span;at=i-span+1}
        }
        return at;
      }
      function travel(name,k,h,f,a,b,d){
        const trace=traces[name]=[];
        const read=()=>trace.push(position(h,f,a,b));
        read();press(k,true);
        for(let i=0;i<7;i++){
          if(i===3)press(k,false);
          run(1);read();
        }
        if(trace[0]<0 || trace.slice(1).some(x=>x!==trace[0]+d))
          throw Error(name+' position at 28 ms: '+trace);
      }
      function reverse(name,k,back,h,f,a,b){
        const trace=traces[name]=[];
        const read=()=>trace.push(position(h,f,a,b));
        read();
        press(k,true);run(1);read();run(1);read();press(k,false);run(1);read();
        press(back,true);run(1);read();run(1);read();run(1);read();press(back,false);
        for(let i=0;i<4;i++){run(1);read()}
        if(trace[0]<0 || trace[1]<=trace[0] ||
           trace.slice(1,4).some(x=>x!==trace[1]) ||
           trace.slice(4).some(x=>x!==trace[0]))throw Error(name+' reversal: '+trace);
      }
      run(32);
      if(paper){key(4,24);key(0);key(0);key(4);key(2)}
      enter(0);key(0);key(3);key(4);run(18);key(0);key(4);key(3);key(4);
      key(3);key(4);run(12);home();
      key(1);enter(1);
      reverse('Calc reversal',3,2,true,47,0,64);
      travel('Calc right',3,true,47,0,64,16);
      travel('Calc left',2,true,47,0,64,-16);
      travel('Calc wrap',2,true,47,0,64,48);
      key(3);key(4);key(1);key(1);key(1);key(2);key(4);key(3);
      key(1);key(1);key(4);key(0);key(0);key(2);key(2);key(4);
      key(1);key(3);key(4);run(5);home();
      key(1);enter(9);key(4);
      reverse('Editor reversal',1,0,false,3,37,124);
      travel('Notes keyboard',1,false,3,37,124,11);
      travel('Notes up',0,false,3,37,124,-11);
      for(let n=0;n<2;n++){key(4);key(0);key(2);key(2);key(4)}
      run(50);key(4);
      travel('Notes actions',1,false,2,18,106,17);
      key(1);key(1);key(4);
      travel('Delete dialog',3,true,88,0,64,32);
      key(2);key(4);home();
      key(1);enter(3);run(31);
      reverse('Networks reversal',1,0,false,2,16,85);
      travel('Networks',1,false,2,16,85,17);
      key(0);key(4);
      travel('Password wrap up',0,false,5,28,117,72);
      travel('Password wrap down',1,false,5,28,117,-72);
      travel('Password',1,false,5,28,117,18);
      key(4);key(2);key(4);key(1);key(1);key(4);run(10);home();
      key(1);enter(6);$('#ble').checked=true;run(12);key(3);key(1);key(2);home();
      $('#ble').checked=false;
      key(1);enter(7);
      travel('Accelerometer',1,false,2,20,91,23);
      key(0);key(4);$('#ax').value=110;run(22);key(4);key(1);key(4);
      $('#ay').value=110;run(35);key(4);key(1);key(4);run(16);
      $('#ax').value=$('#ay').value=0;run(15);home();
      key(3);enter(2);key(4);run(42);key(3,10);key(4);home();
      key(1);enter(4);key(1,34);key(2);key(0);key(1,28);home();
      key(1);enter(5);key(4);run(48);key(3);key(4);home();
      key(1);enter(8);
      travel('Map choice',2,true,35,0,128,-64);
      key(4);run(14);press(0,true);press(1,true);run(9);
      press(0,false);press(1,false);run(9);home();
      key(1);enter(10);
      reverse('Math reversal',1,0,false,3,46,124);
      travel('Math answers',1,false,3,46,124,19);
      key(1);key(4);run(16);
      return {traces,frames,chapters,frame};
    },{record:!!process.argv[2],paper:process.env.PAPER==='1'});
    console.log(JSON.stringify(result.traces,null,0));
    console.log(result.frame+' frames at 28 ms. '+result.chapters.length+' apps.');
    if(process.argv[2]){
      const root=process.argv[2];fs.mkdirSync(root,{recursive:true});
      result.frames.forEach((s,i)=>fs.writeFileSync(root+'/'+String(i).padStart(4,'0')+'.png',Buffer.from(s,'base64')));
      fs.writeFileSync(root+'/chapters.json',JSON.stringify(result.chapters));
    }
  }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
