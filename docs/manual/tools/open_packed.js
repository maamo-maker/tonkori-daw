#!/usr/bin/env node
/* Opens the packed manual (tools/pack.py) in Chrome as a file, with the network off, visits the cover and every chapter,
   and says which pictures did not load, what the page asked for outside itself, and whether the search answers.
   usage: node open_packed.js manual.html [folder for screenshots] [chapter ids...]      needs Node 22 and Chrome */
const { spawn } = require('child_process'); const http = require('http'); const fs = require('fs');
const file = require('path').resolve(process.argv[2]), shots = process.argv[3], hashes = process.argv.slice(4), os = require('os');
const p = spawn('google-chrome', ['--headless=new','--no-sandbox','--disable-gpu','--remote-debugging-port=9333','--user-data-dir=' + fs.mkdtempSync(os.tmpdir() + '/manual-'),'--window-size=1440,900','--proxy-server=127.0.0.1:9','about:blank'], { stdio: 'ignore' });
const get = u => new Promise((r, j) => http.get(u, x => { let b=''; x.on('data', d => b+=d); x.on('end', () => r(JSON.parse(b))); }).on('error', j));
(async () => { let t; for (let i=0;i<40;i++) { try { t=(await get('http://127.0.0.1:9333/json')).find(x=>x.type==='page'); if (t) break; } catch(e){} await new Promise(r=>setTimeout(r,250)); }
 const ws = new WebSocket(t.webSocketDebuggerUrl); await new Promise(r=>ws.onopen=r); let id=0; const wait={}, reqs=[], errs=[];
 ws.onmessage = m => { m=JSON.parse(m.data); if (m.id) wait[m.id](m.result||m.error); else if (m.method==='Network.requestWillBeSent') { const u=m.params.request.url; if (!u.startsWith('data:')) reqs.push(u.slice(0,120)); } else if (m.method==='Runtime.exceptionThrown') errs.push(m.params.exceptionDetails.text+' '+(m.params.exceptionDetails.exception||{}).description); else if (m.method==='Log.entryAdded') errs.push(m.params.entry.text); };
 const send=(method,params={})=>new Promise(r=>{ wait[++id]=r; ws.send(JSON.stringify({id,method,params})); });
 for (const d of ['Network','Runtime','Page','Log']) await send(d+'.enable');
 const ev = async e => (await send('Runtime.evaluate',{expression:e,returnByValue:true,awaitPromise:true})).result.value;
 const url='file://'+encodeURI(file); await send('Page.navigate',{url}); await new Promise(r=>setTimeout(r,2500));
 const list = hashes.length ? hashes : ['cover'].concat(await ev("JSON.stringify(Object.keys(window.TONKORI_MANUAL.text).length ? [...document.querySelectorAll('#heads a')].map(a=>a.getAttribute('href').slice(1)) : [])").then(JSON.parse));
 let bad=0, imgs=0, seen=new Set();
 for (const h of list) { if (seen.has(h)) continue; seen.add(h); await ev("location.hash='#"+h+"'"); await new Promise(r=>setTimeout(r,450));
  const s = JSON.parse(await ev("(async()=>{const im=[...document.querySelectorAll('#page img')];im.forEach(i=>i.loading='eager');await Promise.all(im.map(i=>i.decode().catch(()=>0)));return JSON.stringify({n:im.length,broken:im.filter(i=>!i.naturalWidth).map(i=>i.src.slice(0,80)),words:document.querySelector('#page').innerText.split(/\\s+/).length,t:(document.querySelector('#page h1')||{}).innerText,bad:/could not be loaded|Loading the manual/.test(document.querySelector('#page').innerText)})})()"));
  imgs+=s.n; if (s.broken.length||s.bad||s.words<40) { bad++; console.log('BAD',h,JSON.stringify(s)); }
  if (shots) { const c=await send('Page.captureScreenshot',{format:'png'}); fs.writeFileSync(shots+'/'+h.replace(/\W+/g,'_')+'.png',Buffer.from(c.data,'base64')); } }
 console.log(seen.size+' pages, '+imgs+' pictures, '+bad+' bad; fonts: '+await ev("document.fonts.ready.then(()=>[...document.fonts].filter(f=>f.status==='loaded').map(f=>f.family+' '+f.weight+' '+f.stretch).join('; '))"));
 await ev("(()=>{const q=document.querySelector('#q');q.value='Springtide';q.dispatchEvent(new Event('input'));})()"); await new Promise(r=>setTimeout(r,1500)); console.log('search: '+(await ev("document.querySelector('#found').innerText")).slice(0,160).replace(/\n/g,' / '));
 console.log('requests:',[...new Set(reqs.slice(1))].join(' ')||'none but itself'); console.log('errors:',[...new Set(errs)].slice(0,5).join(' | ')||'none'); ws.close(); p.kill(); process.exit(bad||reqs.length>1?1:0); })();
