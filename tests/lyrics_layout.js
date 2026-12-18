// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the real WebView page in headless Chrome with offline responses.
const fs=require('node:fs'),path=require('node:path'),os=require('node:os');
const {execFileSync}=require('node:child_process');
const {pathToFileURL}=require('node:url');
const temp=fs.mkdtempSync(path.join(os.tmpdir(),'mantra-lyrics-'));
const setup=`
window.chrome=window.chrome||{};
window.chrome.webview={addEventListener:(type,fn)=>window.send=data=>fn({data}),postMessage(){}};
window.fetch=async()=>({ok:true,json:async()=>({syncedLyrics:
    Array.from({length:18},(_,i)=>'[00:'+String(i).padStart(2,'0')+']A line of test lyrics '+i).join('\\n')})});
`;
const check=`
(async()=>{
    send('track\\nBand\\nAlbum\\nTitle\\n60');
    await new Promise(done=>setTimeout(done,10));
    send('8000');
    send('art\\n'+btoa(String.fromCharCode(10,55,210,0).repeat(256*256)));
    const main=document.querySelector('main'),line=main.querySelector('.active');
    const art=document.querySelector('#cover');
    function verify(ok,reason){if(!ok)throw Error(reason);}
    verify(line.textContent.endsWith('8'),'wrong line');
    const activeStyle=getComputedStyle(line);
    verify(activeStyle.backgroundColor!=='rgba(0, 0, 0, 0)' &&
           activeStyle.backgroundColor!==activeStyle.color,'missing reading bar');
    verify(art.offsetWidth>0 && art.offsetWidth===art.offsetHeight,'missing cover');
    verify(document.querySelector('h1').textContent==='Title','missing title');
    verify(document.body.scrollWidth===innerWidth && main.clientHeight>70,'layout overflow');
    verify(document.querySelector('footer').getBoundingClientRect().bottom<=innerHeight+1,'footer clipped');
    const a=main.getBoundingClientRect(),b=line.getBoundingClientRect();
    verify(Math.abs(a.top+a.bottom-b.top-b.bottom)<5,'missed centre');
    document.querySelector('#skin').click();
    verify(document.body.classList.contains('skin'),'skin switch');
    const slider=document.querySelector('input');
    slider.value=0;slider.dispatchEvent(new Event('input'));
    verify(document.querySelector('#backdrop').hidden && !art.hidden,'blur off');
    send('track\\nOther\\nNext\\nNew title\\n80');
    verify(art.hidden,'stale cover');
    document.body.dataset.result='ok';
})().catch(err=>document.body.dataset.result=err.message);
`;
try{
    const page=fs.readFileSync('assets/lyrics.html','utf8')
        .replace('connect-src https://lrclib.net',"connect-src 'none'")
        .replace('<script>','<script>'+setup)
        .replace('</script>','</script><script>'+check+'</script>');
    const file=path.join(temp,'lyrics.html');
    fs.writeFileSync(file,page);
    for(const size of ['470,560','360,400','1024,840']){
        const dom=execFileSync('google-chrome',['--headless','--disable-gpu','--disable-background-networking',
            '--no-first-run','--no-default-browser-check','--user-data-dir='+temp,'--force-prefers-reduced-motion',
            '--virtual-time-budget=1200','--window-size='+size,'--dump-dom',pathToFileURL(file).href],
            {encoding:'utf8',timeout:30000,stdio:['ignore','pipe','pipe']});
        const result=dom.match(/<body[^>]*data-result="([^"]+)"/)?.[1];
        if(result!=='ok')throw Error('Lyrics layout '+size+': '+(result||'test did not finish'));
        console.log('PASS lyrics layout, cover, centre, skin and blur at '+size);
    }
}finally{fs.rmSync(temp,{recursive:true,force:true});}
