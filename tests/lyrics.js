// Run with node tests/lyrics.js from the project root.
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const code=fs.readFileSync('assets/lyrics.html','utf8').split('<script>')[1].split('</script>')[0];
function element(){
    const classes=new Set();
    return {children:[],classList:{add:k=>classes.add(k),remove:k=>classes.delete(k),
        toggle:(k,yes)=>yes?classes.add(k):classes.delete(k),contains:k=>classes.has(k)},
        setAttribute(k,v){this[k]=v;},scrollIntoView(){this.centred=true;},
        replaceChildren(...nodes){this.children=nodes;},
        getContext(){return {createImageData:(w,h)=>({data:new Uint8ClampedArray(w*h*4)}),putImageData:im=>this.image=im};}};
}
const nodes=Object.fromEntries(['h1','main','#retry','#cover','#backdrop','#credit','#album','#skin','input','.modes','label','body','small'].map(s=>[s,element()]));
nodes.input.value='24';
let message,requests=[];
const style={setProperty(name,value){this[name]=value;}};
const context={document:{body:nodes.body,documentElement:{style},querySelector:key=>nodes[key],createElement:element},
    window:{addEventListener(){}},atob:s=>Buffer.from(s,'base64').toString('binary'),
    chrome:{webview:{addEventListener:(_,fn)=>message=fn,postMessage(){}}},URLSearchParams,AbortController,setTimeout,clearTimeout,
    fetch:(url,options)=>new Promise(resolve=>requests.push({url,options,resolve}))};
vm.runInNewContext(code,context);
const tick=()=>new Promise(resolve=>setImmediate(resolve));
(async()=>{
    message({data:'theme\n#123456\n#234567\n#abcdef\nGeorgia\n700\nitalic\nunderline'});
    assert.equal(style.fontFamily,'Georgia');assert.equal(style['--panel'],'#234567');assert.equal(style['--ink'],'#abcdef');assert.equal(requests.length,0);
    message({data:'track\nA & B\nAlbum\nTrack\n123'});
    assert.equal(new URL(requests[0].url).searchParams.get('artist_name'),'A & B');
    message({data:'track\nSecond\nTwo\nTitle\n222'});
    assert(requests[0].options.signal.aborted);
    requests[1].resolve({ok:true,json:async()=>({syncedLyrics:'[00:01.50]one\n[00:04.010][00:09.1]two'})});
    requests[0].resolve({status:404});await tick();
    assert.deepEqual(nodes.main.children.map(p=>p.textContent),['one','two','two']);
    for(const [time,index] of [[500,-1],[4010,1],[1500,0],[9100,2]]){
        message({data:String(time)});assert.equal(vm.runInNewContext('current',context),index);
    }
    assert.equal(nodes.h1.textContent,'Title');assert.equal(nodes['#credit'].textContent,'Second  ·  Two');
    const art=(r,g,b)=>message({data:'art\n'+Buffer.alloc(256*256*4,Buffer.from([b,g,r,0])).toString('base64')});
    art(225,50,5);
    assert.deepEqual([...nodes['#cover'].image.data.slice(0,4)],[225,50,5,255]);
    assert.equal(nodes['#cover'].hidden,false);assert.equal(nodes['#backdrop'].hidden,false);
    assert.equal(nodes.main.children[2].centred,true);
    const warm=style['--highlight'];
    message({data:'theme\n#101010\n#303030\n#fafafa\nArial\n400\nnormal\n'});
    assert.equal(style['--highlight'],warm);
    nodes['#skin'].onclick();assert.equal(style['--highlight'],'#fafafa');
    nodes.input.value='0';nodes.input.oninput();
    assert(nodes['#backdrop'].hidden && !nodes['#cover'].hidden);
    nodes.input.value='37';nodes.input.oninput();
    assert(!nodes['#backdrop'].hidden);assert.equal(style['--blur'],'37px');
    assert.equal(requests.length,2);
    console.log('PASS album BGRX thumbnail, active line, live skin and blur controls');
    message({data:'track\nArtist\nAlbum\nPlain\n32'});
    assert(nodes['#cover'].hidden && nodes['#backdrop'].hidden && !nodes.main.classList.contains('synced'));
    art(20,80,240);assert.equal(style['--highlight'],'#fafafa');assert.equal(style['--blur'],'37px');
    nodes['#album'].onclick();assert.notEqual(style['--highlight'],warm);
    for(const c of [0,255]){
        art(c,c,c);
        assert.equal(style['--bg'],'rgb(19,19,19)');assert.equal(style['--ink'],'rgb(239,239,239)');
    }
    requests.at(-1).resolve({ok:true,json:async()=>({plainLyrics:'plain test'})});await tick();
    assert.equal(nodes.main.textContent,'plain test');
    message({data:'track\nArtist\nAlbum\nEstimated\n40'});
    message({data:'15000'});
    requests.at(-1).resolve({ok:true,json:async()=>({plainLyrics:'First\n\nSecond\nThird\nFourth'})});await tick();
    const rows=nodes.main.children;
    assert.equal(rows.length,4);assert.match(nodes.small.textContent,/Estimated/);
    const marked=i=>assert.deepEqual(rows.map(p=>p.classList.contains('active')),rows.map((p,n)=>n===i));
    marked(1);rows[2].onclick();marked(2);
    message({data:'15000'});marked(2);
    message({data:'27499'});marked(2);
    message({data:'27500'});marked(3);
    message({data:'7500'});marked(1);
    message({data:'0'});marked(0);
    assert.equal(requests.length,4);
    message({data:'track\nArtist\nAlbum\nMissing\n32'});requests.at(-1).resolve({status:404});await tick();
    assert.match(nodes.main.textContent,/No matching/);
    assert.equal(nodes.small.textContent,'LRCLIB');assert(!nodes.main.classList.contains('estimated'));
    assert.equal(style['--bg'],'#101010');assert(nodes['#cover'].hidden);
    art(20,80,240);assert(!nodes['#cover'].hidden);
    assert.match(nodes.main.textContent,/No matching/);
    message({data:'track\n\n\n\n0'});assert.equal(requests.length,5);assert(nodes['#cover'].hidden && nodes['#backdrop'].hidden);
    console.log('PASS lyrics lookup, stale response, synced lines, seeking, plain lyrics, missing match and idle');
})().catch(error=>{console.error(error);process.exitCode=1;});
