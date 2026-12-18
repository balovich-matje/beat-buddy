const assert=require('node:assert/strict');const {capture}=require('../capture');
const handlers={},session={setPermissionRequestHandler:f=>handlers.permission=f,setDisplayMediaRequestHandler:f=>handlers.display=f};const wc={session,mainFrame:{},on:()=>{}};
capture(wc,{on:(n,f)=>handlers[n]=f},{getSources:async()=>[{id:'screen:0'}]},'win32');
(async()=>{const ask=opts=>new Promise(resolve=>handlers.display(opts,resolve));const req={frame:wc.mainFrame,audioRequested:true,userGesture:true};assert.equal((await ask(req)).audio,'loopback');for(const prop of [{frame:{}},{userGesture:false},{audioRequested:false}])assert.equal(await ask({...req,...prop}),null);handlers.permission(wc,'media',v=>assert.equal(v,false));console.log('Windows loopback selection, gesture and frame restrictions OK')})();
assert.doesNotThrow(()=>handlers.monitor({sender:wc,senderFrame:wc.mainFrame},false));
for(const [sender,kind,types,expected] of [[wc,'media',[],true],[wc,'display-capture',['audio'],true],[wc,'media',['audio'],false],[wc,'media',['video'],false],[{},'media',[],false],[wc,'media',undefined,false]]){
 let granted;handlers.permission(sender,kind,value=>granted=value,{mediaTypes:types,isMainFrame:true});assert.equal(granted,expected,kind+':'+types);
}
