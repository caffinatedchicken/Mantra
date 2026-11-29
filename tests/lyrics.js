// Run with node tests/lyrics.js from the project root.
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const code=fs.readFileSync('assets/lyrics.html','utf8').split('<script>')[1].split('</script>')[0];
function element(){
    return {children:[],classList:{add(){},remove(){}},scrollIntoView(){},replaceChildren(...nodes){this.children=nodes;}};
}
const nodes={h1:element(),main:element(),button:element()};
let message,requests=[];
const style={setProperty(name,value){this[name]=value;}};
const context={document:{documentElement:{style},querySelector:key=>nodes[key],createElement:element},window:{scrollTo(){}},
    chrome:{webview:{addEventListener:(_,fn)=>message=fn,postMessage(){}}},URLSearchParams,AbortController,setTimeout,clearTimeout,
    fetch:(url,options)=>new Promise(resolve=>requests.push({url,options,resolve}))};
vm.runInNewContext(code,context);
const tick=()=>new Promise(resolve=>setImmediate(resolve));
(async()=>{
    message({data:'theme\n#123456\n#234567\n#abcdef\nGeorgia\n700\nitalic\nunderline'});
    assert.equal(style.fontFamily,'Georgia');assert.equal(style['--panel'],'#234567');assert.equal(style.color,'#abcdef');assert.equal(requests.length,0);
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
    message({data:'track\nArtist\nAlbum\nPlain\n32'});
    requests.at(-1).resolve({ok:true,json:async()=>({plainLyrics:'plain test'})});await tick();
    assert.equal(nodes.main.textContent,'plain test');
    message({data:'track\nArtist\nAlbum\nMissing\n32'});requests.at(-1).resolve({status:404});await tick();
    assert.match(nodes.main.textContent,/No matching/);
    message({data:'track\n\n\n\n0'});assert.equal(requests.length,4);
    console.log('PASS lyrics lookup, stale response, synced lines, seeking, plain lyrics, missing match and idle');
})().catch(error=>{console.error(error);process.exitCode=1;});
