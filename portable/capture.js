const {spawn}=require('node:child_process');
exports.capture=function(wc,ipc,desktop,os=process.platform){
 const session=wc.session;
 // Electron 39 reports display capture as media with no camera/mic types.
 session.setPermissionRequestHandler((sender,kind,cb,details={})=>{
  const display=kind==='display-capture'||(kind==='media'&&Array.isArray(details.mediaTypes)&&details.mediaTypes.length===0);
  cb(sender===wc&&os==='win32'&&details.isMainFrame===true&&display);
 });
 session.setDisplayMediaRequestHandler(async(req,cb)=>{
  if(os!=='win32'||req.frame!==wc.mainFrame||!req.audioRequested||!req.userGesture)return cb(null);
  const sources=await desktop.getSources({types:['screen'],thumbnailSize:{width:0,height:0}}).catch(()=>[]);
  if(!sources.length)return cb(null);
  cb({video:sources[0],audio:'loopback'});
 });
 let proc;
 function stop(){const old=proc;proc=null;if(old)old.kill()}
 wc.on('destroyed',stop);wc.on('render-process-gone',stop);wc.on('did-start-navigation',stop);
 ipc.on('monitor',(event,on)=>{
  if(os!=='linux'||event.sender!==wc||event.senderFrame!==wc.mainFrame)return;
  stop();if(!on)return;
  const child=proc=spawn('/usr/bin/parec',['--raw','--device=@DEFAULT_MONITOR@','--format=s16le','--rate=48000','--channels=1','--latency-msec=40'],{stdio:['ignore','pipe','ignore']});
  function fail(message){if(proc!==child)return;stop();if(!wc.isDestroyed())wc.send('monitor-error',message)}
  child.once('error',()=>fail('Install parec (pulseaudio-utils)'));
  child.once('close',()=>fail('Check PulseAudio / PipeWire-Pulse'));
  let extra=null;
  child.stdout.on('data',data=>{
   if(proc!==child||wc.isDestroyed())return;
   if(extra)data=Buffer.concat([extra,data]);
   extra=data.length%2?data.subarray(-1):null;
   if(data.length>1)wc.send('pcm',data.subarray(0,data.length&~1));
  });
 });
};