// Checks web/setup.html with a simulated board (see run.py).
(async()=>{const W=t=>new Promise(r=>setTimeout(r,t)),L=[],ok=(n,c)=>L.push((c?'ok ':'FAIL ')+n);
addEventListener('error',e=>L.push('FAIL error '+e.message));
try{await W(2500);ok('networks listed, strongest first',[...$('list').children].map(b=>b.dataset.name).join()=='Home <b>,Cafe');ok('names are shown as text',!document.querySelector('#list b'));
$('list').children[0].click();ok('picking fills the name',$('ssid').value=='Home <b>'&&$('list').children[0].getAttribute('aria-pressed')=='true');
$('pass').value='bad';$('go').click();await W(100);ok('waits visibly',$('go').disabled&&/Connecting/.test($('go').textContent));await W(4000);ok('wrong password said',/password is wrong/.test($('bad').textContent)&&!$('go').disabled);
$('pass').value='good';$('go').click();await W(6000);ok('shows the new address',!$('done').hidden&&$('form').hidden&&$('ip').href=='http://192.0.2.7/'&&$('to').textContent=='Home <b>');
ok('leads to the panel',$('use').getAttribute('href')=='/');ok('no sideways scroll',document.documentElement.scrollWidth<=innerWidth);
}catch(e){L.push('FAIL threw '+e.stack)}
document.body.innerHTML='<pre id=R>'+L.join('\n').replace(/</g,'&lt;')+'</pre>'})()
