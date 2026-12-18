const {app,BrowserWindow,ipcMain,screen}=require('electron');
let win;
app.whenReady().then(()=>{
 win=new BrowserWindow({width:310,height:380,frame:false,transparent:true,resizable:false,alwaysOnTop:true,webPreferences:{backgroundThrottling:false,sandbox:true,contextIsolation:true,nodeIntegration:false,preload:__dirname+'/preload.js'}});
 win.webContents.setWindowOpenHandler(()=>({action:'deny'}));win.webContents.on('will-navigate',e=>e.preventDefault());
 require('./capture').capture(win.webContents,ipcMain,require('electron').desktopCapturer);
 ipcMain.on('move',(_,dx,dy)=>{const r=screen.getDisplayNearestPoint(screen.getCursorScreenPoint()).bounds;win.setPosition(Math.round(Math.max(r.x,Math.min(r.x+r.width-310,screen.getCursorScreenPoint().x-dx))),Math.round(Math.max(r.y,Math.min(r.y+r.height-380,screen.getCursorScreenPoint().y-dy))))});
 ipcMain.on('quit',()=>app.quit());ipcMain.on('top',(_,on)=>win.setAlwaysOnTop(!!on));
 ipcMain.on('check',(_,v)=>{if(process.argv.includes('--check')){console.log(v);app.exit(v==='93 images loaded; audio and animation OK'?0:1)}});
 win.loadFile('index.html',{query:{check:process.argv.includes('--check')?'yes':'no'}});
});app.on('window-all-closed',()=>app.quit());