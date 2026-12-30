// Stands in for the board's API so the real page can run as a demo with changing values.
{
const D={on:1,vset:12,iset:2,ovp:16,ocp:3,boot:0,buzz:0,light:3},P=[[3.3,.5,3.6,.8],[5,1,5.5,1.5],[9,1.5,10,2],[12,2,16,3],[12,.5,13,.8],[4.2,1,4.25,1.2],[13.8,2,14.5,2.5],[15,1,16,1.5],[5,6.1,62,6.2]];
const auto=[[0,60],[0,2],[0,.1]],T=window.fakeSupply={};let released=false,armed=false,steps=[[5,1,10],[9,1.5,10],[12,2,15]],seq=-1,loop=0,left=0,why=0,low=0,ah0=0,on0=754;
let load='vary',R=9,goal=9,next=0,ah=.412,wh=4.87,protect=0,cc=0,v=12,i=1.3,last=Date.now(),rssi=-60;
const off=n=>{D.on=0;why=n;seq=-1;armed=false};
function auto3(){return [on0/60/auto[0][1],(ah-ah0)/auto[1][1],low/10].map((p,n)=>auto[n][0]&&D.on?Math.min(1,p):0)}
function automate(dt){
  if(!D.on){seq=-1;return}
  on0+=dt;low=i<auto[2][1]?low+dt:0;const n=auto3().findIndex(p=>p>=1);if(n>=0)return off(n+1);
  if(seq>=0&&(left-=dt)<=0){if(++seq>=steps.length){if(!loop)return off(4);seq=0}go(seq)}
}
function go(n){seq=n;[D.vset,D.iset,left]=steps[n]}
const rnd=(a,b)=>a+Math.random()*(b-a);
function step(dt){
  if(load=='vary'){if((next-=dt)<0){next=rnd(6,25);goal=Math.random()<.15?rnd(3.5,5):rnd(6.5,22)}R+=(goal-R)*Math.min(1,dt*2)}
  else R=load=='short'?.6:load=='open'?1e9:10;
  let nv=0,ni=0;cc=0;
  if(D.on){nv=Math.min(D.vset,18.6);ni=nv/R;if(ni>D.iset){cc=1;ni=D.iset;nv=ni*R}
    if(ni>D.ocp)protect=2;if(nv>D.ovp)protect=1;if(protect){D.on=0;nv=ni=0;cc=0}}
  v=nv?Math.max(0,nv+rnd(-.012,.012)):0;i=ni>.001?Math.max(0,ni+rnd(-.004,.004)):0;ah+=i*dt/3600;wh+=v*i*dt/3600;
}
const past=[];for(let s=0;s<1800;s++){step(1);past.push(v*100,i*1000)}
let at=Date.now();setInterval(()=>{const n=Date.now(),dt=Math.min(2,(n-last)/1000);last=n;step(dt);automate(dt);while(n-at>=1000){at+=1000;past.push(v*100,i*1000);past.splice(0,2)}},250);
const state=()=>{rssi=Math.max(-68,Math.min(-54,rssi+Math.round(rnd(-1.4,1.4))));return{...D,online:!T.offline&&!released,released,auto:auto.map((a,n)=>[...a,auto3()[n]]),seq:[seq,steps.length,Math.ceil(Math.max(0,left))],armed,why,v:+v.toFixed(2),i:+i.toFixed(3),p:+(v*i).toFixed(2),cc,protect,vin:20.08,vmax:19.03,temp:Math.round(28+v*i*.3),ah,wh,lock:1,ton:D.on?on0:0,fw:1.07,sn:1234,ver:'0.1.0',ip:'rk6006.local',rssi,uptime:8040+(Date.now()-started)/1000}},started=Date.now();
window.fetch=async(url,o={})=>{
  const json=x=>new Response(JSON.stringify(x)),f=Object.fromEntries(o.body||[]);
  if(url=='/api/history')return new Response(Uint16Array.from(past));
  if(url=='/api/sequence'&&!o.method)return json(steps);
  if(url=='/api/presets'){if(o.method)P[f.slot-1]=[D.vset,D.iset,D.ovp,D.ocp];return json(P)}
  if(o.method){
    const refuse=(text,status=400)=>{if(D.on)off(status==502?7:8);return new Response(text+', so the output was switched off',{status})};
    if(url=='/api/keypad'){if(+f.free&&(armed||seq>=0||D.on&&auto.some(a=>a[0])))return new Response("auto-off or a sequence is active and can't work while the keypad is unlocked",{status:409});released=!!+f.free;return json(state())}
    if(released){if(f.on!=='0'&&f.on!==0)return new Response('the keypad is unlocked, lock it first',{status:409});released=false}
    if(T.fail)return refuse('RK6006 did not confirm the change',502);
    const on=()=>{if(!D.on){D.on=1;ah=wh=ah0=on0=low=protect=why=0;if(armed){armed=false;go(0)}}};
    if(url=='/api/auto'){auto[f.rule]=[+f.on,+f.value];low=0}
    else if(url=='/api/sequence'){if(+f.run){const bad=f.steps.split(';').findIndex(q=>parseFloat(q)>=D.ovp);if(bad>=0)return refuse(`step ${bad+1} would trip the over-voltage cutoff`);steps=f.steps.split(';').map(q=>q.split(',').map(Number));loop=+f.loop;if(D.on)go(0);else armed=true}else{seq=-1;armed=false}}
    else for(const k in f){if(k=='vset'||k=='iset'){seq=-1;armed=false}if(k=='on'&&!+f[k]){seq=-1;armed=false;why=0}if(k=='on'&&+f[k])on();else D[k]=+f[k]}
    step(0)}
  return json(state());
};
document.getElementById('load').onchange=e=>{load=e.target.value;if(load=='vary')R=goal};
}
