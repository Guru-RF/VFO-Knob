/* Run radio.html itself with a tiny DOM and in-memory knob replies.
 * From the project root: node test/host/openx_web.cjs */
const assert = require('assert').strict, vm = require('vm');
const html = require('fs').readFileSync(__dirname + '/../../components/webcfg/www/radio.html', 'utf8');
const script = html.split('<script>')[1].split('</script>')[0];

async function check(radio, model) {
    const st = {radio, model, ready:true, smeter:-99, freq:7066400, mode:'cw', lo:100, hi:1100,
                agc:'auto', f_max:model==='X6200'?137000000:55000000};
    const el = () => ({children:[], dataset:{}, style:{setProperty(){}}, blur(){},
        set innerHTML(v){this.html=v; this.children=[]}, appendChild(b){this.children.push(b)},
        classList:{toggle(k,on){this[k]=on}, add(){}, remove(){}}});
    const ids = {}, $ = id => ids[id] || (ids[id]=el());
    const document = {getElementById:$, createElement:el, body:el(), documentElement:el(), querySelectorAll:()=>[]};
    let sent;
    async function fetch(url) {
        if (url.startsWith('/api/radio/set?')) sent=url.split('?')[1];
        return {ok:true, json:async()=>url==='/api/config'?{radio}:st};
    }
    const ctx = vm.createContext({document, fetch, location:{}, URLSearchParams, setTimeout(){}, clearTimeout(){}});
    vm.runInContext(script, ctx);
    await new Promise(resolve=>setImmediate(resolve));
    const show = fields => {Object.assign(st,fields); vm.runInContext('render()',ctx)};
    const keys = id => $(id).children.map(b=>b.dataset.v);
    const marked = id => $(id).children.find(b=>b.classList.on)?.dataset.v;
    function click(id, value, expected) {
        sent=undefined;
        $(id).children.find(b=>b.dataset.v===value).onclick();
        assert.equal(sent,expected,id+' '+value+' in '+st.mode);
    }
    if (radio==='icom') {
        assert.deepEqual(keys('agcs'),['fast','mid','slow']);
        show({filter:2}); click('filters',2,'filter=2'); return;
    }
    assert.deepEqual(keys('agcs'),['auto','fast','slow','off']);
    assert(keys('modes').includes('nfm') && !keys('modes').includes('rtty'));
    for (const m of ['sam','wfm']) assert.equal(keys('modes').includes(m),model==='X6200');
    assert.equal(keys('bands').includes(118000000),model==='X6200');
    click('agcs','auto','agc=auto'); click('modes','nfm','mode=nfm');
    click('filters',1500,'lo=0&hi=1500');
    show({lo:0,hi:1500}); click('filters',250,'lo=475&hi=725');
    show({ready:false}); show({ready:true}); click('filters',500,undefined);
    assert.match($('toast').textContent,/Narrow CW/);
    show({mode:'cwr',lo:-1100,hi:-100}); click('filters',700,'lo=-950&hi=-250');
    show({mode:'cw',lo:0,hi:1500}); click('filters',500,undefined);
    show({lo:500,hi:900}); click('filters',500,'lo=450&hi=950');
    show({lo:0,hi:1000}); click('filters',700,undefined); // cached 700 Hz tone cannot fit
    show({lo:100,hi:1100}); show({lo:0,hi:1500,radios:{sel:1,names:['A','B']}});
    click('filters',700,undefined);
    show({mode:'usb',lo:300,hi:3100}); assert.equal(marked('filters'),undefined);
    click('filters',3000,'lo=300&hi=3300'); click('filters',6000,'lo=0&hi=6000');
    show({mode:'digl',lo:-3000,hi:-200}); click('filters',2400,'lo=-2600&hi=-200');
    show({mode:'am'}); click('filters',6000,undefined); // old DIGL edges
    show({lo:0,hi:3000}); click('filters',6000,'lo=0&hi=6000');
    if (model!=='X6200') return;
    show({mode:'wfm',lo:0,hi:7000,freq:87500000});
    assert.equal(marked('bands'),100000000); assert.equal(marked('filters'),14000);
    assert.equal($('filtag').textContent,'14000 Hz'); click('filters',16000,'lo=0&hi=8000');
    show({freq:110000000}); assert.equal(marked('bands'),undefined);
    show({freq:137000000}); assert.equal(marked('bands'),118000000);
    click('bands',118000000,'freq=118000000');
    show({freq:7066400});
    for (const text of [$('freq').html.split('<')[0], '7.066400 MHz', '7,0664', '7066400', '7066.4 kHz']) {
        $('fin').value=text; sent=undefined; $('fform').onsubmit({preventDefault(){}});
        assert.equal(sent,'freq=7066400',text);
    }
    $('fin').value='7.066.40'; sent=undefined; $('fform').onsubmit({preventDefault(){}});
    assert.equal(sent,undefined);
}

(async()=>{
    for (const id of ['openx6x00','openx6bt']) for (const model of ['X6200','X6100']) await check(id,model);
    await check('icom','IC-705');
    console.log('OpenX6X00 web controls passed');
})().catch(err=>{console.error(err); process.exitCode=1});
