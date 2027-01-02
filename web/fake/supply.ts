// Stands in for the board's API so the real page can run with changing values and no hardware.
import type { StepKind, Step } from '../src/api';
import { off as isOff, startOf, sum } from '../src/steps';
import { INDEX, SECTOR, SECTORS } from '../src/log';
import * as E from './events';
import * as L from './log';

const D:Record<string,number>={on:1,vset:12,iset:2,ovp:16,ocp:3,boot:0,buzz:0,light:3},P=[[3.3,.5,3.6,.8],[5,1,5.5,1.5],[9,1.5,10,2],[12,2,16,3],[12,.5,13,.8],[4.2,1,4.25,1.2],[13.8,2,14.5,2.5],[15,1,16,1.5],[5,6.1,62,6.2]];
const auto=[[0,60],[0,2],[0,.1]];
/** For the checks: model, name, imax, step = the supply's model; chip = the board's; hold = ms until a command reaches the board, tried = commands sent while it is unreachable, fail = the supply takes no change, noLog = no log can be asked for with a sequence, offline = it is silent, delay = ms until it answers a command, commands = what it was told, address = the supply's own, mqtt = how the broker does, set() changes it behind the page's back. */
const T={hold:0,tried:[] as string[],fail:false,noLog:false,offline:false,txFull:false,newest:'0.1.0',mqtt:2,delay:300,busy:null as RegExp|null,address:1,chip:'esp8266',model:60066,name:'RK6006',imax:6.1,step:1,commands:[] as string[],reads:0,eventReads:0,event:E.add,reboot:()=>{booted=Date.now();E.restart()},gone:false,set:(o:Record<string,number>)=>Object.assign(D,o)};
Object.assign(window,{fakeSupply:T});
/** Answers at once. To read a real Response takes time without a timer, and meanwhile the simulated clock of the checks runs on, by seconds on a busy computer. */
class Response extends window.Response{
  constructor(private raw:string|Uint8Array<ArrayBuffer>|Uint16Array<ArrayBuffer>,init?:ResponseInit){super(raw,init)}
  async text(){return String(this.raw)}
  async json(){return JSON.parse(String(this.raw))}
  async arrayBuffer(){return (this.raw as Uint8Array<ArrayBuffer>).slice().buffer}
}
let wasOn=1,wasCc=0,took:number[][]=[],rowAt=0;
/** Four readings a second go into the running log. */
function logTick(now:number){
  if(asked&&(seq>=0||!armed)){if(seq>=0&&!L.log.on){L.start(asked.every,asked.time,false,asked.name);ofRun=true}asked=null;L.log.waits=0}
  if(!L.log.on){ofRun=false;took=[];rowAt=now;wasOn=D.on;return}
  if(D.on!=wasOn){wasOn=D.on;L.output(!!D.on,why,rest())}
  if(D.on&&cc!=wasCc)L.limit(!!cc);
  wasCc=D.on&&cc;
  if(!T.offline&&!released)took.push([v,i]);
  if(ofRun&&seq<0)L.stop(6);
  if(!L.log.on||now-rowAt<L.log.every*1000)return;
  rowAt+=L.log.every*1000;
  const three=(k:number)=>{const a=took.map(x=>x[k]);return[Math.min(...a),a.at(-1)!,Math.max(...a)]};
  if(took.length)L.addRow(D.on?cc?3:1:0,three(0),three(1),three(0)[1]*three(1)[1]);else L.addRow(8);
  took=[];
}
let asked:{every:number;time:number;name:string}|null=null,ofRun=false; // a log that waits for the sequence, one that ends with it
let released=false,armed=false,steps:Step[]=[['HOLD',5,1,10],['HOLD',9,1.5,10],['HOLD',12,2,15]],seq=-1,end=0,ccStop=0,left=0,why=0,low=0,ah0=0,on0=754;
let load='vary',R=9,goal=9,next=0,ah=.412,wh=4.87,protect=0,cc=0,v=12,i=1.3,last=Date.now(),rssi=-60;
const rest=()=>seq>=0&&isOff(steps[seq]);
const off=(n:number)=>{D.on=0;why=n;seq=-1;armed=false};
function auto3(){return [on0/60/auto[0][1],(ah-ah0)/auto[1][1],low/10].map((p,n)=>auto[n][0]&&(D.on||rest())?Math.min(1,p):0)}
function automate(dt:number){
  if(!D.on&&!rest()){seq=-1;return}
  on0+=dt;low=D.on&&i<auto[2][1]?low+dt:0;const n=auto3().findIndex(p=>p>=1);if(n>=0)return off(n+1);
  if(ccStop&&seq>=0&&D.on&&cc)return off(9);
  if(seq>=0&&steps[seq][0]=='RAMP'){const q=steps[seq],part=Math.min(1,1-(left-dt)/q[3]);D.vset=+(from[0]+(q[1]-from[0])*part).toFixed(2);D.iset=+(from[1]+(q[2]-from[1])*part).toFixed(3)}
  if(seq>=0&&(left-=dt)<=0){if(++seq>=steps.length){if(end==2&&D.on){seq=-1;return}if(end!=1)return off(4);seq=0}go(seq)}
}
let from=[0,0]; // where a ramp began
function go(n:number){const q=steps[n];seq=n;left=q[3];D.on=+!isOff(q);if(D.on)from=[D.vset,D.iset]=[startOf(steps,n,1),startOf(steps,n,2)]}
const rnd=(a:number,b:number)=>a+Math.random()*(b-a);
function step(dt:number){
  if(load=='vary'){if((next-=dt)<0){next=rnd(6,25);goal=Math.random()<.15?rnd(3.5,5):rnd(6.5,22)}R+=(goal-R)*Math.min(1,dt*2)}
  else R=load=='short'?.6:load=='open'?1e9:10;
  let nv=0,ni=0;cc=0;
  if(D.on){nv=Math.min(D.vset,18.6);ni=nv/R;if(ni>D.iset){cc=1;ni=D.iset;nv=ni*R}
    if(ni>D.ocp)protect=2;if(nv>D.ovp)protect=1;if(protect){D.on=0;nv=ni=0;cc=0}}
  v=nv?Math.max(0,nv+rnd(-.012,.012)):0;i=ni>.001?Math.max(0,ni+rnd(-.004,.004)):0;ah+=i*dt/3600;wh+=v*i*dt/3600;
}
const past:number[]=[],keep=()=>past.push(...(T.offline||released?[0xffff,+released]:[Math.round(v*100)|D.on<<13|cc<<14,Math.round(i*1000/(T.imax>8.1?10:1))|protect<<13]));for(let s=0;s<1800;s++){step(1);keep()}
released=true; // as after a start, until the page connects
let at=Date.now();setInterval(()=>{const n=Date.now(),dt=Math.min(2,(n-last)/1000);last=n;step(dt);automate(dt);logTick(n);while(n-at>=1000){at+=1000;keep();past.splice(0,2)}},250);
const state=()=>{rssi=Math.max(-68,Math.min(-54,rssi+Math.round(rnd(-1.4,1.4))));return{...D,online:!T.offline&&T.address==addr&&!released,released,auto:auto.map((a,n)=>[...a,auto3()[n]]),seq:[seq,steps.length,Math.ceil(Math.max(0,left)),ccStop,end,sum(steps)],armed,why,v:+v.toFixed(2),i:+i.toFixed(3),p:+(v*i).toFixed(2),cc,protect,vin:20.08,vmax:19.03,temp:Math.round(28+v*i*.3),ah,wh,lock:1,ton:D.on?on0:0,model:T.model,name:T.name,imax:T.imax,step:T.step,fw:1.07,sn:1234,chip:T.chip,ver:'0.1.0',ip:'riden.local',rssi,uptime:(Date.now()-booted)/1000,erases:0,log:L.log,mqtt:!mqtt.host?0:L.log.on?T.mqtt:triedAt?Date.now()-triedAt<1000?1:T.mqtt:0,addr,ev:E.changes()}};
let offAt=0,triedAt=0,addr=1,mqtt={host:'',port:1883,user:'',pass:'',prefix:'riden'};
// The few SCPI commands the page uses. Like the board: check the whole line, then do it.
const KEY:Record<string,string>={VOLT:'vset',CURR:'iset','VOLT:PROT':'ovp','CURR:PROT':'ocp','SYST:BEEP:STAT':'buzz','OUTP:PON':'boot','DISP:BRIG':'light'},RULE=['TIME','CHAR','CURR'];
let port=false,stay=false,setup='',setupPass='ridenpanel',tx=20,size=0,booted=Date.now()-8040e3;
function run(line:string){
  const todo:(()=>void)[]=[];let path='',on=false;
  const no=(code:number,text:string)=>new Response(`${code},"Error;${text}"\n`,{status:code==-240?502:400});
  for(let part of line.split(';')){
    part=part[0]==':'?part.slice(1):part[0]=='*'?part:path+part;
    const [,name,arg]=part.match(/^(\S+) ?(.*)$/)!;path=name.includes(':')?name.replace(/[^:]*$/,''):'';
    const auto_=name.match(/^OUTP:AUTO:(\w+)(:STAT)?$/),k=KEY[name];
    if(released&&!['OUTP','SYST:REM'].includes(name))return no(-221,'the supply was disconnected, send SYST:REM first');
    if(k){const x=+arg;if(k=='vset'&&x>19.03)return no(-222,'voltage must be 0 to 19.03');todo.push(()=>{if(k=='vset'||k=='iset'){seq=-1;armed=false}D[k]=x})}
    else if(name=='OUTP')arg=='ON'?on=true:todo.push(()=>{D.on=0;released=false;seq=-1;armed=false;why=0});
    else if(auto_){const r=RULE.indexOf(auto_[1]);todo.push(()=>{auto[r][auto_[2]?0:1]=+arg;low=0})}
    else if(name=='SEQ:CLE'||name=='SEQ:ADD'){const [kind,...x]=arg.split(','),q=[kind as StepKind,...(kind=='OFF'?[0,0,+x[0]]:x.map(Number))] as Step;if(armed||seq>=0)return no(-221,'stop the sequence first');todo.push(()=>{steps=name=='SEQ:CLE'?[]:[...steps,q]})}
    else if(name=='SEQ:RUN'&&!steps.length)return no(-221,'the sequence has no steps');
    else if(name=='SEQ:RUN')todo.push(()=>{end=['ONCE','LOOP','KEEP'].indexOf(arg);asked=null;L.log.waits=0;if(ofRun)L.stop(6);if(D.on)go(0);else{seq=-1;armed=true}});
    else if(name=='SEQ:CCST')todo.push(()=>{ccStop=+arg});
    else if(name=='SEQ:STOP')todo.push(()=>{seq=-1;armed=false});
    else if(name=='SYST:LOC'){if(armed||seq>=0||D.on&&auto.some(a=>a[0]))return no(-221,"auto-off or a sequence is active and can't work while disconnected");todo.push(()=>released=true)}
    else if(name=='SYST:REM')todo.push(()=>released=false);
    else if(name=='*SAV')todo.push(()=>P[+arg-1]=[D.vset,D.iset,D.ovp,D.ocp]);
    else return no(-113,part);
  }
  if(T.fail){off(7);return no(-240,'the supply did not take the change, the output is switched off')}
  todo.forEach(f=>f());
  if(on&&!D.on){D.on=1;seq=-1;ah=wh=ah0=on0=low=protect=why=0;if(armed){armed=false;go(0)}}
  step(0);return new Response('');
}
window.fetch=async(url,o={})=>{
  const json=(x:unknown)=>new Response(JSON.stringify(x)),f=Object.fromEntries((o.body as URLSearchParams)||[]);
  if(T.gone){if(f.cmd)T.tried.push(f.cmd);throw TypeError('unreachable')}
  if(T.busy?.test(url+' '+f.cmd))return new Response('the board is busy, try again',{status:429});
  if(url=='/scpi'){if(T.hold)await new Promise(r=>setTimeout(r,T.hold));if(f.seen&&(Date.now()-booted-+f.seen>5000||+f.seen<=offAt-booted))return new Response('the press arrived too late, or after the output was switched off',{status:400});if(f.cmd=='OUTP OFF')offAt=Date.now();T.commands.push(f.cmd);await new Promise(r=>setTimeout(r,T.delay));const r=run(f.cmd);if(f.cmd=='OUTP ON'||f.cmd=='OUTP OFF')E.add(f.cmd=='OUTP ON'?2:3,{who:1,ip:20,a:D.on?D.vset*100:0,b:D.on?D.iset*1000:0});else if(!r.ok)E.add(r.status==400?9:10,{who:1,ip:20,value:+(await r.text()).split(',')[0],text:f.cmd});return r}
  if(String(url).startsWith('https:')){
    if(T.offline)throw TypeError('offline');
    if(String(url).endsWith('manifest.json'))return json({version:T.newest});
    return {ok:true,arrayBuffer:async()=>new Uint8Array([0xe9,...new TextEncoder().encode(`riden-panel:esp8266:${T.newest}:`)]).buffer} as Response;
  }
  if(url=='/api/events'){T.eventReads++;return new Response(E.bytes())}
  if(url=='/api/history')return new Response(Uint16Array.from(past));
  if(url=='/api/log/index')return new Response(Uint8Array.from({length:SECTORS*INDEX},(_,k)=>L.area[Math.floor(k/INDEX)*SECTOR+k%INDEX]));
  if(String(url).startsWith('/api/log/data')){const q=new URLSearchParams(String(url).split('?')[1]),a=+q.get('sector')!*SECTOR;T.reads++;return new Response(L.area.slice(a,a+ +q.get('count')!*SECTOR))}
  if(url=='/api/log/start'&&f.sequence=='1'){if(T.noLog)return new Response('the board is busy, try again',{status:429});asked={every:+f.every,time:+f.time,name:f.name};L.log.waits=+f.every;logTick(Date.now())}
  else if(url=='/api/log/start')L.start(+f.every,+f.time,f.output=='1',f.name);
  if(url=='/api/log/delete')L.erase(+f.id);
  if(url=='/api/log/stop')L.stop();
  if(url=='/api/log/mark')L.mark();
  if(url=='/api/sequence')return json(steps);
  if(url=='/api/presets')return json(P);
  if(url=='/api/mqtt'){
    if(o.method=='POST'){
      if(/[+#$]/.test(f.prefix))return new Response('the topic must be 1 to 35 letters, digits, _, - or /, without / at its ends',{status:400});
      if(f.host&&!('pass' in f)&&mqtt.pass&&(f.host!=mqtt.host||+f.port!=mqtt.port))return new Response('another broker needs the password again',{status:400});
      mqtt=f.host?{host:f.host,port:+f.port,user:f.user,pass:f.pass??mqtt.pass,prefix:f.prefix}:{host:'',port:1883,user:'',pass:'',prefix:'riden'};
    }
    if(o.method=='POST')triedAt=L.log.on?0:Date.now();
    return json({...mqtt,pass:!!mqtt.pass});
  }
  if(url=='/api/port')port=!!+f.on;
  if(url=='/api/address'){if(+f.address!=T.address)return new Response('no supply answers at address '+f.address,{status:400});addr=T.address}
  if(url=='/api/stay')stay=!!+f.on;
  if(url=='/api/tx'){if(T.fail)return new Response('no',{status:400});tx=+f.dbm}
  if(url=='/api/setup-password')setupPass=f.pass;
  if(url=='/api/setup')setup='Riden-Panel-1234';
  if(url=='/api/update/start'){if(D.on)off(8);size=+f.size;return new Response('ok')}
  return json({...state(),port,stay,setup,setupPass,tx,txFull:T.txFull});
};
export function setLoad(kind:string){load=kind;if(load=='vary')R=goal}

// The upload of a firmware file, one second long. T.fail damages it.
window.XMLHttpRequest=class{
  upload:{onprogress?:(e:{loaded:number})=>void}={};status=0;responseText='';onload=()=>{};timeout=0;
  open(){}setRequestHeader(){}
  async send(){
    for(let n=1;n<=5;n++){await new Promise(r=>setTimeout(r,200));this.upload.onprogress?.({loaded:size*n/5})}
    this.status=T.fail?400:200;this.responseText=T.fail?'the file arrived damaged, nothing was changed':'ok';
    if(!T.fail)booted=Date.now();
    this.onload();
  }
} as unknown as typeof XMLHttpRequest;
