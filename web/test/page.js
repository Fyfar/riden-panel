// Runs inside the demo page (see run.py) and leaves its results in #R.
(async()=>{const $=i=>document.getElementById(i),W=t=>new Promise(r=>setTimeout(r,t)),L=[],ok=(n,c)=>L.push((c?'ok ':'FAIL ')+n),T=fakeSupply;
addEventListener('error',e=>L.push('FAIL error '+e.message));addEventListener('unhandledrejection',e=>L.push('FAIL rejection '+e.reason));
const dg=q=>document.querySelector('[data-k='+q+'] .dig'),key=(k,q)=>dg(q).dispatchEvent(new KeyboardEvent('keydown',{key:k,bubbles:true}));
const type=(q,v)=>{key('9',q);const f=dg(q).querySelector('input');f.value=v;f.dispatchEvent(new KeyboardEvent('keydown',{key:'Enter',bubbles:true}))};
const pick=(id,v)=>{$(id).value=v;$(id).onchange({target:$(id)})},vs=()=>$('vs').textContent,chg=(e,v)=>{e.value=v;e.dispatchEvent(new Event('change',{bubbles:true}))};
try{await W(1200);pick('load','res');{const box=e=>e.getBoundingClientRect();
ok('digits fit',![...document.querySelectorAll('.dig')].some(e=>[...e.children].some(c=>box(c).right>box(e).right+1||box(c).left<box(e).left-1)));
ok('save clear of presets',box($('save')).top-box($('slots')).bottom>=6)}
ok('live',$('link').textContent=='Connected');const y=$('out').getBoundingClientRect().top;
key('ArrowUp','vset');await W(300);ok('step applies at once',vs()=='set to 13.00'&&$('apply').hidden);
for(let n=0;n<3;n++)key('ArrowDown','vset');await W(600);ok('quick steps all land',vs()=='set to 10.00');
type('vset','30');await W(200);ok('impossible value held',vs()=='set to 10.00'&&/16.75/.test($('warn').textContent)&&!$('undo').hidden&&$('apply').disabled);type('vset','6,5');await W(300);ok('then valid one applies',vs()=='set to 6.50');
$('slots').children[3].click();await W(300);ok('preset asks when live',vs()=='set to 6.50'&&!$('apply').hidden);key('ArrowUp','iset');await W(300);ok('step does not release a waiting preset',vs()=='set to 6.50');$('undo').click();ok('undo',$('apply').hidden);
type('ovp','14');type('ocp','2.5');await W(500);$('slots').children[3].click();$('apply').click();await W(300);{const s=await(await fetch('/api/state')).json();ok('apply preset',vs()=='set to 12.00'&&s.iset==2);ok('preset leaves cutoffs',s.ovp==14&&s.ocp==2.5)}$('slots').children[7].click();await W(300);ok('preset above cutoff warns',/cutoff/.test($('warn').textContent)&&!$('apply').hidden&&vs()=='set to 12.00');$('undo').click();
$('out').click();await W(300);$('slots').children[1].click();await W(300);ok('preset at once when off',vs()=='set to 5.00');$('out').click();await W(300);type('ovp','5.5');await W(300);
key('ArrowUp','vset');await W(300);ok('step past the cutoff waits',vs()=='set to 5.00'&&!$('apply').hidden&&/cutoff/.test($('warn').textContent));type('ovp','16');await W(300);ok('raising the cutoff releases it',vs()=='set to 6.00'&&$('apply').hidden);key('ArrowDown','vset');await W(300);
$('ask').click();key('ArrowUp','vset');await W(300);ok('ask setting holds steps',vs()=='set to 5.00'&&!$('apply').hidden);$('apply').click();await W(300);ok('then applies',vs()=='set to 6.00');$('ask').click();
T.fail=true;key('ArrowUp','vset');await W(300);ok('failed step kept, error shown',/not confirmed/.test($('err').textContent)&&!$('apply').hidden);T.fail=false;$('undo').click();
document.querySelector('[data-t=auto]').click();ok('switch does not move',Math.abs($('out').getBoundingClientRect().top-y)<1);
chg($('rv2'),'0,9');await W(200);$('r2').click();await W(400);ok('rule armed',document.querySelector('[data-t=auto]').className=='act'&&$('rv2').value=='0.9');await W(5000);ok('rule progress',$('rp2').value>.3&&$('mode').textContent!='Off');await W(6500);ok('low current turns off',$('mode').textContent=='Off'&&/current dropped/.test($('why').textContent));
$('r2').click();await W(200);chg($('rv0'),'x');await W(200);ok('bad number refused',$('rv0').value=='60'&&/above zero/.test($('err').textContent));
document.querySelector('[data-t=seq]').click();ok('switch still in place',Math.abs($('out').getBoundingClientRect().top-y)<1);
chg($('q0-2'),'2');chg($('q1-2'),'2');chg($('q2-2'),'2');chg($('q2-0'),'99');ok('step clamped',$('q2-0').value=='16.75');$('run').click();await W(400);ok('sequence over cutoff refused',/step 3 would trip/.test($('err').textContent)&&$('run').textContent!='Stop');chg($('q2-0'),'12');$('run').click();await W(500);ok('sequence starts output',vs()=='set to 5.00'&&/Step 1 of 3/.test($('sub').textContent)&&$('q0-0').disabled);await W(2300);ok('next step',vs()=='set to 9.00'&&document.querySelectorAll('.step')[1].className=='step now');await W(4500);ok('finishes off',/Sequence finished/.test($('why').textContent));
$('loop').click();$('run').click();await W(500);key('ArrowUp','vset');await W(600);ok('manual change stops sequence',$('run').textContent=='Run on live output'&&vs()=='set to 6.00');
$('add').click();ok('add step',document.querySelectorAll('.step').length==4);
T.offline=true;await W(900);ok('offline',document.querySelector('main').inert);T.offline=false;await W(900);ok('back',!document.querySelector('main').inert);
}catch(e){L.push('FAIL threw '+e.stack)}
document.body.innerHTML='<pre id=R>'+L.join('\n').replace(/</g,'&lt;')+'</pre>'})()
