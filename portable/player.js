const $=id=>document.getElementById(id),canvas=document.querySelector('canvas'),g=canvas.getContext('2d');
const sets=['N','U','Yo'].map(prefix=>Array.from({length:31},(_,i)=>{const img=new Image();img.src=`Atlas/${prefix}${i>=28?['Dab','Ease','Center'][i-28]:i}.png`;return img}));
const audio=new Audio(),ctx=new AudioContext(),fft=ctx.createAnalyser();fft.fftSize=2048;fft.smoothingTimeConstant=.52;const fileSource=ctx.createMediaElementSource(audio);fileSource.connect(ctx.destination);fileSource.connect(fft);const silent=ctx.createGain();silent.gain.value=0;fft.connect(silent).connect(ctx.destination);const bins=new Uint8Array(fft.frequencyBinCount);
let nap=0,mirrored=false,drag,avg=0,last=-1,period=.48,count=0;
canvas.onpointerdown=e=>{drag=[e.clientX,e.clientY];canvas.setPointerCapture(e.pointerId)};canvas.onpointermove=e=>{if(drag)buddy.move(...drag)};canvas.onlostpointercapture=()=>drag=null;
$('quit').onclick=()=>buddy.quit();$('flip').onclick=()=>mirrored=!mirrored;$('topmost').onchange=e=>buddy.top(e.target.checked);$('mode').onchange=e=>$('tint').disabled=e.target.selectedIndex!==1;
let live=false,stream,node,queue=0,heard=-Infinity,epoch=0;
function resetBeat(){last=-1;avg=count=0;period=.48;heard=-Infinity}
function stopLive(msg='Listening stopped'){
 if(!live)return;
 live=false;epoch++;if(buddy.platform==='linux')buddy.monitor(false);node?.disconnect();node=null;
 stream?.getTracks().forEach(x=>x.stop());stream=null;queue=0;resetBeat();
 $('live').textContent='Listen to PC audio';$('note').textContent=msg;document.body.classList.remove('play');
}
function connectStream(input){
 stream=input;
 input.getVideoTracks().forEach(track=>track.stop());
 const track=input.getAudioTracks()[0];if(!track||track.readyState==='ended')throw Error('No output audio available');
 track.onended=()=>stopLive('Output changed. Click Listen again.');
 node=ctx.createMediaStreamSource(input);node.connect(fft);
}
function receive(data){
 if(!live||!data.length)return;
 const pcm=new DataView(data.buffer,data.byteOffset,data.byteLength),buf=ctx.createBuffer(1,data.length/2,48000),out=buf.getChannelData(0);
 for(let i=0;i<out.length;i++)out[i]=pcm.getInt16(2*i,true)/32768;
 const src=ctx.createBufferSource();src.buffer=buf;src.connect(node);
 if(queue>ctx.currentTime+.3)return;
 queue=Math.max(ctx.currentTime,queue);src.start(queue);queue+=buf.duration;
}
buddy.pcm(receive);buddy.error(stopLive);
$('live').onclick=async()=>{
 if(live)return stopLive();
 audio.pause();resetBeat();live=true;const id=++epoch;
 $('live').textContent='Stop listening';$('note').textContent='Connecting…';
 try{
  const resume=ctx.resume();
  if(buddy.platform==='linux'){
   node=ctx.createGain();node.connect(fft);buddy.monitor(true);
  }else{
   const input=await navigator.mediaDevices.getDisplayMedia({audio:{echoCancellation:false,noiseSuppression:false,autoGainControl:false},video:{frameRate:1}});
   if(epoch!==id){input.getTracks().forEach(t=>t.stop());return}
   connectStream(input);
  }
  await resume;if(id!==epoch)return;
  $('note').textContent='Listening • default output';document.body.classList.add('play');
 }catch(e){if(id===epoch)stopLive('Audio: '+(stream?'track / ':'request / ')+e.name)}
};
window.addEventListener('pagehide',()=>stopLive());
async function start(){stopLive();try{await ctx.resume();await audio.play()}catch{$('note').textContent='Cannot play file. Try MP3 or WAV.'}}
function load(f){if(!f)return;stopLive();audio.pause();if(audio.src)URL.revokeObjectURL(audio.src);audio.src=URL.createObjectURL(f);$('note').textContent=f.name;last=-1;avg=count=0;period=.48;start()}
$('openFile').onclick=()=>$('file').click();$('file').onchange=e=>load(e.target.files[0]);$('play').onclick=()=>!audio.src?$('file').click():audio.paused?start():audio.pause();document.ondragover=e=>e.preventDefault();document.ondrop=e=>{e.preventDefault();load(e.dataTransfer.files[0])};
audio.onplay=()=>document.body.classList.add('play');audio.onpause=()=>{if(!live)document.body.classList.remove('play')};
const steps=[[8,9,11,1,10,9,18,7,15,16,4,5,22,3,23,24],[8,9,10,1,11,9,10,8],[15,16,4,17,5,5,0,0],[0,18,18,0,7,7,0,18]];
function draw(t){fft.getByteFrequencyData(bins);let low=0;for(let i=2;i<10;i++)low+=bins[i]**2;avg=.94*avg+.06*low;
 if(live&&bins.some(v=>v>42))heard=t;const now=live?ctx.currentTime:audio.currentTime,dt=now-last;if(low>avg*1.22&&low>3000&&dt>.26){if(dt<.84)period=.65*period+.35*dt;count+=last<0?0:Math.max(1,Math.round(dt/period));last=now}
 const b=last<0?now/period:count+(now-last)/period,d=$('dance').selectedIndex,seq=steps[d];const slot=Math.floor(b*4)%16,idle=live?t-heard>2200:audio.paused||!audio.src,afk=$('idle').selectedIndex;
 const key=idle?(afk===2?7:6):d===4?[28,28,28,28,29,30,30,29][slot%8]:seq[Math.floor(b*(d===3?1:2))%seq.length];
 g.clearRect(0,0,620,350);if($('mode').selectedIndex!==2){g.fillStyle=$('mode').selectedIndex===0?`hsl(${t/100},90%,64%)`:$('tint').value;g.globalAlpha=.5;for(let i=0;i<25;i++){let a=Math.floor(2*1.27**i),z=Math.ceil(2*1.27**(i+1)),h=Math.max(...bins.slice(a,z));g.fillRect(86+18*i,336,13,-h*.9)}g.globalAlpha=1}
 const image=sets[$('skin').selectedIndex][key];if(image.naturalWidth&&(!idle||afk)){g.save();g.translate(310,0);if(mirrored!==(!idle&&d===4&&(slot<5||slot===15)))g.scale(-1,1);g.drawImage(image,-174,0,348,348);g.restore()}
 if(!idle||!afk)nap=0;
 else if(!nap)nap=t+8000+Math.random()*6000;
 else if(t>=nap+3000)nap=t+12000+Math.random()*18000;
 else if(t>=nap){const z=(t-nap)/3000;g.save();g.globalAlpha=Math.min(1,z*5,(1-z)*5);g.font='bold 30px sans-serif';g.fillStyle='white';g.strokeText('Zzz',413,122-z*60);g.fillText('Zzz',413,122-z*60);g.restore()}
 requestAnimationFrame(draw)}
requestAnimationFrame(draw);
if(location.search==='?check=yes')Promise.all(sets.flat().map(img=>img.decode())).then(async()=>{
 await ctx.resume();live=true;
 const wait=ms=>new Promise(r=>setTimeout(r,ms));
 const output=ctx.createMediaStreamDestination(),tone=ctx.createOscillator();tone.frequency.value=100;tone.connect(output);tone.start();connectStream(output.stream);
 await wait(450);draw(performance.now());if(last<0||Math.max(...bins)<50)throw Error('stream failed');tone.stop();stopLive();
 await wait(450);live=true;node=ctx.createGain();node.connect(fft);
 const pcm=new Int16Array(9600);for(let i=0;i<pcm.length;i++)pcm[i]=16000*Math.sin(i*Math.PI/200);
 receive(new Uint8Array(pcm.buffer));await wait(120);draw(performance.now());
 buddy.check(last>=0&&Math.max(...bins)>0&&g.getImageData(0,0,620,350).data.some(x=>x)?'93 images loaded; audio and animation OK':'PCM failed');stopLive();
}).catch(e=>buddy.check(String(e)));