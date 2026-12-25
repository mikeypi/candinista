// Run: node --test tools/test_candinista_configurator.js
// Executes the actual inline configurator script in a small DOM/HTTP test double.
// No browser packages, CAN interface, or third-party modules are required.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const html = fs.readFileSync(path.join(__dirname, 'candinista-configurator.html'), 'utf8');
const script = html.split('<script>')[1].split('</script>')[0];

class Element {
    constructor(tag) {
        this.tag = tag; this.tagName = tag.toUpperCase(); this.children = []; this.dataset = {}; this.style = {setProperty(name,value){this[name]=value}};
        this.className = ''; this._text = ''; this.hidden = false; this.disabled = false;
        this.classList = {
            contains: name => this.className.split(' ').includes(name),
            add: name => { if (!this.className.split(' ').includes(name)) this.className += ' ' + name; },
            toggle: (name, enabled) => {
                this.className = this.className.split(' ').filter(s => s && s !== name).join(' ');
                if (enabled) this.classList.add(name);
            },
        };
    }
    set textContent(value) { this._text = String(value); this.children = []; }
    get textContent() { return this._text + this.children.map(c => c.textContent).join(''); }
    get firstElementChild() { return this.children[0]; }
    get lastElementChild() { return this.children.at(-1); }
    append(...children) { this.children.push(...children); }
    replaceChildren(...children) { this.textContent = ''; this.append(...children); }
    querySelectorAll(selector) {
        const matches = e => selector[0] === '.' ?
            e.className.split(' ').includes(selector.slice(1)) :
            selector[0] === '#' ? e.id === selector.slice(1) : e.tag === selector;
        return this.children.flatMap(c => [...(matches(c) ? [c] : []), ...c.querySelectorAll(selector)]);
    }
    querySelector(selector) { return this.querySelectorAll(selector)[0] || null; }
    setAttribute(name,value) { this[name] = String(value); }
    contains(element) { return this===element || this.children.some(c=>c.contains(element)); }
    focus() { this.focused=true; }
    showModal() { this.open=true; }
    close() { this.open=false; }
    addEventListener() {}
    scrollIntoView() {}
    getContext() {
        return new Proxy({}, {get: (target,name) => {
            if(name in target)return target[name];
            return (...args)=>{
                if(name==='clearRect')this.drawCalls=[];
                this.drawCalls??=[];
                for(const arg of args)if(typeof arg==='number')assert.ok(Number.isFinite(arg),'non-finite canvas coordinate');
                this.drawCalls.push({name,args});
            };
        }});
    }
    click() { return this.onclick?.(); }
}

function setup(options={}) {
    const body = new Element('body');
    // Mount the fixed elements declared in the HTML; render() builds the rest.
    for (const match of html.split('<script>')[0].matchAll(/<([a-z]+)\b[^>]*?\bid=(?:"([^"]+)"|([\w-]+))[^>]*>/g)) {
        const element = new Element(match[1]); element.id = match[2] || match[3];
        element.hidden = /\shidden(?:\s|>)/.test(match[0]);body.append(element);
    }
    body.append(new Element('main'));
    const listeners = new Map(), windowListeners = new Map();
    const document = {
        body,
        addEventListener: (type,fn) => listeners.set(type,fn),
        dispatch: (type,event) => listeners.get(type)?.(event),
        createElement: tag => new Element(tag),
        getElementById: id => body.querySelector('#' + id),
        querySelector: selector => body.querySelector(selector),
        querySelectorAll: selector => body.querySelectorAll(selector),
    };
    const context = vm.createContext({
        document, location: options.location || {protocol:'file:'},fetch:options.fetch,confirm:()=>true, window:{addEventListener:(type,fn)=>windowListeners.set(type,fn), removeEventListener:(type,fn)=>{if(windowListeners.get(type)===fn)windowListeners.delete(type)}},
        setTimeout: () => 1, clearTimeout: () => {},
        console, TextEncoder, alert: message => { throw Error(message); },
    });
    const run = code => vm.runInContext(code, context);
    run(script);
    return {run, context, document, windowListeners};
}

test('native decode order, strict calibration, masks and payload bounds', () => {
    const {run} = setup();
    run(`var base = {can_data_offset:'0',can_data_width:'4',signed:'true'};
        var raw = (s,bytes) => decodeRaw(s,{bytes});
        var stages = (s,r) => calibrationStages(s,r);`);
    assert.equal(run("raw(base,[255,255,255,254])"), -2);
    assert.equal(run("raw({...base,little_endian:'true'},[254,255,255,255])"), -2);
    assert.equal(run("raw({...base,signed:'false'},[255,255,255,255])"), 4294967295);
    assert.equal(run("raw({...base,signed:'false',mask:'0x80000000'},[255,255,255,255])"), 2147483648);
    assert.equal(run("sensorCanId({can_id:'600'})"), 0x600);
    assert.equal(run("sensorCanId({can_id:'B003'})"), 0xb003);
    assert.equal(run("raw({...base,can_data_width:'1',multiplexed:'true',multiplexer_value:'2'},[1])"), null);
    assert.throws(() => run("raw(base,[1,2])"), /Payload shorter/);
    assert.throws(() => run("raw({...base,mask:7},[1,2,3,4])"), /Invalid unsigned field mask/);
    assert.throws(() => run("stages({...base,raw_invalid:50},50)"), /INVALID raw sample/);
    assert.throws(() => run("stages({...base,x_values:[0,10,5],y_values:[0,20,10]},5)"), /strictly monotonic/);
    assert.throws(() => run("stages({...base,x_values:[0,0],y_values:[0,20]},5)"), /strictly monotonic/);
    assert.deepEqual(JSON.parse(run(`JSON.stringify(stages(
        {...base,x_values:['10','0'],y_values:['20','0'],scale:'2',offset:'-1'},50))`)),
        {interpolated:20,scaled:40,value:39});
    assert.equal(run("stages({...base,x_values:[0,10],y_values:[0,20]},5).value"), 10);
    assert.equal(run("stages({...base,x_values:[10,0],y_values:[20,0]},-5).value"), 0);
});

test('monitor persists through navigation and inspector reports matched samples', async () => {
    const {run,context,document} = setup();
    run(`data={sensors:[
        {register:'TEMP',can_id:'B003',can_data_offset:'1',can_data_width:'2',
            little_endian:'true',signed:'false',scale:'2',offset:'-3',raw_invalid:'65535',
            x_values:['100','0'],y_values:['50','0']},
        {register:'MUX_TEMP',can_id:'0x123',can_data_offset:'1',can_data_width:'1',
            multiplexed:'true',multiplexer_offset:'0',multiplexer_value:'1'},
        {register:'MISSING',can_id:'0x124',can_data_offset:'0',can_data_width:'1'}
        ]};
        baseline=last=JSON.stringify(data); remoteConnected=true; tab='Live CAN';render();check();`);
    const get = id => document.getElementById(id);
    assert.equal(get('validationSummary').textContent, 'Validation Passed');
    const original = run('JSON.stringify(data)');
    let starts = 0, stops = 0, polls = 0, startBody;
    const snapshot = {
        interface:'can0',
        frames:[
            {id:0xb003,extended:true,bytes:[0,50,0,0],age_ms:10,count:2,hz:10},
            {id:0x123,extended:false,bytes:[2,90],age_ms:20,count:2,hz:10},
        ],
        mux:[{id:0x123,extended:false,offset:0,value:1,bytes:[1,25],age_ms:30}],
    };
    context.request = async (url, body) => {
        if (url.endsWith('/start')) { starts++;startBody=JSON.parse(JSON.stringify(body));return {token:'test',interface:'can0'}; }
        if (url.endsWith('/stop')) { stops++;return {}; }
        polls++;return JSON.parse(JSON.stringify(snapshot));
    };
    run('liveRequest=request');
    await run('liveStart()');
    await Promise.resolve();
    assert.equal(starts,1);
    assert.deepEqual(startBody.mux,[[0x123,0,1]]);
    get('liveSensors').querySelector('button').click();
    assert.equal(run('tab'),'Sensors');
    assert.equal(get('liveInspector-value').textContent,'47');
    assert.equal(get('liveInspector-raw').textContent,'50');
    assert.equal(get('liveInspector-interpolated').textContent,'25');
    assert.equal(get('liveInspector-scaled').textContent,'50');
    assert.equal(get('liveInspectorBytes').querySelectorAll('.field').length,2);
    assert.equal(get('liveInspectorBytes').querySelector('.field').textContent,'Byte 132');
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('dirty'),false);
    assert.equal(run('history.length'),0);
    assert.equal(stops,0);

    run("data.sensors[0].scale='3';changed();render()");
    assert.equal(get('liveInspector-value').textContent,'72');
    assert.equal(run('dirty'),true);
    run('idx=1;render()');
    assert.equal(get('liveInspector-raw').textContent,'25');
    assert.equal(get('liveInspectorBytes').querySelector('.mux').textContent,'Byte 001');
    run("data.sensors[1].multiplexer_value='2';changed();render()");
    assert.match(get('liveInspectorDetail').textContent,/Stop and start/);
    assert.equal(get('liveInspector-raw').textContent,'—');
    run('idx=2;render()');
    assert.equal(get('liveInspectorState').textContent,'No data');
    run('idx=0;render()');
    snapshot.frames[0].age_ms=3000;
    await run('livePoll(live.epoch)');
    assert.equal(get('liveInspectorState').textContent,'Stale');
    get('livePause').click();
    assert.equal(get('liveInspectorState').textContent,'Paused · Stale');
    const before=polls;
    snapshot.frames[0].bytes=[0,100,0,0];snapshot.frames[0].age_ms=5;
    await run('livePoll(live.epoch)');
    assert.ok(polls>before);
    assert.equal(get('liveInspector-value').textContent,'72');
    get('livePause').click();
    await run('livePoll(live.epoch)');
    assert.equal(get('liveInspector-value').textContent,'147');
    snapshot.frames[0].bytes=[0,255,255,0];
    await run('livePoll(live.epoch)');
    assert.equal(get('liveInspectorState').textContent,'Invalid');
    assert.equal(get('liveInspector-raw').textContent,'65535');
    assert.equal(get('liveInspector-value').textContent,'—');
    snapshot.frames[0].bytes=[0,1];
    await run('livePoll(live.epoch)');
    assert.equal(get('liveInspectorState').textContent,'Decode error');
    run("tab='General';render()");
    assert.equal(get('liveIndicator').hidden,false);
    assert.equal(stops,0);
    await get('liveIndicatorStop').click();
    assert.equal(stops,1);
    run("tab='Sensors';idx=0;render()");
    assert.equal(get('liveInspectorState').textContent,'Last snapshot · Decode error');
    assert.equal(get('liveStart').disabled,false);
    snapshot.mux=[{id:0x123,extended:false,offset:0,value:2,bytes:[2,90],age_ms:5}];
    await run('liveStart()');
    await Promise.resolve();
    assert.equal(starts,2);
    assert.deepEqual(startBody.mux,[[0x123,0,2]]);
    run('idx=1;render()');
    assert.equal(get('liveInspector-value').textContent,'90');
    context.request=async()=>{throw Error('test disconnect')};
    run('liveRequest=request');
    await run('livePoll(live.epoch)');
    assert.match(get('liveStatus').textContent,/Monitor disconnected/);
    assert.equal(get('liveInspectorState').textContent,'Last snapshot · Valid');
});

test('restricted YAML reader permits descending native sensor calibration', () => {
    const {run,context} = setup();
    context.config = `sensors:
- name: Temperature
  register: TEMP
  can_id: B003
  can_data_offset: 0
  can_data_width: 2
  x_values:
  - 100
  - 0
  y_values:
  - 50
  - 0
`;
    assert.deepEqual(JSON.parse(run('data=parse(config);JSON.stringify(check())')),[]);
    assert.equal(run('calibrated(data.sensors[0],50)'),25);
});

test('outside click dismisses command menus without dismissing their own contents', () => {
    const {document} = setup();
    const menus = document.querySelectorAll('.command-menu');
    const [load,save] = menus;
    load.open = true;
    document.dispatch('click',{target:load.querySelector('summary')});
    assert.equal(load.open,true);
    document.dispatch('click',{target:document.getElementById('edit')});
    assert.equal(load.open,false);
    load.open = save.open = true;
    document.dispatch('click',{target:save.querySelector('summary')});
    assert.equal(load.open,false);
    assert.equal(save.open,true);
    let prevented=false;
    document.dispatch('keydown',{key:'Escape',preventDefault:()=>{prevented=true;}});
    assert.equal(save.open,false);
    assert.equal(prevented,true);
    assert.equal(save.querySelector('summary').focused,true);
});

test('configuration and candump headers reflect actual source, edits, undo and summary', async () => {
    const yaml = `sensors:
- name: Temperature
  register: TEMP
  can_id: 0x123
  can_data_offset: 0
  can_data_width: 1
`;
    const remotePath = '/home/joe/candinista/config.yaml';
    const dumpPath = '/home/joe/candinista/can.dump';
    const recording={id:'dump/can.dump',kind:'dump',name:'can.dump',path:dumpPath,size:50,modified:'2026-12-17T00:00:00Z'};
    const dump = 'can0 123 [1] 0A\ncan0 124 [1] FF\ninvalid line\n';
    const {run,document} = setup({
        location:{protocol:'http:',hostname:'localhost'},
        fetch:async (url,opts)=>{
            let result;
            if(url==='/api/recordings')result={files:[recording]};
            else if(url.startsWith('/api/files?'))result={path:'/home/joe/candinista',parent:'/home/joe',roots:['/home/joe'],
                default_config:remotePath,entries:[{name:'config.yaml',path:remotePath,type:'file',size:yaml.length},{name:'can.dump',path:dumpPath,type:'file',size:50}]};
            else if(url==='/api/config/preview')result={changed:true,diff:'-  scale: 1\n+  scale: 2',truncated:false,path:remotePath};
            else if(url==='/api/config'&&opts.method==='PUT')result={changed:true,revision:'saved',backup:'config.yaml.bak',path:remotePath};
            else if(url.startsWith('/api/config?path='))result={yaml,path:remotePath,revision:'test'};
            else if(url==='/api/config/validate')result={valid:true};
            else if(url.startsWith('/api/files/dump?path='))return {ok:true,text:async()=>dump};
            else throw Error('Unexpected request: '+url);
            return {ok:true,json:async()=>result};
        },
    });
    const get=id=>document.getElementById(id);
    assert.equal(get('validationSummary').hidden,true);
    assert.equal(get('dumpRow').hidden,true);
    await run('remoteLoad.click()');
    get('remotePickerDefault').click();await get('remotePickerOpen').click();
    assert.equal(get('configName').textContent,'Configuration: '+remotePath+' (remote) (unmodified)');
    assert.equal(get('validationSummary').textContent,'Validation Passed');
    assert.equal(get('validationSummary').dataset.state,'pass');
    get('validationSummary').click();
    assert.equal(get('validationDetail').hidden,false);
    run("data.sensors[0].scale='2';changed()");
    assert.equal(get('configName').textContent,'Configuration: '+remotePath+' (remote) (modified)');
    assert.equal(get('validationDetail').hidden,true);
    get('undo').click();
    assert.equal(get('configName').textContent,'Configuration: '+remotePath+' (remote) (unmodified)');
    run("data.sensors[0].scale='2';changed()");
    await run('remoteSave.click()');
    assert.equal(get('deploymentReview').open,true);
    assert.equal(get('configName').textContent,'Configuration: '+remotePath+' (remote) (modified)');
    await get('deploymentApply').click();
    assert.equal(get('configName').textContent,'Configuration: '+remotePath+' (remote) (unmodified)');
    await run('remoteValidate.click()');
    assert.equal(get('validationSummary').textContent,'Validation Passed');
    assert.match(get('validationDetail').textContent,/Native validation passed on Remote/);

    // Select a remote dump through the directory picker.
    await run('remoteDump()');
    get('remotePickerList').querySelectorAll('button').find(b=>b.textContent==='can.dump').click();
    await get('remotePickerOpen').click();
    assert.equal(get('dumpPath').textContent,'Candump: '+dumpPath+' (remote)');
    assert.equal(get('dumpRow').hidden,false);
    assert.equal(get('dumpSummaryPanel').hidden,true);
    assert.equal(get('issues').textContent,'');
    get('dumpSummaryButton').click();
    assert.match(get('dumpSummaryPanel').textContent,/2 frames · 1 skipped lines/);
    assert.match(get('dumpSummaryPanel').textContent,/0x123 · 1 frames · TEMP/);
    run("tab='Sensors';render()");
    assert.equal(get('edit').querySelectorAll('details').length,0);
    assert.equal(get('dumpSummaryPanel').hidden,false);
    get('dumpSummaryButton').click();
    assert.equal(get('dumpSummaryPanel').hidden,true);

    // Browser file inputs provide a filename, not an absolute local path.
    get('file').files=[{name:'local.yaml',text:async()=>yaml}];
    await get('file').onchange();
    assert.equal(get('configName').textContent,'Configuration: local.yaml (local) (unmodified)');
    get('dump').files=[{name:'local.dump',text:async()=>dump}];
    await get('dump').onchange();
    assert.equal(get('dumpPath').textContent,'Candump: local.dump (local)');
    assert.equal(get('dumpSummaryPanel').hidden,true);
});

test('rolling history counts distinct valid samples, tracks mux rate and resets independently', async () => {
    const {run,context,document}=setup();
    run(`data={sensors:[
        {register:'SENSOR',can_id:'0x123',can_data_offset:'1',can_data_width:'1',raw_invalid:'255'},
        {register:'MUX',can_id:'0x123',can_data_offset:'1',can_data_width:'1',multiplexed:'true',
            multiplexer_offset:'0',multiplexer_value:'2'}
        ]}; baseline=last=JSON.stringify(data);remoteConnected=true;tab='Sensors';render();`);
    const get=id=>document.getElementById(id),text=id=>get(id).textContent;
    const snapshot={
        interface:'can0',elapsed_ms:1000,
        frames:[{id:0x123,extended:false,bytes:[1,10],age_ms:20,count:100,hz:100}],
        mux:[{id:0x123,extended:false,offset:0,value:2,bytes:[2,80],age_ms:30,count:20,hz:20}],
    };
    context.request=async url=>{
        if(url.endsWith('/start'))return {token:'test',interface:'can0'};
        if(url.endsWith('/stop'))return {};
        return JSON.parse(JSON.stringify(snapshot));
    };
    run('liveRequest=request');
    await run('liveStart()');await Promise.resolve();
    const poll=async (time)=>{snapshot.elapsed_ms=time;await run('livePoll(live.epoch)');};
    const first=()=>JSON.parse(run('JSON.stringify(liveStatsFor(data.sensors[0]))'));
    assert.equal(text('liveStats-hz'),'100.0 Hz');
    assert.equal(text('liveStats-count'),'100');
    assert.equal(text('liveStats-samples'),'1');
    assert.equal(text('liveStats-min'),'10');
    assert.equal(text('liveStats-max'),'10');
    assert.equal(first().points[0].t,980);
    snapshot.frames[0].age_ms=520;
    snapshot.mux[0].age_ms=530;
    await poll(1500); // No new frames: do not count a repeated snapshot.
    assert.equal(text('liveStats-samples'),'1');
    snapshot.frames[0].bytes=[1,30];snapshot.frames[0].count=120;snapshot.frames[0].age_ms=5;
    await poll(2000);
    assert.equal(text('liveStats-samples'),'2');
    assert.equal(text('liveStats-max'),'30');
    run('idx=1;render()');
    assert.equal(text('liveStats-hz'),'20.0 Hz');
    assert.equal(text('liveStats-count'),'20');
    assert.equal(text('liveStats-samples'),'1');
    assert.equal(text('liveStats-max'),'80');

    // Track both sensors even when a different tab is visible.
    run("tab='General';render()");
    snapshot.frames[0].bytes=[1,5];snapshot.frames[0].count=130;
    snapshot.mux[0].bytes=[2,60];snapshot.mux[0].count=21;snapshot.mux[0].hz=2;
    await poll(2500);
    run("tab='Sensors';idx=0;render()");
    assert.equal(text('liveStats-min'),'5');
    assert.equal(text('liveStats-samples'),'3');
    // Invalid/stale samples do not contribute to extrema or graph.
    snapshot.frames[0].bytes=[1,255];snapshot.frames[0].count=140;
    await poll(3000);
    assert.equal(text('liveStats-samples'),'3');
    snapshot.frames[0].bytes=[1,40];snapshot.frames[0].count=150;
    await poll(3500);
    assert.equal(first().points.at(-1).gap,true);
    assert.equal(text('liveStats-max'),'40');
    snapshot.frames[0].bytes=[1,250];snapshot.frames[0].count=151;snapshot.frames[0].age_ms=2501;
    await poll(6200);
    assert.equal(text('liveStats-max'),'40');
    assert.equal(text('liveStats-samples'),'4');
    get('livePause').click();
    snapshot.frames[0].bytes=[1,90];snapshot.frames[0].count=200;snapshot.frames[0].age_ms=5;
    await poll(7500);
    assert.equal(text('liveStats-samples'),'4');
    assert.equal(run('live.plotNow'),6200);
    get('livePause').click();
    await poll(8000);
    assert.equal(text('liveStats-max'),'90');
    assert.equal(first().points.at(-1).gap,true);

    get('liveStatsReset').click();
    assert.equal(text('liveStats-samples'),'0');
    assert.equal(text('liveStats-max'),'—');
    assert.equal(text('liveStats-count'),'200'); // server counters are session totals
    assert.equal(first().points.length,0);
    await poll(8500);
    assert.equal(text('liveStats-samples'),'0');
    snapshot.frames[0].bytes=[1,42];snapshot.frames[0].count=201;
    await poll(9000);
    assert.equal(text('liveStats-samples'),'1');
    assert.equal(text('liveStats-min'),'42');
    run('idx=1;render()');
    assert.equal(text('liveStats-samples'),'2'); // another sensor is not reset
    run('idx=0;render()');
    snapshot.frames[0].bytes=[1,55];snapshot.frames[0].count=202;
    await poll(70000);
    assert.equal(first().points.length,1);
    assert.equal(text('liveStats-samples'),'2');
    assert.equal(text('liveStats-min'),'42'); // extrema are since reset, not just 60 seconds
    assert.equal(text('liveStats-max'),'55');
    run("data.sensors[0].scale='2';changed();render()");
    assert.equal(text('liveStats-samples'),'0'); // differently calibrated readings not mixed
    assert.equal(text('liveInspector-value'),'110');
    snapshot.frames[0].count=203;
    await poll(70500);
    assert.equal(text('liveStats-min'),'110');
    await run('liveStop()');
    assert.equal(text('liveStats-samples'),'1');
    assert.match(text('liveInspectorState'),/Last snapshot/);
    assert.equal(run('history.length'),1); // only configuration edit, not samples/reset

    // Restart is a new diagnostic session; no data from the previous capture.
    snapshot.elapsed_ms=500;snapshot.frames[0].count=1;
    await run('liveStart()');await Promise.resolve();
    assert.equal(text('liveStats-samples'),'1');
    assert.equal(text('liveStats-count'),'1');
    assert.equal(first().points.length,1);
});

test('calibration interpolation metadata follows native endpoints and descending tables', () => {
    const {run}=setup();
    run("var sensor={can_data_offset:'0',can_data_width:'2',x_values:['100','50','0'],y_values:['10','20','30'],scale:'2',offset:'-3'}");
    const evalAt=raw=>JSON.parse(run('JSON.stringify(calibrationEvaluation(sensor,'+raw+'))'));
    assert.deepEqual(evalAt(75).blend,{value:15,mode:'interpolate',left:1,right:2,mu:0.5});
    assert.equal(evalAt(75).stages.value,27);
    assert.equal(evalAt(50).blend.mode,'exact');
    assert.equal(evalAt(100).blend.mode,'exact');
    assert.equal(evalAt(120).blend.mode,'above');
    assert.equal(evalAt(120).stages.value,17);
    assert.equal(evalAt(-2).blend.mode,'below');
    assert.equal(evalAt(-2).stages.value,57);
    assert.deepEqual(JSON.parse(run('JSON.stringify(sensor.x_values)')),['100','50','0']);
    assert.equal(run("calibrationEvaluation({...sensor,scale:'-2',offset:'5'},75).stages.value"),-25);
});

test('calibration CSV accepts common headers, ascending/descending and precision, rejects bad rows', () => {
    const {run,context}=setup();
    const parseCSV=text=>{
        context.csv=text;return JSON.parse(run('JSON.stringify(parseCalibrationCSV(csv))'));
    };
    assert.deepEqual(parseCSV('\uFEFF"Raw X","Calibrated Y"\r\n"1e2","-3.25"\r\n50,.125\r\n\r\n0,+1.2345678901234\r\n'),
        {x_values:['1e2','50','0'],y_values:['-3.25','.125','+1.2345678901234']});
    assert.deepEqual(parseCSV('0,1\n10,2\n'),{x_values:['0','10'],y_values:['1','2']});
    assert.throws(()=>parseCSV('raw,calibrated\n10,2\n10,3\n'),/strictly monotonic/);
    assert.throws(()=>parseCSV('1,2\n3,4\n2,5'),/strictly monotonic/);
    assert.throws(()=>parseCSV('1,2\n3,'),/finite numbers/);
    assert.throws(()=>parseCSV('1,2,3\n3,4,5'),/two comma-separated columns/);
    assert.throws(()=>parseCSV('1,NaN\n2,1'),/finite numbers/);
    assert.throws(()=>parseCSV('1,2\n2,1e999'),/finite numbers/);
    assert.throws(()=>parseCSV('X,Y\n1,2'),/at least two/);
    assert.throws(()=>parseCSV('0,0\n'.repeat(2049)),/Maximum 2048/);
});

test('calibration curve follows live samples and highlights the matching configured rows', async () => {
    const {run,context,document}=setup();
    run("data={sensors:[{register:'CAL',can_id:'0x123',can_data_offset:'0',can_data_width:'1',x_values:['100','50','0'],y_values:['10','20','30'],raw_invalid:'255',scale:'2',offset:'-3'}]};baseline=last=JSON.stringify(data);tab='Sensors';idx=0;remoteConnected=true;render()");
    const get=id=>document.getElementById(id),text=id=>get(id).textContent;
    const highlighted=()=>get('calibrationPairRows').querySelectorAll('.calibration-bracket').map(row=>row.dataset.pairIndex);
    const original=run('JSON.stringify(data)');
    get('calibrationTestRaw').value='75';get('calibrationTestRaw').oninput();
    assert.match(text('calibrationTestResult'),/15 × 2 − 3 = 27/);
    assert.match(text('calibrationPlotNote'),/Manual test/);
    assert.deepEqual(highlighted(),['0','1']);
    const snapshot={
        interface:'can0',elapsed_ms:1000,frames:[{id:0x123,extended:false,bytes:[25],count:1,hz:10,age_ms:0}],mux:[],
    };
    context.request=async url=>url.endsWith('/start')?{token:'test',interface:'can0'}:
        url.endsWith('/stop')?{}:JSON.parse(JSON.stringify(snapshot));
    run('liveRequest=request');
    await run('liveStart()');await Promise.resolve();
    assert.match(text('calibrationLiveResult'),/Raw 25 · Y 25 · 25 × 2 − 3 = 47/);
    assert.match(text('calibrationLiveSegment'),/between \(0, 30\) and \(50, 20\)/);
    assert.match(text('calibrationPlotNote'),/Live reading \(Valid\)/);
    assert.deepEqual(highlighted(),['1','2']);
    const calls=get('calibrationCanvas').drawCalls;
    assert.ok(calls.some(c=>c.name==='setLineDash'&&String(c.args[0])==='7,4'),'scaled curve is dashed');
    assert.ok(calls.filter(c=>c.name==='arc').length>=7,'curve vertices, brackets and two reading markers drawn');
    assert.equal(get('calibrationTestRaw').value,'75');
    snapshot.frames[0].bytes=[120];snapshot.frames[0].count=2;snapshot.elapsed_ms=1500;
    await run('livePoll(live.epoch)');
    assert.match(text('calibrationLiveSegment'),/Clamped to upper X endpoint \(100, 10\)/);
    assert.match(text('calibrationLiveResult'),/= 17/);
    assert.deepEqual(highlighted(),['0']);
    get('livePause').click();
    assert.match(text('calibrationPlotNote'),/Paused/);
    get('livePause').click();
    snapshot.frames[0].bytes=[255];snapshot.frames[0].count=3;snapshot.elapsed_ms=2000;
    await run('livePoll(live.epoch)');
    assert.match(text('calibrationLiveResult'),/INVALID raw sample/);
    assert.match(text('calibrationPlotNote'),/Manual test/);
    assert.deepEqual(highlighted(),['0','1']);
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('history.length'),0);
});

test('CSV import replaces pairs atomically, is undoable, and cannot modify a switched sensor', async () => {
    const {run,context,document}=setup();
    run("data={sensors:[{register:'CAL',can_id:'0x123',can_data_offset:'0',can_data_width:'1',x_values:['0','100'],y_values:['0','10']},{register:'SECOND',can_id:'0x124',can_data_offset:'0',can_data_width:'1'}]};baseline=last=JSON.stringify(data);tab='Sensors';idx=0;render()");
    const get=id=>document.getElementById(id),original=run('JSON.stringify(data)');
    const importCSV=async (text,name='test.csv')=>{
        const file=get('calibrationImportFile');file.files=[{name,size:text.length,text:async()=>text}];await file.onchange();
    };
    await importCSV('1,2\n1,3');
    assert.match(get('calibrationImportStatus').textContent,/strictly monotonic/);
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('history.length'),0);
    context.confirm=()=>false;
    await importCSV('100,50\n0,0');
    assert.equal(run('JSON.stringify(data)'),original);
    context.confirm=()=>true;
    await importCSV('raw,calibrated\n100,50\n0,0');
    assert.match(get('calibrationImportStatus').textContent,/Imported 2 pairs/);
    assert.deepEqual(JSON.parse(run('JSON.stringify(data.sensors[0].x_values)')),['100','0']);
    assert.equal(run('history.length'),1);
    assert.equal(run('calibrated(data.sensors[0],50)'),25);
    get('undo').click();
    assert.equal(run('JSON.stringify(data)'),original);
    let release;
    const file=get('calibrationImportFile');
    file.files=[{name:'slow.csv',size:10,text:()=>new Promise(resolve=>{release=resolve})}];
    const pending=file.onchange();
    run('idx=1;render()');release('1,2\n2,3');await pending;
    assert.equal(run('JSON.stringify(data)'),original);
});

test('deploy and restore require an explicit reviewed write and preserve editor on failure', async () => {
    const old = 'sensors:\n- name: Original\n  register: TEMP\n  can_id: 0x123\n  can_data_offset: 0\n  can_data_width: 1\n  scale: 1\n';
    const path='/home/joe/candinista/config.yaml',name='config.yaml.20261219T123456000000Z.bak';
    let current=old,revision='r0',backupYaml=old,backupRevision='b0',writes=0,restores=0,rejectRestore=false;
    const {run,context,document}=setup({location:{protocol:'http:',hostname:'localhost'},fetch:async (url,options)=>{
        let j,status=200;
        const body=options?.body?JSON.parse(options.body):null;
        if(url==='/api/recordings')j={files:[]};
        else if(url.startsWith('/api/files?'))j={path:'/home/joe/candinista',parent:'/home/joe',roots:['/home/joe'],
            default_config:path,entries:[{name:'config.yaml',path,type:'file',size:old.length}]};
        else if(url.startsWith('/api/config?path=')&&options.method==='GET')j={yaml:current,revision,path};
        else if(url==='/api/config/preview'){
            if(body.revision!==revision){status=409;j={error:'Configuration changed on Remote'};}
            else j={changed:body.yaml!==current,diff:body.yaml!==current?'--- Current remote\n+++ Proposed\n- old\n+ new':'',truncated:false,path};
        }else if(url==='/api/config'&&options.method==='PUT'){
            writes++;
            assert.equal(body.revision,revision);assert.equal(body.path,path);
            backupYaml=current;current=body.yaml;revision='r1';
            j={changed:true,revision,path,backup:name,restart_required:true};
        }else if(url.startsWith('/api/config/backups?path='))j={backups:[{name,created:'2026-12-19T12:34:56+00:00',size:old.length}],truncated:false,path};
        else if(url.startsWith('/api/config/backups/'))j={name,yaml:backupYaml,revision:backupRevision,created:'2026-12-19T12:34:56+00:00'};
        else if(url==='/api/config/restore'){
            restores++;
            assert.equal(body.backup,name);assert.equal(body.backup_revision,backupRevision);assert.equal(body.revision,revision);assert.equal(body.path,path);
            if(rejectRestore){status=422;j={error:'Native validation failed',details:'Invalid backup'};}
            else{
                const before=current;current=backupYaml;backupYaml=before;revision='r2';backupRevision='b1';
                j={changed:true,revision,path,backup:'new-backup.bak',restart_required:true};
            }
        }else throw Error('Unexpected request: '+url);
        return {ok:status===200,status,json:async()=>j};
    }});
    const get=id=>document.getElementById(id);
    await run('remoteLoad.click()');
    get('remotePickerDefault').click();await get('remotePickerOpen').click();
    await run('remoteSave.click()');
    assert.equal(get('deploymentApply').disabled,true);
    assert.match(get('deploymentSummary').textContent,/identical/);
    get('deploymentReview').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    run("data.sensors[0].scale='2';changed()");
    await run('remoteSave.click()');
    assert.equal(writes,0);
    assert.equal(get('deploymentReview').open,true);
    assert.match(get('deploymentDiff').textContent,/\+ new/);
    get('deploymentReview').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    assert.equal(writes,0);
    assert.equal(run('dirty'),true);
    await run('remoteSave.click()');
    await get('deploymentApply').click();
    assert.equal(writes,1);
    assert.equal(get('deploymentReview').open,false);
    assert.equal(run('dirty'),false);
    assert.equal(run('remoteRevision'),'r1');
    assert.match(get('issues').textContent,/Backup:.*restart Candinista/);

    run("data.sensors[0].scale='3';changed()");
    await run('remoteHistory()');
    assert.equal(get('backupHistory').open,true);
    assert.equal(get('backupSelect').value,name);
    await get('backupPreview').click();
    assert.equal(restores,0);
    assert.equal(get('deploymentApply').textContent,'Validate and restore');
    context.confirm=()=>false;
    await get('deploymentApply').click();
    assert.equal(restores,0);
    assert.equal(run('data.sensors[0].scale'),'3');
    context.confirm=()=>true;
    rejectRestore=true;
    await get('deploymentApply').click();
    assert.equal(restores,1);
    assert.equal(run('data.sensors[0].scale'),'3');
    assert.equal(run('dirty'),true);
    assert.match(get('deploymentStatus').textContent,/No configuration was replaced/);
    assert.equal(get('deploymentApply').disabled,true);
    get('deploymentReview').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();

    rejectRestore=false;
    await run('remoteHistory()');
    await get('backupPreview').click();
    await get('deploymentApply').click();
    assert.equal(restores,2);
    assert.equal(run('data.sensors[0].scale'),'1');
    assert.equal(run('remoteRevision'),'r2');
    assert.equal(run('dirty'),false);
    assert.match(get('issues').textContent,/Restored on Remote/);
    run("data.sensors[0].scale='4';changed()");
    revision='external';
    await run('remoteSave.click()');
    assert.match(get('issues').textContent,/Configuration changed on Remote/);
    assert.equal(writes,1);
    assert.equal(run('dirty'),true);
});

test('preview uses canonical gauge limits and warnings, converts only displayed quantities', () => {
    const {run}=setup();
    run(`var panel={type:'radial_temperature',units:'°F',min_value:'0',max_value:'120',
        low_warn:'10',high_warn:'105',registers:{value:'WATER'}};
        var values=new Map([['WATER',{status:'Valid',value:100,age:25}]]);`);
    assert.equal(run('previewScalar(panel,values).value'),212);
    assert.equal(run('previewScalar(panel,values).min'),32);
    assert.equal(run('previewScalar(panel,values).max'),248);
    assert.equal(run('previewScalar(panel,values).fraction'),100/120);
    assert.equal(run('previewScalar(panel,values).warning'),'');
    run("values.get('WATER').value=106");
    assert.equal(run('previewScalar(panel,values).warning'),'high');
    run("values.get('WATER').value=-3");
    assert.equal(run('previewScalar(panel,values).warning'),'low');
    assert.equal(run('previewScalar(panel,values).fraction'),0);
    run("values.get('WATER').value=200");
    assert.equal(run('previewScalar(panel,values).fraction'),1);
    assert.equal(run("previewScalar({...panel,low_warn:0,high_warn:0},values).warning"),'');
    assert.equal(run("previewScalar({...panel,max_value:0},values).range"),false);
    assert.equal(run("previewScalar({...panel,units:'watts'},values).value"),null);
    assert.equal(run("previewScalar({...panel,registers:{value:'MISSING'}},values).value"),null);
    run("values.get('WATER').status='Stale'");
    assert.equal(run('previewScalar(panel,values).value'),null);
    assert.equal(run('previewScalar(panel,values).fraction'),null);
    assert.equal(run("previewConvert(1,previewUnit('psi'))"),14.503773773);
    assert.equal(run("previewConvert(2,previewUnit('kPa'))"),200);
    assert.ok(Math.abs(run("previewConvert(100,previewUnit('mph'))")-62.1371)<1e-9);
    assert.equal(run("previewFormat(123.456,'%.2f')"),'123.46');
    assert.equal(run("previewFormat(123.456,'%.999999f')"),'123.5');
});

test('preview shares monitor, renders layer spans and distinguishes invalid, stale and retained samples', () => {
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data={theme:'analog_1970s',sensors:[
        {register:'WATER',can_id:'123',can_data_offset:0,can_data_width:1,raw_invalid:255},
        {register:'OIL',can_id:'124',can_data_offset:0,can_data_width:1,scale:'0.1'}
    ],panels:[
        {type:'radial_temperature',label:'Water',units:'°F',output_format:'%.0f',min_value:0,max_value:120,
            low_warn:10,high_warn:105,registers:{value:'WATER'},row_index:0,column_index:0,column_span:2,border:'true'},
        {type:'vertical_linear_pressure',label:'Oil',units:'psi',output_format:'%.1f',
            min_value:0,max_value:10,registers:{value:'OIL'},row_index:1,column_index:1},
        {type:'text',label:'Water metric',units:'C',registers:{value:'WATER'},layer_index:1},
        {type:'linear_pressure',label:'Overlapping',units:'bar',registers:{value:'OIL'},row_index:1,column_index:1}
    ]};baseline=last=JSON.stringify(data);tab='Dashboard';remoteConnected=true;render();`);
    const original=run('JSON.stringify(data)');
    get('edit').querySelectorAll('button').find(b=>b.textContent==='Live preview').click();
    assert.equal(run('tab'),'Preview');
    get('previewMode').value='layer';get('previewMode').onchange();
    assert.match(get('previewState').textContent,/No live snapshot/);
    assert.match(get('previewBody0').textContent,/No data/);
    assert.equal(get('previewGrid').children.length,2);
    assert.equal(get('previewGrid').children[0].style.gridArea,'1/1/span 1/span 2');
    assert.match(get('edit').textContent,/Skipped 1 overlapping/);
    run(`live.token='test';live.snapshot={interface:'can0',frames:[
        {id:0x123,bytes:[100],age_ms:30,count:1,hz:1},
        {id:0x124,bytes:[50],age_ms:2100,count:1,hz:1}
    ]};liveDisplay();`);
    assert.match(get('previewState').textContent,/Live snapshot/);
    assert.match(get('previewBody0').textContent,/212/);
    assert.match(get('previewBody0').textContent,/Valid/);
    assert.match(get('previewBody1').textContent,/Stale/);
    assert.equal(get('previewBody1').querySelector('.preview-value').textContent,'—');
    run("live.snapshot.frames[1].age_ms=10;liveDisplay()");
    assert.match(get('previewBody1').textContent,/72\.5/);
    assert.ok(get('previewBody1').querySelector('canvas').drawCalls.some(c=>c.name==='closePath'));
    assert.ok(get('previewBody0').querySelector('canvas').drawCalls.some(c=>c.name==='arc'));
    run("live.snapshot.frames[0].bytes=[255];liveDisplay()");
    assert.match(get('previewBody0').textContent,/Invalid/);
    assert.equal(get('previewBody0').querySelector('.preview-value').textContent,'—');
    run("live.snapshot.frames[0].bytes=[110];liveDisplay()");
    assert.match(get('previewBody0').textContent,/High warning/);
    get('livePause').click();
    assert.match(get('previewState').textContent,/Paused/);
    assert.match(get('previewBody0').textContent,/230/);
    get('livePause').click();
    assert.match(get('previewState').textContent,/Waiting for the first live snapshot/);
    assert.equal(get('previewBody0').querySelector('.preview-value').textContent,'—');
    run("live.snapshot={frames:[{id:0x123,bytes:[110],age_ms:10}]};live.token=null;liveDisplay()");
    assert.match(get('previewState').textContent,/last snapshot/);
    const select=get('previewLayer');select.value=1;select.onchange();
    assert.equal(get('previewGrid').children.length,1);
    assert.equal(get('previewGrid').style.gridTemplateColumns,'repeat(2,minmax(225px,1fr))');
    assert.match(get('previewBody2').textContent,/110\.0/);
    get('previewGrid').querySelector('button').click();
    assert.equal(run('tab'),'Dashboard');
    assert.equal(run('layoutSelected'),2);
    assert.equal(run('panelDetail'),'properties');
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('history.length'),0);
});

test('global color theme is preserved independently of the browser preview style', () => {
    const {run}=setup();
    run("newConfiguration();delete data.style;data.theme='japanese_vfd'");
    assert.equal(run("previewTheme({}).theme"),'japanese_vfd');
    assert.equal(run("previewTheme({}).normal"),'#74f5c2');
    run("data.theme='amber';data.style='analog_1970s'");
    assert.equal(run("check(false).length"),0);
    assert.equal(run("previewTheme({}).theme"),'analog_1970s');
    assert.equal(run("previewTheme({}).normal"),'#ffb340');
    assert.equal(run("parse(emit(data)).theme"),'amber');
    assert.equal(run("parse(emit(data)).style"),'analog_1970s');
    run("delete data.style");
    assert.equal(run("previewTheme({}).theme"),'classic');
    run("data.theme='purple'");
    assert.match(run("check(false).join(',')"),/Unknown color theme/);
    run("data.theme='amber';data.style='purple'");
    assert.match(run("check(false).join(',')"),/Unknown gauge style/);
    run("data.theme='japanese_vfd';data.style='classic'");
    assert.match(run("check(false).join(',')"),/Legacy style/);
});

test('legacy panel colors are ignored; explicit migration is undoable and appearance selectors are independent',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run("data={theme:'japanese_vfd',sensors:[],panels:[{type:'info',foreground_color:'0x123456',background_color:'0x654321',timeout_warn_color:'0x0',low_warn_color:'0x1',high_warn_color:'0x2',low_warn:'2',high_warn:'8'}]};baseline=last=JSON.stringify(data);tab='General';render()");
    const before=run('JSON.stringify(data)');
    assert.equal(get('appearanceStyle').value,'japanese_vfd');
    assert.equal(get('appearanceTheme').value,'teal');
    assert.equal(run('previewTheme(data.panels[0]).normal'),'#74f5c2');
    assert.equal(run('previewTheme(data.panels[0]).background'),'#071310');
    assert.equal(run('JSON.stringify(data)'),before);
    get('migrateAppearance').click();
    assert.equal(run('data.style'),'japanese_vfd');assert.equal(run('data.theme'),'teal');
    assert.equal(run('PANEL_COLOR_KEYS.some(k=>Object.hasOwn(data.panels[0],k))'),false);
    assert.equal(run('data.panels[0].low_warn'),'2');assert.equal(run('data.panels[0].high_warn'),'8');
    get('undo').click();assert.equal(run('JSON.stringify(data)'),before);
    get('redo').click();assert.equal(run('data.theme'),'teal');
    get('appearanceTheme').value='amber';get('appearanceTheme').onchange();
    assert.equal(run('data.style'),'japanese_vfd');assert.equal(run('previewTheme({}).normal'),'#ffb340');
    get('appearanceStyle').value='analog_1970s';get('appearanceStyle').onchange();
    assert.equal(run('data.theme'),'amber');assert.equal(run('previewTheme({}).normal'),'#ffb340');
    run("newConfiguration()");
    assert.equal(run('data.theme'),'amber');assert.equal(run('data.style'),'classic');
});

test('style profiles resolve independently, inherit common defaults, and preview without editing YAML',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data=parse('style: japanese_vfd\\nstyles:\\n  classic:\\n    theme: amber\\n    background_blend: 0\\n    glow: 0\\n  japanese_vfd:\\n    theme: teal\\n    background_blend: 1\\n    glow: 0.15\\n  analog_1970s:\\n    theme: ivory\\n    background_blend: 0.25\\n    glow: 0\\nsensors: []\\npanels: []');baseline=last=JSON.stringify(data);tab='Preview';render()`);
    const original=run('JSON.stringify(data)');
    assert.equal(run('check(false).length'),0);
    assert.equal(run('JSON.stringify(parse(emit(data)))'),original);
    assert.equal(run('previewTheme({}).normal'),'#74f5c2');
    get('previewStyle').value='analog_1970s';get('previewStyle').onchange();
    assert.equal(run('previewTheme({}).normal'),'#e5dfc9');
    assert.equal(run('previewTheme({}).background'),'#020202');
    assert.equal(run('previewTheme({}).glow'),0);
    get('previewStyle').value='classic';get('previewStyle').onchange();
    assert.equal(run('previewTheme({}).normal'),'#ffb340');
    assert.equal(run('previewTheme({}).background'),'#000000');
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('history.length'),0);assert.equal(run('data.style'),'japanese_vfd');
    get('previewStyle').value='';get('previewStyle').onchange();
    assert.equal(run('previewTheme({}).theme'),'japanese_vfd');
    run("data={style:'japanese_vfd',theme:'red',background_blend:'0.4',glow:'0.2',styles:{analog_1970s:{theme:'ivory',glow:'0'}}}");
    assert.equal(run("appearanceSettings(data).profiles.classic.palette"),'red');
    assert.equal(run("appearanceSettings(data).profiles.analog_1970s.backgroundBlend"),0.4);
    assert.equal(run("appearanceSettings(data).profiles.analog_1970s.glow"),0);
    run('delete data.theme');
    assert.equal(run("appearanceSettings(data).profiles.classic.palette"),'amber');
    assert.equal(run("appearanceSettings(data).profiles.japanese_vfd.palette"),'teal');
    assert.equal(run("appearanceSettings(data).profiles.analog_1970s.palette"),'ivory');
    for(const invalid of [[],{unknown:{theme:'red'}},{classic:'red'},{classic:{style:'classic'}},
        {classic:{theme:'japanese_vfd'}},{classic:{theme:'purple'}},{classic:{glow:'NaN'}},
        {analog_1970s:{background_blend:'-0.1'}},{japanese_vfd:{glow:'1.1'}}]){
        run('data.styles='+JSON.stringify(invalid));
        assert.ok(run('appearanceSettings(data).error'));
    }
});
test('configure styles separately preserves a flat file, is undoable, and edits only the selected profile',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run("data={theme:'japanese_vfd',background_blend:'0.5',glow:'0.4',sensors:[],panels:[]};baseline=last=JSON.stringify(data);tab='General';render()");
    const old=run('JSON.stringify(data)');
    get('splitAppearance').click();
    assert.equal(run('data.style'),'japanese_vfd');
    assert.equal(run('Object.hasOwn(data,"theme")'),false);
    for(const name of ['classic','japanese_vfd','analog_1970s']){
        assert.equal(get('profileTheme-'+name).value,'teal');
        assert.equal(get('profileBlend-'+name).value,'0.5');
        assert.equal(get('profileGlow-'+name).value,'0.4');
    }
    get('undo').click();assert.equal(run('JSON.stringify(data)'),old);
    get('redo').click();assert.ok(get('profileTheme-classic'));
    get('profileTheme-classic').value='amber';get('profileTheme-classic').onchange();
    get('profileBlend-classic').value='0';get('profileBlend-classic').onchange();
    get('profileGlow-classic').value='0';get('profileGlow-classic').onchange();
    get('appearanceStyle').value='classic';get('appearanceStyle').onchange();
    assert.equal(run('previewTheme({}).normal'),'#ffb340');
    assert.equal(run('previewTheme({}).background'),'#000000');
    assert.equal(run('previewTheme({}).glow'),0);
    assert.equal(run('data.styles.japanese_vfd.theme'),'teal');
    assert.equal(run('data.styles.japanese_vfd.glow'),'0.4');
    assert.equal(run('check(false).length'),0);
});
test('background blend is optional, editable, validated and independent of glow', () => {
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run("data={theme:'japanese_vfd',glow:'0.4',sensors:[],panels:[]};original=emit(data);baseline=last=JSON.stringify(data);tab='General';render()");
    const initial=run("JSON.stringify(data)");
    assert.equal(get('backgroundBlend').value,'1');
    assert.equal(get('backgroundBlendReset').disabled,true);
    assert.equal(run("JSON.stringify(data)"),initial);
    assert.equal(run("previewTheme({}).background"),'#071310');
    get('backgroundBlend').value='0.5';get('backgroundBlend').onchange();
    assert.equal(run("parse(emit(data)).background_blend"),'0.5');
    assert.equal(run("previewTheme({}).background"),'#040a08');
    assert.equal(run("previewTheme({}).normal"),'#74f5c2');
    assert.equal(run("previewTheme({}).inactive"),'#245044');
    assert.equal(run("previewTheme({}).glow"),0.4);
    assert.equal(run("check(false).length"),0);
    get('backgroundBlend').value='0';get('backgroundBlend').onchange();
    assert.equal(run("previewTheme({}).background"),'#000000');
    get('backgroundBlendReset').click();
    assert.equal(run("JSON.stringify(data)"),initial);
    assert.equal(run("previewTheme({}).background"),'#071310');
    get('undo').click();
    assert.equal(run("data.background_blend"),'0');
    for(const bad of ['-0.1','1.1','NaN','Infinity','','hello','0x0',[],{},null,true]){
        run("data.background_blend="+JSON.stringify(bad));
        assert.match(run("check(false).join(',')"),/background_blend/);
    }
    run("data.theme='classic';data.background_blend='0.5'");
    assert.equal(run("previewTheme({background_color:'0x123456'}).background"),'#0c0904');
    run("data.theme='amber';data.style='analog_1970s';data.background_blend='0.5'");
    assert.equal(run("previewTheme({}).background"),'#0c0904');
    assert.equal(run("check(false).length"),0);
});

test('multi-register preview handles GPS fix gating and independent TPMS fields', () => {
    const {run}=setup();
    run(`data={theme:'japanese_vfd',sensors:[],panels:[]};
        var r=new Map(Object.entries({
            STATUS:{status:'Valid',value:4},SPEED:{status:'Valid',value:100},
            HEADING:{status:'Valid',value:270},ALT:{status:'Valid',value:100},
            SAT:{status:'Valid',value:7},P:{status:'Valid',value:2},
            T:{status:'Stale',value:25},B:{status:'Valid',value:3.1},L:{status:'Valid',value:1}
        }));
        var gps={type:'gps_driving',units:'mph',registers:{status:'STATUS',speed:'SPEED',
            heading_motion:'HEADING',altitude:'ALT',satellite_count:'SAT'}};
        var tpms={type:'tpms',pressure_units:'psi',temperature_units:'°F',registers:{
            front_left_pressure:'P',front_left_temperature:'T',front_left_battery_voltage:'B',front_left_leak:'L'}};
        var gp=el('div',null),tp=el('div',null);previewGpsView(gp,gps,r);
        previewTpmsView(tp,tpms,r,previewTheme(tpms));`);
    assert.match(run('gp.textContent'),/62mph.*Course 270°/);
    assert.match(run('gp.textContent'),/GPS-3D/);
    assert.match(run('gp.textContent'),/328 ft/);
    assert.match(run('tp.textContent'),/29 psi/);
    assert.match(run('tp.textContent'),/Stale/);
    assert.match(run('tp.textContent'),/3\.1 V \| LEAK/);
    assert.match(run('tp.textContent'),/Not configured/);
    run("r.get('STATUS').value=1;gp.replaceChildren();previewGpsView(gp,gps,r)");
    assert.equal(run("gp.querySelector('.preview-value').textContent"),'—');
    assert.match(run('gp.textContent'),/No GPS fix/);
    assert.doesNotMatch(run('gp.textContent'),/328 ft/);
    run("r.get('STATUS').value=3;r.get('SPEED').value=2;gp.replaceChildren();previewGpsView(gp,gps,r)");
    assert.match(run('gp.textContent'),/Stationary/);
    assert.doesNotMatch(run('gp.textContent'),/328 ft/);
});

test('refined dials keep readout and converted scale labels aligned with instrument geometry', () => {
    const {run}=setup();
    run(`data={theme:'japanese_vfd',glow:'0.4'};
        var q={type:'radial_temperature',units:'F',min_value:0,max_value:120,
            low_warn:10,high_warn:105,output_format:'%.0f',registers:{value:'TEMP'}};
        var readings=new Map([['TEMP',{status:'Valid',value:60,age:10}]]);
        var box=el('div',null);previewScalarView(box,q,readings,previewTheme(q));`);
    assert.equal(run("box.querySelector('.preview-instrument').querySelector('.preview-value').textContent"),'140');
    const labels=JSON.parse(run("JSON.stringify(box.querySelectorAll('.preview-dial-scale').map(e=>[e.textContent,e.style.left,e.style.top]))"));
    assert.deepEqual(labels.map(l=>l[0]),['32','86','140','194','248']);
    assert.ok(parseFloat(labels[0][1])<50&&parseFloat(labels[4][1])>50);
    assert.equal(labels[0][2],labels[4][2]);
    assert.ok(parseFloat(labels[2][2])<parseFloat(labels[0][2]));
    assert.equal(run("box.querySelector('canvas').width"),720);
    assert.equal(run("box.querySelector('canvas').drawCalls.filter(c=>c.name==='fillRect').length"),30);
    assert.equal(run("previewTheme(q).glow"),.4);
    run("data.theme='classic';box.replaceChildren();previewScalarView(box,q,readings,previewTheme(q))");
    assert.ok(run("box.querySelector('canvas').drawCalls.filter(c=>c.name==='arc').length")>=30);
    run("data.theme='analog_1970s';box.replaceChildren();previewScalarView(box,q,readings,previewTheme(q))");
    assert.ok(run("box.querySelector('canvas').drawCalls.some(c=>c.name==='rotate')"));
    assert.ok(parseFloat(run("box.querySelector('.preview-readout').style.top"))>70);
    run("readings.get('TEMP').status='Stale';box.replaceChildren();previewScalarView(box,q,readings,previewTheme(q))");
    assert.equal(run("box.querySelector('.preview-value').textContent"),'—');
    assert.equal(run("box.querySelector('canvas').drawCalls.some(c=>c.name==='rotate')"),false);
    run("q.type='vertical_linear_temperature';box.replaceChildren();previewScalarView(box,q,readings,previewTheme(q))");
    const vertical=JSON.parse(run("JSON.stringify(box.querySelectorAll('.preview-dial-scale').map(e=>[e.textContent,e.style.top]))"));
    assert.ok(parseFloat(vertical[0][1])>parseFloat(vertical[4][1]));
    assert.equal(vertical[4][0],'248');
    run("q.type='linear_temperature';box.replaceChildren();previewScalarView(box,q,readings,previewTheme(q))");
    const horizontal=JSON.parse(run("JSON.stringify(box.querySelectorAll('.preview-dial-scale').map(e=>[e.textContent,e.style.left]))"));
    assert.ok(parseFloat(horizontal[0][1])<parseFloat(horizontal[4][1]));
    assert.equal(horizontal[0][0],'32');
});

test('TPMS car and readings keep the correct wheel positions and independent leak state', () => {
    const {run}=setup();
    run(`data={theme:'analog_1970s'};
        var q={type:'tpms',pressure_units:'psi',temperature_units:'C',registers:{}};
        var readings=new Map();
        PREVIEW_TIRES.forEach(([key],i)=>{
            for(const [role,value] of [['pressure',i+1],['temperature',20+i],['battery_voltage',3],['leak',i===1?1:0]]){
                const reg=key+'_'+role;q.registers[reg]=reg;readings.set(reg,{status:'Valid',value});
            }
        });
        var box=el('div',null);previewTpmsView(box,q,readings,previewTheme(q));`);
    const tiles=JSON.parse(run("JSON.stringify(box.querySelectorAll('.preview-tire').map(e=>[e.style.gridArea,e.dataset.state,e.textContent]))"));
    assert.deepEqual(tiles.map(t=>t.slice(0,2)),[['1/1','valid'],['1/3','leak'],['2/1','valid'],['2/3','valid']]);
    assert.match(tiles[0][2],/^15 psi/);
    assert.match(tiles[1][2],/^29 psi.*LEAK/);
    assert.match(tiles[2][2],/^44 psi/);
    assert.match(tiles[3][2],/^58 psi/);
    assert.ok(run("box.querySelector('.preview-car').drawCalls.some(c=>c.name==='bezierCurveTo')"));
    run("readings.get('front_right_leak').status='Stale';readings.get('rear_left_pressure').status='Stale';box.replaceChildren();previewTpmsView(box,q,readings,previewTheme(q))");
    assert.equal(run("box.querySelectorAll('.preview-tire')[1].dataset.state"),'valid');
    assert.equal(run("box.querySelectorAll('.preview-tire')[2].dataset.state"),'unavailable');
    assert.match(run("box.querySelectorAll('.preview-tire')[2].textContent"),/— psiStale/);
    assert.doesNotMatch(run("box.querySelectorAll('.preview-tire')[1].textContent"),/LEAK/);
});

test('dashboard preview cycles each cell independently, skips layer gaps and preserves the live session', async () => {
    const {run,document}=setup(), get=id=>document.getElementById(id);
    run(`data={theme:'japanese_vfd',sensors:[{register:'T',can_id:'123',can_data_offset:0,can_data_width:1}],
        panels:[
            {type:'text',label:'Right high',row_index:0,column_index:2,layer_index:4,units:'C',registers:{value:'T'}},
            {type:'text',label:'Left high',row_index:0,column_index:0,column_span:2,layer_index:5,units:'F',registers:{value:'T'}},
            {type:'radial_temperature',label:'Left low',column_span:2,layer_index:0,min_value:0,max_value:120,units:'C',registers:{value:'T'}},
            {type:'text',label:'Right low',column_index:2,layer_index:2,units:'F',registers:{value:'T'}},
            {type:'text',label:'Solo',row_index:1,column_index:2,layer_index:3,units:'C',registers:{value:'T'}},
            {type:'text',label:'Left mid',column_span:2,layer_index:2,units:'C',registers:{value:'T'}}
        ]};baseline=last=JSON.stringify(data);tab='Preview';remoteConnected=true;
        live.token='existing';live.snapshot={interface:'can0',frames:[{id:0x123,bytes:[20],age_ms:10,count:1,hz:10}]};
        live.message='Receiving on can0';render();`);
    const orig=run('JSON.stringify(data)');
    const active=()=>JSON.parse(run("JSON.stringify(previewPanels().visible.map(v=>v.i))"));
    assert.equal(get('previewMode').value,'dashboard');
    assert.equal(get('previewLayer'),null);
    assert.deepEqual(active(),[2,3,4]);
    assert.equal(get('previewGrid').children[0].style.gridArea,'1/1/span 1/span 2');
    assert.match(get('previewBody3').textContent,/68\.0/);
    get('previewBody2').click();
    assert.deepEqual(active(),[5,3,4]);
    get('previewCycle-0-0').click();
    assert.deepEqual(active(),[1,3,4]);
    assert.equal(get('previewCycle-0-0').focused,true);
    get('previewCycle-0-2').click();
    assert.deepEqual(active(),[1,0,4]);
    get('previewCycle-0-0').click();
    assert.deepEqual(active(),[2,0,4]);
    assert.equal(run('live.token'),'existing');
    run("live.snapshot.frames[0].bytes=[25];liveDisplay()");
    assert.deepEqual(active(),[2,0,4]);
    assert.match(get('previewBody0').textContent,/25\.0/);
    // Single-layer inspection neither changes nor resets dashboard choices.
    get('previewMode').value='layer';get('previewMode').onchange();
    get('previewLayer').value=4;get('previewLayer').onchange();
    assert.deepEqual(active(),[0]);
    get('previewMode').value='dashboard';get('previewMode').onchange();
    assert.deepEqual(active(),[2,0,4]);
    const right=get('previewGrid').children[1];
    right.querySelectorAll('button').find(b=>b.textContent==='Edit panel').click();
    assert.equal(run('tab'),'Dashboard');
    assert.equal(run('layoutSelected'),0);
    assert.equal(run('layoutLayer'),4);
    get('edit').querySelectorAll('button').find(b=>b.textContent==='← Back').click();
    assert.equal(run('tab'),'Preview');
    assert.deepEqual(active(),[2,0,4]);
    get('previewReset').click();
    assert.deepEqual(active(),[2,3,4]);
    assert.equal(run('JSON.stringify(data)'),orig);
    assert.equal(run('history.length'),0);
    assert.equal(run('dirty'),false);
    assert.equal(run('live.token'),'existing');
    // Loading a different configuration resets preview choices, not capture.
    get('previewCycle-0-0').click();
    const yaml='sensors:\n- register: T\n  can_id: 123\n  can_data_offset: 0\n  can_data_width: 1\npanels:\n- type: text\n  registers:\n    value: T\n';
    get('file').files=[{name:'new.yaml',text:async()=>yaml}];await get('file').onchange();
    assert.equal(run('previewSelectedLayers.size'),0);
    assert.equal(run('previewMode'),'dashboard');
    assert.equal(run('live.token'),'existing');
});

test('dashboard rotation rejects inconsistent spans, duplicate layers and cross-layer overlaps', () => {
    const {run}=setup();
    run(`data={sensors:[],panels:[
        {row_index:0,column_index:0,column_span:2,layer_index:5},
        {row_index:0,column_index:0,column_span:2,layer_index:1},
        {row_index:0,column_index:0,column_span:1,layer_index:2},
        {row_index:0,column_index:0,column_span:2,layer_index:1},
        {row_index:0,column_index:1,layer_index:3},
        {row_index:0,column_index:2,layer_index:7},
        {row_index:'bad',column_index:0,layer_index:0}
    ]};`);
    const result=JSON.parse(run("JSON.stringify(previewPanels())"));
    assert.deepEqual(result.visible.map(v=>v.i),[1,5]);
    assert.deepEqual(result.visible[0].group.map(v=>v.i),[1,0]);
    assert.deepEqual(result.rejected.slice().sort((a,b)=>a-b),[2,3,4,6]);
    run("previewSelectedLayers.set('0-0',5);data.panels.splice(0,1)");
    assert.equal(run("previewPanels().visible[0].q.layer_index"),1);
    assert.equal(run("previewSelectedLayers.get('0-0')"),1);
});

test('standalone text scales to available width and GPS tape is gated by fix and speed', () => {
    const {run}=setup();
    run(`data={theme:'japanese_vfd'};
        var q={type:'text',units:'C',output_format:'%.0f',registers:{value:'TEMP'}};
        var r=new Map([['TEMP',{status:'Valid',value:19}]]);
        var box=el('div',null);previewScalarView(box,q,r,previewTheme(q));`);
    assert.equal(run("box.querySelector('.preview-large-readout').querySelector('.preview-value').textContent"),'19');
    assert.equal(run("box.querySelector('.preview-value').style['--large-value-size']"),'42cqw');
    run("r.get('TEMP').value=1234567;box.replaceChildren();previewScalarView(box,q,r,previewTheme(q))");
    assert.ok(parseFloat(run("box.querySelector('.preview-value').style['--large-value-size']"))<25);
    run(`var gps={type:'gps_driving',units:'kph',registers:{status:'FIX',speed:'SPEED',heading_motion:'COURSE'}};
        r.set('FIX',{status:'Valid',value:4});r.set('SPEED',{status:'Valid',value:25});r.set('COURSE',{status:'Valid',value:360});
        var gp=el('div',null);previewGpsView(gp,gps,r);`);
    assert.equal(run("gp.querySelector('.preview-speed-readout').querySelector('.preview-value').textContent"),'25');
    assert.match(run("gp.querySelector('.preview-heading').textContent"),/Course 000°/);
    assert.ok(run("gp.querySelectorAll('.preview-heading-cardinal').some(e=>e.textContent==='N')"));
    run("r.get('SPEED').value=2;gp.replaceChildren();previewGpsView(gp,gps,r)");
    assert.match(run("gp.querySelector('.preview-heading').textContent"),/Stationary/);
    assert.equal(run("gp.querySelectorAll('.preview-heading-cardinal').length"),0);
    assert.ok(run("gp.querySelector('.preview-heading-tape')!==null"));
    run("r.get('FIX').status='Stale';gp.replaceChildren();previewGpsView(gp,gps,r)");
    assert.equal(run("gp.querySelector('.preview-value').textContent"),'—');
    assert.equal(run("gp.querySelector('.preview-heading-tape')"),null);
});

test('DSEG web font is same-origin and restricted to digital glyphs', () => {
    const css=html.split('</style>')[0];
    assert.match(css,/@font-face\{font-family:"Candinista DSEG7";src:url\("\/assets\/dseg7-classic"\)/);
    assert.match(css,/local\("DSEG7Classic-Regular"\)/);
    assert.match(css,/unicode-range:U\+002B,U\+002D-002E,U\+0030-0039,U\+003A/);
    assert.match(css,/\.preview-value\{[^}]*"Candinista DSEG7",monospace/);
    assert.match(css,/\.preview-panel\[data-theme=analog_1970s\] \.preview-value[^}]*font-family:monospace/);
    const {run}=setup();
    run(`data={theme:'japanese_vfd'};
        var gps={type:'gps',registers:{status:'FIX',speed:'SPEED'}};
        var values=new Map([['FIX',{status:'Valid',value:4}],['SPEED',{status:'Valid',value:25}]]);
        var parent=el('div',null);previewGpsView(parent,gps,values);`);
    assert.ok(run("parent.querySelectorAll('.preview-gps-numeric').some(e=>e.textContent==='25.0 km/h')"));
    assert.ok(run("parent.querySelectorAll('.preview-gps-numeric').every(e=>e.textContent!=='GPS-3D')"));
});

test('TPMS compact layout retains independent invalid readings, accessible wheel names and detailed values', () => {
    const {run}=setup();
    run(`data={theme:'japanese_vfd'};
        var q={type:'tpms',pressure_units:'psi',temperature_units:'F',registers:{
            front_left_pressure:'P',front_left_temperature:'T',front_left_battery_voltage:'B',front_left_leak:'L'}};
        var r=new Map([['P',{status:'Valid',value:1.5}],['T',{status:'Valid',value:23}],
            ['B',{status:'Invalid',detail:'INVALID raw sample'}],['L',{status:'Valid',value:0}]]);
        var box=el('div',null);previewTpmsView(box,q,r,previewTheme(q));
        var tire=()=>box.querySelectorAll('.preview-tire')[0];`);
    assert.equal(run("tire()['aria-label']"),'Front left');
    assert.equal(run("tire().querySelector('strong')"),null);
    assert.equal(run("tire().querySelector('.pressure').querySelector('.tire-number').textContent"),'22');
    assert.equal(run("tire().querySelector('.pressure').querySelector('.tire-unit').textContent"),' psi');
    assert.match(run("tire().querySelector('.pressure').title"),/21\.76 psi/);
    assert.equal(run("tire().querySelector('.temperature').querySelector('.tire-number').textContent"),'73');
    assert.equal(run("tire().querySelector('.tire-footer').textContent"),'— V · Invalid | Normal');
    assert.equal(run("tire().dataset.state"),'valid');
    run("r.get('P').status='Stale';box.replaceChildren();previewTpmsView(box,q,r,previewTheme(q))");
    assert.equal(run("tire().querySelector('.pressure').querySelector('.tire-number').textContent"),'—');
    assert.match(run("tire().textContent"),/Stale/);
    assert.equal(run("tire().dataset.state"),'unavailable');
    run("r.get('L').value=1;box.replaceChildren();previewTpmsView(box,q,r,previewTheme(q))");
    assert.equal(run("tire().dataset.state"),'leak');
    assert.match(run("tire().querySelector('.tire-footer').textContent"),/LEAK/);
    // Narrow/empty data must not invent a value or a Normal leak status.
    assert.match(run("box.querySelectorAll('.preview-tire')[1].textContent"),/— psi.*— °F.*— V.*Not configured/);
});

test('discovery classifies by configuration, shows exact byte and bit activity, and preserves controls', () => {
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data={sensors:[{register:'KNOWN',name:'Water',can_id:'123'}],panels:[]};
        live.token='active';live.snapshot={interface:'can0',frames:[
          {id:0x123,extended:false,bytes:[10],count:5,hz:10,age_ms:5,byte_stats:[[5,10,10,0,0]]},
          {id:0x456,extended:false,bytes:[254,255],count:9,hz:20,age_ms:1,byte_stats:[[9,127,255,4,129],[9,254,255,1,1],[2,0,5,1,5]]}
        ]};tab='Discovery';render();`);
    assert.match(get('discoverySummary').textContent,/2 frame IDs.*1 unconfigured/);
    get('discoveryScope').value='Unconfigured';get('discoveryScope').onchange();
    assert.equal(get('discoveryFrames').children.length,1);
    get('discoveryFrames').children[0].querySelector('button').click();
    assert.match(get('discoveryHeading').textContent,/0x456/);
    const rows=get('discoveryBytes').children;
    assert.equal(rows.length,3);
    assert.equal(rows[0].children[1].textContent,'0xFE / 254');
    assert.equal(rows[0].children[2].textContent,'127');
    assert.equal(rows[0].children[5].textContent,'4');
    assert.equal(rows[0].children[6].textContent,'0x81');
    assert.equal(rows[0].querySelectorAll('.varied').length,2);
    assert.equal(rows[2].children[1].textContent,'—'); // absent from latest DLC
    assert.equal(rows[2].children[7].querySelectorAll('.varied').length,2);
    assert.equal(get('discoveryDecimal').textContent,'254');
    let width=get('discovery-can_data_width');width.value='2';width.onchange();
    let signed=get('discovery-signed');signed.value='true';signed.onchange();
    assert.equal(get('discoveryDecimal').textContent,'-257');
    let endian=get('discovery-little_endian');endian.value='true';endian.onchange();
    assert.equal(get('discoveryDecimal').textContent,'-2');
    assert.equal(get('discoveryHex').textContent,'0xFFFE');
    let name=get('discovery-name');name.value='Unidentified signal';name.oninput();
    run("live.snapshot.frames[1].bytes=[253,255];liveDisplay()");
    assert.equal(get('discoveryDecimal').textContent,'-3');
    assert.equal(get('discovery-name'),name);
    assert.equal(name.value,'Unidentified signal');
    assert.equal(get('discovery-can_data_width'),width);
    assert.equal(width.value,'2');
    run("live.paused=true;liveDisplay()");
    assert.match(get('discoveryCandidateNote').textContent,/Paused snapshot/);
    run("live.paused=false;live.token=null;liveDisplay()");
    assert.match(get('discoveryCandidateNote').textContent,/Last retained snapshot/);
    run("live.token='active';live.snapshot.frames[1].age_ms=9000;liveDisplay()");
    assert.match(get('discoveryCandidateNote').textContent,/Stale snapshot/);
    run("live.snapshot.frames[1].bytes=[253];liveDisplay()");
    assert.equal(get('discoveryDecimal').textContent,'—');
    assert.ok(get('discoveryCreate').disabled);
    assert.match(get('discoveryCandidateNote').textContent,/shorter/);
    run("delete live.snapshot.frames[1].byte_stats;liveDisplay()");
    assert.match(get('discoveryActivityNote').textContent,/Restart the updated remote server/);
});

test('discovery creates one undoable sensor with native field semantics, never writes remotely', () => {
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data={sensors:[{register:'EXISTING',name:'First',can_id:'123',can_data_offset:'0',can_data_width:'1'}],panels:[]};
        baseline=last=JSON.stringify(data);
        live.token='active';live.snapshot={frames:[
          {id:0xb003,extended:true,bytes:[0,254,255],count:12,hz:5,age_ms:3,byte_stats:[]}
        ]};tab='Discovery';render();discoverySelect(live.snapshot.frames[0]);`);
    function change(key,value){
        let x=get('discovery-'+key);x.value=value;(x.onchange||x.oninput)();
    }
    change('can_data_offset','1');change('can_data_width','2');
    change('signed','true');change('little_endian','true');
    change('register','EXISTING');
    assert.ok(get('discoveryCreate').disabled);
    change('register','bad-name');
    assert.ok(get('discoveryCreate').disabled);
    change('register','NEW_SIGNAL');change('name','');
    assert.ok(get('discoveryCreate').disabled);
    change('name','New signal');
    assert.equal(get('discoveryCreate').disabled,false);
    assert.equal(get('discoveryDecimal').textContent,'-2');
    get('discoveryCreate').click();
    assert.equal(run('tab'),'Sensors');
    assert.equal(run('idx'),1);
    assert.equal(run('history.length'),1);
    assert.equal(run('dirty'),true);
    assert.equal(run('live.token'),'active');
    const sensor=JSON.parse(run('JSON.stringify(data.sensors[1])'));
    assert.deepEqual(sensor,{name:'New signal',can_id:'0x0000B003',can_data_offset:'1',
        can_data_width:'2',register:'NEW_SIGNAL',scale:'1',offset:'0',signed:'true',
        little_endian:'true',mask:'0',multiplexed:'false',multiplexer_offset:'0',
        multiplexer_value:'0',timeout:'0'});
    assert.equal(run('check().length'),0);
    run("go('Discovery');discoverySelect(live.snapshot.frames[0])");
    assert.equal(get('discovery-register').value,'CAN_B003');
    get('undo').click();
    assert.equal(run('data.sensors.length'),1);
    assert.equal(run('dirty'),false);
    assert.equal(run('history.length'),0);
    assert.equal(run('live.token'),'active');
});

test('discovery can inspect without YAML and blocks ambiguous numeric CAN IDs', () => {
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`live.snapshot={frames:[
      {id:0x123,extended:false,bytes:[1],count:1,hz:3,age_ms:7,byte_stats:[[1,1,1,0,0]]},
      {id:0x123,extended:true,bytes:[2],count:1,hz:5,age_ms:7,byte_stats:[[1,2,2,0,0]]}
    ]};tab='Discovery';render();discoverySelect(live.snapshot.frames[1]);`);
    assert.ok(get('discoveryScope').disabled);
    assert.equal(get('discoveryDecimal').textContent,'2');
    assert.ok(get('discoveryCreate').disabled);
    assert.match(get('discoveryCreateNote').textContent,/Load a configuration/);
    run("data={sensors:[],panels:[]};baseline=last=JSON.stringify(data);render()");
    assert.equal(get('discoveryScope').disabled,false);
    assert.ok(get('discoveryCreate').disabled);
    assert.match(get('discoveryCreateNote').textContent,/Both standard and extended/);
    run("discoveryCreate()");
    assert.equal(run('data.sensors.length'),0);
    get('discoveryFrames').children[0].querySelector('button').click();
    assert.equal(get('discoveryDecimal').textContent,'1');
    assert.ok(get('discoveryCreate').disabled);
    run("discoverySelect(null);live.snapshot=null;liveDisplay()");
    assert.equal(get('discoveryDecimal'),null);
    assert.match(get('discoveryInspector').textContent,/Select a CAN ID/);
});

test('candump parser preserves timestamps, interfaces, formats and classic CAN payload boundaries', () => {
    const {run,context}=setup();
    context.dumpText=[
        '(1700000000.000000) can0 123#0102',
        '(1700000000.100000) can0 00000123#03',
        '(1700000000.100000) can1 123 [2] AB CD',
        'can1 B003 [0]',
        'can0 123#R',
        'can0 123##100',
        'can0 123 [2] 01',
        'can0 20000000#00',
        'can0 123#000000000000000000',
        ''
    ].join('\n');
    const result=JSON.parse(run('JSON.stringify(parseDump(dumpText))'));
    assert.equal(result.skipped,5);
    assert.deepEqual(result.frames,[
        {id:0x123,extended:false,interface:'can0',bytes:[1,2],time:1700000000},
        {id:0x123,extended:true,interface:'can0',bytes:[3],time:1700000000.1},
        {id:0x123,extended:false,interface:'can1',bytes:[171,205],time:1700000000.1},
        {id:0xb003,extended:true,interface:'can1',bytes:[],time:null}
    ]);
    assert.equal(run('playbackOffset(1700000000.1,1700000000)'),100);
});

test('recorded playback shares preview and inspector, exact counts, mux and seek reconstruction', () => {
    const {run,context,document}=setup();
    const get=id=>document.getElementById(id);
    let wall=1000,requests=0;
    context.performance={now:()=>wall};
    context.rejectRequest=()=>{requests++;throw Error('Playback must not contact the remote monitor')};
    context.dumpText=[
        '(1000.0) can0 123#010A',
        '(1000.1) can0 123#0214',
        '(1000.2) can0 123#011E',
        '(1000.2) can1 123#0163',
        '(1000.5) can0 456#00',
        '(1001.0) can0 123#0228',
        '(1004.0) can0 456#01',
        '(1005.0) can0 123#0132'
    ].join('\n');
    run(`data={theme:'japanese_vfd',sensors:[
      {register:'ONE',name:'Mux one',can_id:'123',can_data_offset:'1',can_data_width:'1',
       multiplexed:'true',multiplexer_offset:'0',multiplexer_value:'1'},
      {register:'TWO',name:'Mux two',can_id:'123',can_data_offset:'1',can_data_width:'1',
       multiplexed:'true',multiplexer_offset:'0',multiplexer_value:'2'}],
      panels:[{type:'text',label:'Recorded',row_index:'0',column_index:'0',layer_index:'0',
       units:'none',output_format:'%.0f',registers:{value:'ONE'}}]};
      baseline=last=JSON.stringify(data);remoteConnected=true;liveRequest=rejectRequest;
      tab='Playback';loadDump('test.log','test.log','local',dumpText);`);
    const original=run('JSON.stringify(data)');
    assert.match(get('playbackSetupNote').textContent,/7 frames.*00:00:05.0.*recorded timestamps/);
    get('playbackStart').click();
    assert.equal(run('playback.active'),true);
    assert.equal(run('playback.playing'),true);
    assert.equal(run('playback.cursor'),1);
    assert.match(get('playbackStatus').textContent,/Playing.*can0/);
    assert.equal(run('live.token'),null);
    wall=1250;run('playbackTick()');
    assert.equal(run('playback.time'),250);
    assert.equal(run('playback.cursor'),3);
    assert.equal(run('live.snapshot.frames[0].count'),3);
    assert.equal(run('live.snapshot.frames[0].hz'),8);
    assert.deepEqual(JSON.parse(run('JSON.stringify(live.snapshot.frames[0].byte_stats[0])')),[3,1,2,2,3]);
    run("go('Preview')");
    assert.match(get('previewState').textContent,/Recorded CAN.*Playing/);
    assert.equal(get('previewGrid').querySelector('.preview-value').textContent,'30');
    assert.equal(get('liveStart'),null);
    run("go('Sensors',0)");
    assert.equal(get('liveInspector-raw').textContent,'30');
    assert.equal(get('liveStats-count').textContent,'2');
    assert.equal(get('liveInspectorState').textContent,'Recorded · Valid');
    assert.equal(get('liveInspector-age').textContent,'50 ms');
    // Pause freezes recorded time even as wall time advances.
    get('playbackToggle').click();wall=2000;run('playbackTick()');
    assert.equal(run('playback.time'),250);
    let speed=get('playbackSpeed');speed.value='2';speed.onchange();
    get('playbackToggle').click();
    wall=2375;run('playbackTick()');
    assert.equal(run('playback.time'),1000);
    assert.equal(get('liveInspector-raw').textContent,'30');
    assert.equal(run('live.snapshot.mux.find(m=>m.value===2).count'),2);
    // Seek forward into a gap: age is measured in recorded time.
    const seek=get('playbackSeek');seek.value='4000';seek.oninput();seek.onchange();
    assert.equal(run('playback.playing'),false);
    assert.equal(get('liveInspectorState').textContent,'Recorded · Stale');
    assert.equal(get('liveStats-hz').textContent,'—');
    // Seek backwards: future samples/counts must not leak into the snapshot.
    seek.value='100';seek.onchange();
    assert.equal(get('liveInspector-raw').textContent,'10');
    assert.equal(get('liveStats-count').textContent,'1');
    assert.equal(run('playback.cursor'),2);
    assert.equal(run('live.snapshot.frames.length'),1);
    assert.equal(run('live.snapshot.frames[0].count'),2);
    assert.equal(run('live.snapshot.mux.find(m=>m.value===2).bytes[1]'),20);
    get('playbackStep').click();
    assert.equal(run('playback.time'),200);
    assert.equal(run('playback.playing'),false);
    assert.equal(get('liveInspector-raw').textContent,'30');
    assert.equal(get('liveStats-count').textContent,'2');
    seek.value='100';seek.onchange();
    // Changing mux selection while paused reconstructs matching recorded frames
    // without requiring a new capture.
    run("data.sensors[0].multiplexer_value='2';changed();render()");
    assert.equal(get('liveInspector-raw').textContent,'20');
    run("$('undo').click()");
    assert.equal(get('liveInspector-raw').textContent,'10');
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('dirty'),false);
    assert.equal(run('history.length'),0);
    run("tab='Discovery';render();discoverySelect(live.snapshot.frames[0])");
    assert.match(get('discoveryCandidateNote').textContent,/Recorded snapshot/);
    assert.match(get('discoverySummary').textContent,/Recorded playback/);
    run("tab='General';render()");
    assert.equal(get('liveIndicator').hidden,false);
    assert.match(get('liveIndicatorStatus').textContent,/Playback/);
    get('liveIndicatorStop').click();
    assert.equal(run('playback.active'),false);
    assert.equal(run('live.snapshot'),null);
    assert.equal(requests,0);
});

test('fixed timing fallback, single interface isolation, replay and live source interlock', async () => {
    const {run,context,document}=setup();
    const get=id=>document.getElementById(id);
    let wall=0;context.performance={now:()=>wall};
    context.dumpText=[
        '(2) can0 123#01',
        '(1) can0 123#02',
        'can0 123#03',
        '(8) can1 00000123#04',
        '(8) can1 123#05'
    ].join('\n');
    run("tab='Playback';loadDump('mixed.log','mixed.log','local',dumpText)");
    assert.equal(run('playback.timing'),'fixed');
    assert.equal(get('playbackTiming').disabled,true);
    assert.match(get('playbackSetupNote').textContent,/fixed timing required/);
    get('playbackFPS').value='10';get('playbackFPS').onchange();
    assert.match(get('playbackSetupNote').textContent,/00:00:00.2/);
    run("live.token='running';liveControls()");
    assert.equal(get('playbackStart').disabled,true);
    run('playbackStart()');
    assert.equal(run('playback.active'),false);
    run("live.token=null;remoteConnected=true;liveControls()");
    get('playbackStart').click();assert.equal(run('playback.cursor'),1);
    await run('liveStart()'); // must return before any HTTP request
    assert.equal(run('live.starting'),false);
    wall=100;run('playbackTick()');
    assert.equal(run('playback.cursor'),2);
    wall=250;run('playbackTick()');
    assert.equal(run('playback.time'),200);
    assert.equal(run('playback.ended'),true);
    assert.equal(get('playbackToggle').textContent,'Replay');
    get('playbackToggle').click();
    assert.equal(run('playback.cursor'),1);
    assert.equal(run('playback.playing'),true);
    get('playbackExit').click();
    assert.equal(run('live.snapshot'),null);
    // Choose the other interface: simultaneous frames are both present at t=0,
    // standard and extended formats are tracked independently.
    get('playbackInterface').value='can1';get('playbackInterface').onchange();
    assert.equal(run('playback.timing'),'recorded');
    get('playbackStart').click();
    assert.equal(run('playback.ended'),true);
    assert.equal(run('playback.cursor'),2);
    assert.equal(run('live.snapshot.frames.length'),2);
    assert.equal(run('live.snapshot.frames.find(f=>f.extended).bytes[0]'),4);
    assert.equal(run('live.snapshot.frames.find(f=>!f.extended).bytes[0]'),5);
    // Loading another file while playback is selected exits the old source.
    run("loadDump('new.log','new.log','local','can2 777#FF')");
    assert.equal(run('playback.active'),false);
    assert.equal(run('live.snapshot'),null);
    assert.equal(run('playback.iface'),'can2');
    assert.equal(run('playback.timing'),'fixed');
    // Loading a dump while a live source is active does not stop it.
    run("live.token='live';live.snapshot={frames:[]};loadDump('newer.log','newer.log','local','can2 777#00')");
    assert.equal(run('live.token'),'live');
    assert.equal(run('live.snapshot.frames.length'),0);
});

test('remote picker navigates directories and scopes configuration and dump operations to selected paths', async () => {
    const home='/home/joe',project=home+'/candinista',setups=home+'/track setups',dumps=home+'/recordings';
    const defaultPath=project+'/config.yaml',alt=setups+'/summer #1.yml',dump=dumps+'/test can.dump';
    const yaml='sensors:\n- name: Temperature\n  register: TEMP\n  can_id: 123\n  can_data_offset: 0\n  can_data_width: 1\n  scale: 1\n';
    const files=new Map([[defaultPath,yaml],[alt,yaml]]);
    const dir=path=>({name:path.split('/').pop(),path,type:'directory'});
    const file=(path,size=200)=>({name:path.split('/').pop(),path,type:'file',size});
    const requests=[];
    let pending=null;
    const {run,document}=setup({location:{protocol:'http:',hostname:'localhost'},fetch:async(url,options)=>{
        const u=new URL(url,'http://localhost:8080'),p=u.searchParams.get('path'),kind=u.searchParams.get('kind');
        const body=options?.body?JSON.parse(options.body):null;
        requests.push({url,path:p,body,method:options?.method});
        let j,status=200;
        if(u.pathname==='/api/recordings')j={files:[]};
        else if(u.pathname==='/api/files'){
            const path=p||(kind==='config'?project:home);
            if(path===home+'/slow')return new Promise(resolve=>{pending=()=>resolve({ok:true,json:async()=>({path,roots:[home],entries:[],parent:home})})});
            const directories={
              [project]:[file(defaultPath)],[home]:[dir(project),dir(setups),dir(dumps)],
              [setups]:[file(alt),file(setups+'/another.yaml')],[dumps]:[file(dump)]
            };
            if(!directories[path]){status=403;j={error:'Directory unavailable'};}
            else j={path,parent:path===home?null:home,roots:[home,project],entries:directories[path],default_config:defaultPath};
        }else if(u.pathname==='/api/files/dump'){
            assert.equal(p,dump);return {ok:true,text:async()=>'(1) can0 123#0A\n'};
        }else if(u.pathname==='/api/config'&&options.method==='GET'){
            assert.ok(files.has(p));j={yaml:files.get(p),path:p,revision:'same'};
        }else if(u.pathname==='/api/config/preview'){
            assert.equal(body.path,alt);j={changed:true,diff:'- scale: 1\n+ scale: 2',path:alt};
        }else if(u.pathname==='/api/config'&&options.method==='PUT'){
            assert.equal(body.path,alt);files.set(body.path,body.yaml);
            j={changed:true,path:alt,revision:'saved',backup:'summer.bak'};
        }else if(u.pathname==='/api/config/validate'){
            assert.equal(body.path,alt);j={valid:true};
        }else if(u.pathname==='/api/config/backups'){
            assert.equal(p,alt);j={path:alt,backups:[],truncated:false};
        }else throw Error('Unexpected request '+url);
        return {ok:status===200,status,json:async()=>j};
    }});
    const get=id=>document.getElementById(id);
    await run('remoteLoad.click()');
    assert.equal(get('remotePickerDirectory').value,project);
    await get('remotePickerUp').click();
    assert.equal(get('remotePickerDirectory').value,home);
    await get('remotePickerList').querySelectorAll('button').find(b=>b.textContent==='▸ track setups').click();
    assert.equal(get('remotePickerDirectory').value,setups);
    get('remotePickerFilter').value='#1';get('remotePickerFilter').oninput();
    assert.equal(get('remotePickerList').querySelectorAll('button').length,1);
    get('remotePickerList').querySelector('button').click();
    assert.equal(get('remotePickerFile').value,alt);
    await get('remotePickerOpen').click();
    assert.equal(run('configPath'),alt);assert.equal(get('remoteFilePicker').open,false);
    assert.equal(run('remoteRevision'),'same');
    run("data.sensors[0].scale='2';changed()");
    await run('remoteSave.click()');
    assert.equal(get('deploymentReview').open,true);
    assert.match(get('deploymentReview').querySelector('.deployment-path').textContent,/summer #1.yml/);
    assert.match(get('deploymentReview').querySelector('.comparison-table').textContent,/scale.*Changed.*1.*2/s);
    await get('deploymentApply').click();
    assert.equal(files.get(defaultPath),yaml);assert.match(files.get(alt),/scale: 2/);
    await run('remoteValidate.click()');await run('remoteHistory()');
    assert.equal(get('backupHistory').open,true);
    get('backupHistory').querySelectorAll('button').find(b=>b.textContent==='Close').click();
    await run('remoteDump()');
    get('remotePickerDirectory').value=dumps;await get('remotePickerGo').click();
    get('remotePickerList').querySelector('button').click();await get('remotePickerOpen').click();
    assert.equal(get('dumpPath').textContent,'Candump: '+dump+' (remote)');
    assert.equal(run('playbackSource().frames.length'),1);
    assert.equal(run('configPath'),alt);
    // A canceled directory request cannot repaint a newly opened picker.
    await run('remoteDump()');
    get('remotePickerDirectory').value=home+'/slow';
    const slow=get('remotePickerGo').click();
    assert.equal(typeof pending,'function');
    get('remoteFilePicker').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    await run('remoteLoad.click()');
    assert.equal(get('remotePickerDirectory').value,setups);
    pending();await slow;
    assert.equal(get('remotePickerDirectory').value,setups);
    // Invalid path errors preserve the previous listing and working editor.
    get('remotePickerDirectory').value='/etc';await get('remotePickerGo').click();
    assert.match(get('remotePickerStatus').textContent,/Directory unavailable/);
    assert.equal(run('configPath'),alt);
    assert.ok(requests.filter(r=>r.path===alt).length>=2);
});

test('structured comparison matches stable identities, preserves ordered calibration arrays and detects duplicate IDs', () => {
    const {run}=setup();
    run(`var ref={theme:'classic',sensors:[
        {register:'A',can_id:'123',scale:'1',x_values:['0','10']},
        {register:'OLD',can_id:'124'}],
        panels:[{row_index:'0',column_index:'1',layer_index:'0',label:'Water',units:'C'}],
        logging:{default_interval_ms:'100',frames:[{can_id:'0x600',interval_ms:'20'}]}};
      var work={theme:'japanese_vfd',sensors:[
        {register:'NEW',can_id:'125'},{x_values:['10','0'],scale:'2',register:'A',can_id:'123'}],
        panels:[{row_index:'0',column_index:'1',layer_index:'0',label:'Water',units:'F'}],
        logging:{frames:[{can_id:'600',interval_ms:'50'}],default_interval_ms:'100'}};
      var result=configurationComparison(ref,work);`);
    const rows=JSON.parse(run('JSON.stringify(result.rows)'));
    assert.equal(rows.length,8);
    assert.ok(rows.some(r=>r.section==='Sensors'&&r.object==='A'&&r.field==='scale'&&r.status==='Changed'));
    assert.ok(rows.some(r=>r.object==='A'&&r.field==='x_values'&&r.before[0]==='0'&&r.after[0]==='10'));
    assert.ok(rows.some(r=>r.object==='OLD'&&r.status==='Removed'));
    assert.ok(rows.some(r=>r.object==='NEW'&&r.status==='Added'));
    assert.ok(rows.some(r=>r.section==='Panels'&&r.object==='Row 0 / Col 1 / Layer 0'&&r.field==='units'));
    assert.ok(rows.some(r=>r.section==='Logging frames'&&r.field==='interval_ms'&&r.before==='20'&&r.after==='50'));
    assert.equal(run('configurationComparison(ref,{...ref,sensors:[...ref.sensors].reverse()}).rows.length'),0);
    assert.equal(run('configurationComparison(ref,{...ref,sensors:[...ref.sensors,ref.sensors[0]]}).warnings.length'),1);
    assert.equal(run('configurationComparison(ref,{...ref,sensors:[...ref.sensors,ref.sensors[0]]}).rows[0].object'),'Sequence');
});

test('comparison uses a remote reference without changing loaded configuration, revision, or undo state', async () => {
    const a='sensors:\n- register: A\n  name: One\n  can_id: 123\n  can_data_offset: 0\n  can_data_width: 1\n  scale: 1\n';
    const b=a.replace('scale: 1','scale: 3'),path='/home/joe/reference.yml';
    const {run,document}=setup({location:{protocol:'http:',hostname:'localhost'},fetch:async(url)=>{
        if(url==='/api/recordings')return {ok:true,json:async()=>({files:[]})};
        if(url.startsWith('/api/files?'))return {ok:true,json:async()=>({path:'/home/joe',parent:null,roots:['/home/joe'],
            entries:[{type:'file',name:'reference.yml',path,size:200}],default_config:'/home/joe/config.yaml'})};
        if(url.startsWith('/api/config?path='))return {ok:true,json:async()=>({yaml:b,path,revision:'other'})};
        throw Error('Unexpected request '+url);
    }});
    const get=id=>document.getElementById(id);
    const local={name:'working.yaml',text:async()=>a};
    get('file').files=[local];await get('file').onchange();
    run("data.sensors[0].scale='2';changed();openComparison()");
    assert.match(get('comparisonBody').textContent,/1 changed/);
    const current=run('JSON.stringify(data)'),undo=run('history.length');
    await get('comparisonDialog').querySelectorAll('button').find(b=>b.textContent==='Remote reference…').click();
    get('remotePickerList').querySelector('button').click();await get('remotePickerOpen').click();
    assert.match(get('comparisonSource').textContent,/reference.yml.*Working: working.yaml/);
    assert.match(get('comparisonBody').textContent,/scale.*Changed.*3.*2/s);
    assert.equal(get('comparisonDialog').open,true);
    assert.equal(run('configPath'),'working.yaml');assert.equal(run('configSource'),'local');
    assert.equal(run('remoteRevision'),null);assert.equal(run('JSON.stringify(data)'),current);
    assert.equal(run('history.length'),undo);assert.equal(run('dirty'),true);
    get('comparisonFilter').value='Added';get('comparisonFilter').onchange();
    assert.equal(get('comparisonBody').querySelector('table'),null);
});

test('dependency graph resolves panel roles across layers, detects missing/duplicate names and preserves optional TPMS inputs', () => {
    const {run}=setup();
    run(`var sensor=(register,can_id='123')=>({register,name:register,can_id,can_data_offset:'0',can_data_width:'1'});
        var tpms=Object.fromEntries(DEP_TPMS_REQUIRED.map(role=>[role,'A']));
        var gps=Object.fromEntries(DEP_GPS_ROLES.map(role=>[role,'A']));
        data={sensors:[sensor('A'),sensor('UNUSED','124'),sensor('DUP','125'),sensor('DUP','126'),sensor('bad-name','127')],
            panels:[
                {type:'text',label:'Water',row_index:'0',column_index:'0',layer_index:'0',registers:{value:'A'}},
                {type:'text',label:'Water alternate',row_index:'0',column_index:'0',layer_index:'1',registers:{value:'A'}},
                {type:'TPMS',label:'Tires',row_index:'0',column_index:'1',registers:tpms},
                {type:'gps_driving',label:'Nav',row_index:'0',column_index:'2',registers:gps},
                {type:'text',label:'Broken',row_index:'1',registers:{value:'UNDEFINED',extra:'A'}},
                {type:'text',label:'Missing',row_index:'2'},
                {type:'text',label:'Ambiguous',row_index:'3',registers:{value:'DUP'}},
                {type:'info',label:'System',row_index:'4'}],
            logging:{default_interval_ms:'100',frames:[{can_id:'0x123',interval_ms:'20'},{can_id:'777',interval_ms:'0'}]}};
        var g=dependencyGraph(data);`);
    assert.equal(run('g.sensors.length'),5);
    assert.equal(run('g.panels.length'),8);
    assert.equal(run('g.sensors[0].refs.length'),32); // 2 scalar, 12 TPMS, 17 GPS, 1 unsupported
    assert.equal(run('dependencyPanelCount(g.sensors[0].refs)'),5);
    assert.equal(run('g.panels[2].refs.length'),12);
    assert.equal(run('g.panels[2].issues.length'),0);
    assert.equal(run('g.panels[3].issues.length'),0);
    assert.equal(run('g.panels[7].refs.length'),0);
    assert.equal(run('g.panels[7].issues.length'),0);
    const codes=JSON.parse(run('JSON.stringify(g.issues.map(i=>i.code))'));
    for(const code of ['invalid_register','duplicate_register','undefined_register','unsupported_role','missing_role','ambiguous_register'])assert.ok(codes.includes(code),code);
    assert.equal(run("g.sensors[2].refs[0].status"),'Ambiguous');
    assert.equal(run("g.sensors[3].refs[0].status"),'Ambiguous');
    assert.deepEqual(JSON.parse(run('JSON.stringify(g.unused.map(s=>s.symbol))')),['UNUSED','bad-name']);
    assert.equal(run('g.frames.get(0x123).refs.length'),32);
    assert.equal(run("dependencyRateText(g.frames.get(0x123),g)"),'20 ms (override)');
    assert.equal(run("dependencyRateText(g.frames.get(0x124),g)"),'100 ms (default)');
    assert.equal(run("dependencyRateText(g.frames.get(0x777),g)"),'Every frame (override)');
    assert.equal(run('g.frames.get(0x777).sensors.length'),0);
    assert.equal(run('g.frames.get(0x777).issues.length'),0);
    assert.ok(run('check().some(e=>e.includes("missing required register"))'));
    assert.ok(run('check().some(e=>e.includes("undefined register UNDEFINED"))'));
});

test('dependency overlap analysis uses exact wire masks, endian order and exclusive mux cases', () => {
    const {run}=setup();
    run(`var make=(register,can_id,offset,width,other={})=>({register,name:register,can_id,can_data_offset:String(offset),can_data_width:String(width),...other});
        var mux=(o,v)=>({multiplexed:'true',multiplexer_offset:String(o),multiplexer_value:String(v)});
        data={sensors:[
            make('BE_HI','123',0,2,{mask:'0xf000'}),
            make('LE_HI','0x123',0,2,{mask:'0x00f0',little_endian:'true'}),
            make('LOW','123',0,1,{mask:'0x0f'}),
            make('BYTE1','123',1,1),
            make('MUX1','200',1,1,mux(0,1)),
            make('MUX2','200',1,1,mux(0,2)),
            make('MUX1_ALIAS','200',1,1,mux(0,1)),
            make('UNMUX','200',1,1),
            make('OTHER_SELECTOR','200',1,1,mux(2,9)),
            make('BIG32','300',0,4,{mask:'0x80000000'}),
            make('LITTLE32','300',0,4,{mask:'0x80000000',little_endian:'true'}),
            make('INVALID','300',7,2),
        ],panels:[],logging:{frames:[
            {can_id:'200',interval_ms:'50'},{can_id:'0x200',interval_ms:'30'},{can_id:'Z',interval_ms:'-1'}]}};
        var g=dependencyGraph(data);`);
    assert.deepEqual(JSON.parse(run('JSON.stringify(g.sensors[0].masks)')),[240,0,0,0,0,0,0,0]);
    assert.deepEqual(JSON.parse(run('JSON.stringify(g.sensors[1].masks)')),[240,0,0,0,0,0,0,0]);
    assert.equal(run('g.frames.get(0x123).sharedCount'),1);
    assert.deepEqual(JSON.parse(run('JSON.stringify(g.frames.get(0x123).shared[0].bytes)')),[{offset:0,mask:240}]);
    assert.deepEqual(JSON.parse(run('JSON.stringify(g.sensors[9].masks)')),[128,0,0,0,0,0,0,0]);
    assert.deepEqual(JSON.parse(run('JSON.stringify(g.sensors[10].masks)')),[0,0,0,128,0,0,0,0]);
    assert.equal(run('g.frames.get(0x300).sharedCount'),0);
    assert.equal(run('g.frames.get(0x200).sharedCount'),8);
    assert.equal(run("g.frames.get(0x200).shared.some(p=>p.a.symbol==='MUX1'&&p.b.symbol==='MUX2')"),false);
    assert.equal(run("g.frames.get(0x200).shared.some(p=>p.a.symbol==='MUX2'&&p.b.symbol==='OTHER_SELECTOR')"),true);
    assert.equal(run("dependencyRateText(g.frames.get(0x200),g)"),'Duplicate overrides');
    assert.equal(run("g.issues.filter(i=>i.code==='duplicate_logging').length"),2);
    assert.equal(run("g.issues.filter(i=>i.code==='invalid_field').length"),1);
    // Intentional overlap and unused registers are not validation failures.
    run("data={sensors:data.sensors.slice(0,4),panels:[]}");
    assert.equal(run('dependencyGraph(data).sharedPairs'),1);
    assert.equal(run('check().length'),0);
});

test('dependency views filter and drill through configured objects without changing live capture or YAML', () => {
    const {run,document}=setup(),get=id=>document.getElementById(id);
    run(`data={sensors:[
        {register:'USED',name:'Water',can_id:'123',can_data_offset:'0',can_data_width:'1'},
        {register:'SPARE',name:'Spare',can_id:'123',can_data_offset:'0',can_data_width:'1'}],
        panels:[{type:'text',label:'Water',row_index:'0',column_index:'0',layer_index:'2',registers:{value:'USED'}},
            {type:'text',label:'Broken',row_index:'1',registers:{value:'NO_SUCH'}}],
        logging:{frames:[{can_id:'777',interval_ms:'10'}]}};
        baseline=last=JSON.stringify(data);live.token='running';tab='Dependencies';render();`);
    const original=run('JSON.stringify(data)');
    assert.match(get('dependencyCount').textContent,/2 matching/);
    assert.match(get('dependencyInspector').textContent,/USED.*row 0.*layer 2/s);
    assert.match(get('dependencyInspector').textContent,/1 panel\(s\) · 1 role\(s\)/);
    assert.equal(get('dependencyInspector').querySelectorAll('.dependency-mask-cell').length,8);
    let scope=get('dependencyScope');scope.value='Unused';scope.onchange();
    assert.equal(get('dependencyList').querySelectorAll('button').length,1);
    assert.match(get('dependencyInspector').textContent,/SPARE.*No panels reference/s);
    get('dependencyInspector').querySelectorAll('button').find(b=>b.textContent.startsWith('Inspect CAN')).click();
    assert.equal(run('dependencyState.mode'),'CAN frames');
    assert.match(get('dependencyInspector').textContent,/CAN 0x123.*Shared payload bits · 1 pair/s);
    assert.match(get('dependencyInspector').textContent,/Byte 0 0xFF/);
    scope=get('dependencyScope');scope.value='Logging only';scope.onchange();
    assert.match(get('dependencyInspector').textContent,/CAN 0x777.*Logging|CAN 0x777.*Raw logging/s);
    assert.match(get('dependencyInspector').textContent,/No sensor definitions/);
    run("dependencyMode('Issues')");
    assert.match(get('dependencyList').textContent,/undefined register NO_SUCH/);
    assert.match(get('dependencyInspector').textContent,/Undefined/);
    get('dependencyInspector').querySelectorAll('button').find(b=>b.textContent==='Edit panel properties').click();
    assert.equal(run('tab'),'Dashboard');assert.equal(run('layoutSelected'),1);assert.equal(run('panelDetail'),'properties');
    get('edit').querySelectorAll('button').find(b=>b.textContent==='← Back').click();
    assert.equal(run('tab'),'Dependencies');
    run("dependencyMode('Registers')");
    const search=get('dependencySearch');search.value='spare';search.oninput();
    assert.equal(get('dependencyList').querySelectorAll('button').length,1);
    get('dependencyInspector').querySelectorAll('button').find(b=>b.textContent==='Edit sensor').click();
    assert.equal(run('tab'),'Sensors');assert.equal(run('idx'),1);
    assert.ok(get('edit').querySelectorAll('button').some(b=>b.textContent==='Analyze sensor dependencies'));
    assert.equal(run('JSON.stringify(data)'),original);assert.equal(run('dirty'),false);
    assert.equal(run('history.length'),0);assert.equal(run('live.token'),'running');
});

test('sensor deletion review blocks referenced definitions and makes unused deletions undoable without changing raw logging', () => {
    const {run,document}=setup(),get=id=>document.getElementById(id);
    run(`data={sensors:[
        {register:'USED',name:'Water',can_id:'123',can_data_offset:'0',can_data_width:'1'},
        {register:'SPARE',name:'Spare',can_id:'124',can_data_offset:'0',can_data_width:'1'}],
        panels:[{type:'text',label:'Water',registers:{value:'USED'}}],
        logging:{default_interval_ms:'50',frames:[{can_id:'124',interval_ms:'20'}]}};
        baseline=last=JSON.stringify(data);tab='Sensors';idx=0;render();`);
    const original=run('JSON.stringify(data)');
    get('edit').querySelectorAll('button').find(b=>b.textContent==='Delete').click();
    assert.ok(get('sensorDeletionDialog').open);
    assert.equal(get('sensorDeletionApply').disabled,true);
    assert.match(get('sensorDeletionDialog').textContent,/only definition.*Reassign/s);
    assert.match(get('sensorDeletionDialog').textContent,/Water.*value/s);
    get('sensorDeletionApply').click(); // the browser mock permits clicks on disabled buttons; handler must also guard
    assert.equal(run('JSON.stringify(data)'),original);
    get('sensorDeletionDialog').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    run("idx=1;render()");
    get('edit').querySelectorAll('button').find(b=>b.textContent==='Delete').click();
    assert.equal(get('sensorDeletionApply').disabled,false);
    assert.match(get('sensorDeletionDialog').textContent,/raw logging configuration is unchanged/);
    // Intervening editor changes invalidate the review, even if the target still exists.
    run("data.sensors[1].name='New name';changed()");
    get('sensorDeletionApply').click();
    assert.match(get('sensorDeletionStatus').textContent,/Configuration changed after review/);
    assert.equal(run('data.sensors.length'),2);
    get('sensorDeletionDialog').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    get('undo').click();assert.equal(run('JSON.stringify(data)'),original);
    run("idx=1;render();requestSensorDeletion(1)");
    get('sensorDeletionApply').click();
    assert.equal(run('data.sensors.length'),1);
    assert.equal(run('data.logging.frames.length'),1);
    assert.equal(run('data.panels[0].registers.value'),'USED');
    assert.equal(run('history.length'),1);assert.equal(run('dirty'),true);
    get('undo').click();assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('history.length'),0);assert.equal(run('dirty'),false);
});

test('deleting the last unused sensor keeps empty YAML containers round-trippable; duplicate rename does not silently retarget panels',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    run(`data={sensors:[{register:'SPARE',name:'Spare',can_id:'124',can_data_offset:'0',can_data_width:'1'}],panels:[]};
        baseline=last=JSON.stringify(data);tab='Dependencies';render();requestSensorDeletion(0)`);
    get('sensorDeletionApply').click();
    assert.equal(run('data.sensors.length'),0);
    assert.match(run('emit(data)'),/sensors: \[\]/);
    assert.equal(run('parse(emit(data)).sensors.length'),0);
    assert.equal(run('parse(emit(data)).panels.length'),0);
    assert.equal(run('parse(emit({s:"[]",a:[],m:{}})).s'),'[]');
    assert.equal(run('Object.keys(parse(emit({m:{}})).m).length'),0);
    assert.equal(run('check().length'),0);
    run(`var s=(register,can_id)=>({register,name:register,can_id,can_data_offset:'0',can_data_width:'1'});
        data={sensors:[s('A','123'),s('A','124')],panels:[{type:'text',registers:{value:'A'}}]};
        baseline=last=JSON.stringify(data);history=[];tab='Sensors';idx=0;render()`);
    const rename=(name)=>{
        get('editSensorProperties').click();
        const input=get('create-register');input.value=name;input.oninput();
        assert.equal(get('creationApply').disabled,false);get('creationApply').click();
    };
    rename('NEW');
    assert.equal(run('data.sensors[0].register'),'NEW');
    assert.equal(run('data.panels[0].registers.value'),'A');
    assert.equal(run('history.length'),1);
    run('idx=1;render()');rename('RENAMED');
    assert.equal(run('data.panels[0].registers.value'),'RENAMED');
    assert.equal(run('history.length'),2);
    get('undo').click();assert.equal(run('data.panels[0].registers.value'),'A');
    get('undo').click();assert.equal(run('data.sensors[0].register'),'A');
    run('requestSensorDeletion(0)');
    assert.equal(get('sensorDeletionApply').disabled,false);
    assert.match(get('sensorDeletionDialog').textContent,/Another definition/);
    get('sensorDeletionApply').click();
    assert.equal(run('data.sensors.length'),1);
    assert.equal(run('data.panels[0].registers.value'),'A');
    assert.equal(run('check().length'),0);
});

test('new sensor drafts validate native field, register, raw limits, mux and capacity; shared bits are advisory',()=>{
    const {run}=setup();
    run(`var draft={register:'NEW',name:'Test',can_id:'600',can_data_offset:'0',can_data_width:'2',
        signed:'false',little_endian:'true',mask:'0xFF00',scale:'0.1',offset:'-2',multiplexed:'true',
        multiplexer_offset:'7',multiplexer_value:'0x10',timeout:'1000000',raw_min:'0',raw_max:'65280',raw_invalid:'0'};
        data={sensors:[],panels:[]};var sensor=creationSensor(draft,data);`);
    assert.equal(run('sensor.can_id'),'0x600');
    assert.equal(run('sensor.mask'),'65280');
    assert.equal(run('sensor.multiplexer_value'),'16');
    assert.equal(run('sensor.timeout'),'1000000');
    assert.equal(run('JSON.stringify(parse(emit({sensors:[sensor]})))'),run('JSON.stringify({sensors:[sensor]})'));
    for(const [change,error] of [
        ["register:'x y'",/register symbol/],["can_id:'0x20000000'",/CAN ID/],
        ["can_data_offset:'7'",/Invalid field range/],["signed:'true'",/Invalid unsigned field mask/],
        ["mask:'0x10000'",/Invalid unsigned field mask/],["scale:'Infinity'",/finite decimal/],
        ["offset:'0x12'",/finite decimal/],["raw_max:'65535'",/raw_max/],
        ["raw_min:'1.5'",/raw_min/],["raw_min:'100',raw_max:'10'",/Reversed raw limits/],
        ["multiplexer_value:'256'",/Selector value/],["timeout:'-1'",/Timeout/]
    ])assert.throws(()=>run('creationSensor({...draft,'+change+'},data)'),error);
    run("data.sensors=[{...sensor,register:'SHARED'},{...sensor,register:'EXCLUSIVE',multiplexer_value:'17'},{...sensor,register:'DISJOINT',mask:'255'}]");
    assert.deepEqual(JSON.parse(run('JSON.stringify(creationSharedBits(sensor,data))')),['SHARED']);
    assert.throws(()=>run("creationSensor({...draft,register:'SHARED'},data)"),/already exists/);
    run("data.sensors=Array.from({length:128},(_,i)=>({...sensor,register:'S'+i}))");
    assert.throws(()=>run('creationSensor(draft,data)'),/register limit/);
});

test('sensor creation form opens from empty sensor list and CAN map, cancels and rejects stale drafts, and commits one undoable edit',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    const input=(key,value)=>{const x=get('create-'+key);x.value=value;(x.oninput||x.onchange)()};
    run(`data={sensors:[],panels:[],logging:{frames:[{can_id:'600',interval_ms:'100'}]}};
        baseline=last=JSON.stringify(data);tab='Sensors';render();`);
    const original=run('JSON.stringify(data)');
    get('addSensor').click();
    assert.equal(get('creationApply').disabled,true);
    input('register','NEW');input('name','Test');input('can_id','0x600');
    assert.equal(get('creationApply').disabled,false);
    assert.equal(run('JSON.stringify(data)'),original);
    get('creationDialog').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    assert.equal(run('history.length'),0);
    get('addSensor').click();input('register','NEW');input('name','Test');input('can_id','600');
    run("data.theme='classic';changed()");
    get('creationApply').click();
    assert.match(get('creationStatus').textContent,/Configuration changed/);
    assert.equal(run('data.sensors.length'),0);
    run("$('creationDialog').close();$('undo').click()");
    get('addSensor').click();input('register','NEW');input('name','Test');input('can_id','600');
    input('multiplexed','true');input('multiplexer_offset','7');input('multiplexer_value','0x12');
    get('creationApply').click();
    assert.equal(run('data.sensors.length'),1);
    assert.equal(run('data.sensors[0].multiplexer_value'),'18');
    assert.equal(run('history.length'),1);
    assert.equal(run('idx'),0);
    assert.equal(run('tab'),'Sensors');
    assert.equal(run('check().length'),0);
    run("tab='CAN map';frameFocus=0x600;render()");
    get('edit').querySelectorAll('button').find(b=>b.textContent==='Add sensor to this frame…').click();
    assert.equal(get('create-can_id').value,'0x600');
    run("$('creationDialog').close();$('undo').click()");
    assert.equal(run('JSON.stringify(data)'),original);
});

test('panel constructor includes only type-specific fields, rejects unresolved roles and enforces cross-layer geometry',()=>{
    const {run}=setup();
    run(`data={sensors:[{register:'T',name:'Temperature'}],panels:[
        {row_index:'0',column_index:'0',row_span:'1',column_span:'2',layer_index:'0'}
        ]};var place={...creationSlot(data.panels,0,0,1),border:'true'};
        var d={...creationPanelDefaults('radial_temperature'),label:'Water',units:'F',min_value:'-20',max_value:'120',
        low_warn:'0',high_warn:'105',registers:{value:'T',stale_role:'T'}};
        var q=creationPanel('radial_temperature',place,d,data);`);
    assert.equal(run('q.column_span'),'2');assert.equal(run('q.units'),'F');
    assert.equal(run('q.max_value'),'120');assert.equal(run('q.high_warn'),'105');
    assert.equal(run('JSON.stringify(q.registers)'),'{"value":"T"}');
    assert.throws(()=>run("creationPanel('radial_temperature',{...place,column_span:'1'},d,data)"),/identical spans/);
    assert.throws(()=>run("creationPanel('radial_temperature',{...place,column_index:'1'},d,data)"),/overlaps another grid position/);
    assert.throws(()=>run("creationPanel('radial_temperature',{...place,layer_index:'0'},d,data)"),/duplicate slot/);
    assert.throws(()=>run("creationPanel('radial_temperature',place,{...d,min_value:'120'},data)"),/below maximum/);
    assert.throws(()=>run("creationPanel('radial_temperature',place,{...d,low_warn:'',high_warn:'105'},data)"),/Low warning/);
    assert.throws(()=>run("creationPanel('radial_temperature',place,{...d,registers:{}},data)"),/unique register/);
    assert.throws(()=>run("creationPanel('radial_temperature',place,{...d,registers:{value:'X'}},data)"),/unique register/);
    assert.equal(run("Object.hasOwn(creationPanel('text',place,{...d,units:'none'},data),'max_value')"),false);
    assert.equal(run("Object.hasOwn(creationPanel('info',place,creationPanelDefaults('info'),data),'registers')"),false);
    assert.equal(run("Object.hasOwn(creationPanel('info',place,creationPanelDefaults('info'),data),'label')"),false);
    run("data.sensors.push({register:'T'})");
    assert.throws(()=>run("creationPanel('radial_temperature',place,d,data)"),/unique register/);
});

test('panel creation from vacant dashboard cell uses schema-specific controls, preserves capture, and undoes atomically',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    const input=(key,value)=>{const x=get('create-'+key);x.value=value;(x.oninput||x.onchange)()};
    run(`data={sensors:[{register:'T',name:'Temperature',can_id:'600',can_data_offset:'0',can_data_width:'1'}]};
        baseline=last=JSON.stringify(data);tab='Dashboard';layoutLayer=2;render();
        live.token='capture';live.snapshot={frames:[],mux:[]};`);
    const original=run('JSON.stringify(data)');
    const cell=get('edit').querySelectorAll('button').find(b=>b['aria-label']==='Add panel at row 1, column 2, layer 2');
    assert.ok(cell);cell.click();
    assert.equal(get('create-row_index').value,'1');assert.equal(get('create-column_index').value,'2');
    assert.equal(get('create-layer_index').value,'2');
    assert.equal(get('creationApply').disabled,true);
    input('type','radial_temperature');input('label','Water');input('min_value','0');input('max_value','120');
    input('role-value','T');input('units','F');
    assert.equal(get('creationApply').disabled,false);
    input('type','gps');assert.equal(get('create-label'),null);assert.ok(get('create-role-utc_second'));
    assert.equal(get('creationApply').disabled,true);
    input('type','radial_temperature');
    assert.equal(get('create-label').value,'Water');
    assert.equal(get('create-role-value').value,'T');
    assert.equal(get('creationApply').disabled,false);
    get('creationApply').click();
    assert.equal(run('data.panels.length'),1);
    assert.equal(run('JSON.stringify(data.panels[0].registers)'),'{"value":"T"}');
    assert.equal(run('data.panels[0].layer_index'),'2');
    assert.equal(run('layoutSelected'),0);assert.equal(run('history.length'),1);
    assert.equal(run('check().length'),0);
    assert.equal(run('live.token'),'capture');
    run("$('undo').click()");
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(run('layoutSelected'),-1);
    assert.equal(run('live.token'),'capture');
});

test('TPMS and GPS creation copy compatible assignments without duplicating panel properties or optional empty roles',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    const input=(key,value)=>{const x=get('create-'+key);x.value=value;(x.oninput||x.onchange)()};
    run(`var assigned=Object.fromEntries(DEP_TPMS_REQUIRED.map((role,i)=>[role,'W'+i]));
        data={sensors:Object.values(assigned).map((register,i)=>({register,name:register,can_id:'600',
            can_data_offset:'0',can_data_width:'1'})),panels:[
            {type:'tpms',registers:assigned,row_index:'0',column_index:'0',row_span:'1',column_span:'2',
                layer_index:'0',pressure_units:'psi',temperature_units:'F',foreground_color:'0x123456'}]};
        baseline=last=JSON.stringify(data);tab='Dashboard';layoutLayer=1;render();`);
    get('edit').querySelectorAll('button').find(b=>b['aria-label']==='Add panel at row 0, column 0, layer 1').click();
    assert.equal(get('create-column_span').value,'2');
    input('type','tpms');
    assert.equal(get('create-role-front_left_leak').value,'');
    assert.equal(get('creationApply').disabled,true);
    input('copy','0');
    assert.equal(get('create-role-front_left_pressure').value,'W0');
    assert.equal(get('creationApply').disabled,false);
    get('creationApply').click();
    assert.equal(run('data.panels[1].pressure_units'),'bar');
    assert.equal(run("Object.hasOwn(data.panels[1],'foreground_color')"),false);
    assert.equal(run('Object.keys(data.panels[1].registers).length'),12);
    assert.equal(run('data.panels[1].layer_index'),'1');
    assert.equal(run('check().length'),0);
    // GPS and GPS driving intentionally share their input schema.
    run(`var gps=Object.fromEntries(DEP_GPS_ROLES.map((role,i)=>[role,'G'+i]));
        data.sensors.push(...Object.values(gps).map(register=>({register,name:register,can_id:'400',can_data_offset:'0',can_data_width:'1'})));
        data.panels.push({type:'gps',registers:gps,row_index:'1',column_index:'0',layer_index:'0'});
        changed();layoutLayer=1;render();`);
    get('edit').querySelectorAll('button').find(b=>b['aria-label']==='Add panel at row 1, column 0, layer 1').click();
    input('type','gps_driving');input('copy','0');
    assert.equal(get('creationApply').disabled,false);
    assert.equal(get('create-units').value,'mph');
    get('creationApply').click();
    assert.equal(run('Object.keys(data.panels[3].registers).length'),17);
    assert.equal(run('check().length'),0);
});

test('every native panel type can be created with its own units and required roles; basic validation catches rotation layout errors',()=>{
    const {run}=setup();
    run(`data={sensors:[{register:'R',name:'Test',can_id:'600',can_data_offset:'0',can_data_width:'1'}],panels:[]};
        for(const [i,[type]] of CREATE_PANEL_TYPES.entries()){
            const roles=dependencyRoles(type),d={...creationPanelDefaults(type),min_value:'0',max_value:'100'};
            d.registers=Object.fromEntries(roles.required.map(role=>[role,'R']));
            data.panels.push(creationPanel(type,{...creationSlot(data.panels,i,0,0),border:'true'},d,data));
        }`);
    assert.equal(run('data.panels.length'),11);
    assert.equal(run('check().length'),0);
    assert.equal(run('JSON.stringify(parse(emit(data)))'),run('JSON.stringify(data)'));
    run("data.panels[1].row_index='0';data.panels[1].layer_index='1';data.panels[1].row_span='2'");
    assert.match(run("check().join(' ')"),/identical spans/);
    run("data.panels[1].row_index='1';data.panels[1].row_span='2';data.panels[1].layer_index='1'");
    assert.match(run("check().join(' ')"),/overlaps another grid position/);
});

test('existing sensor form preserves omitted defaults, exact untouched values and calibration; validates and applies atomically',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    const set=(k,v)=>{const x=get('create-'+k);x.value=v;(x.oninput||x.onchange)()};
    const open=()=>get('editSensorProperties').click(),apply=()=>get('creationApply').click();
    run(`data={sensors:[{name:'Original',register:'R',can_id:'600',can_data_offset:'0',can_data_width:'2',
        scale:'9.9999999999999995e-08',mask:'0xFF',raw_min:'2',raw_max:'255',
        x_values:['10','0'],y_values:['100','0']}],
        panels:[{type:'text',registers:{value:'R'}}],logging:{frames:[{can_id:'600',interval_ms:'100'}]}};
        baseline=last=JSON.stringify(data);tab='Sensors';render();live.token='capture';`);
    const original=run('JSON.stringify(data)');
    open();assert.equal(get('creationApply').disabled,false);apply();
    assert.equal(run('JSON.stringify(data)'),original);assert.equal(run('history.length'),0);
    open();set('register','RENAMED');set('scale','0.5');set('raw_min','');set('can_data_width','1');
    assert.equal(run('JSON.stringify(data)'),original);
    set('signed','true');assert.equal(get('creationApply').disabled,true);
    set('signed','false');assert.equal(get('creationApply').disabled,false);
    get('creationDialog').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    assert.equal(run('JSON.stringify(data)'),original);
    open();set('register','RENAMED');set('scale','0.5');set('raw_min','');set('can_data_width','1');apply();
    assert.equal(run('data.sensors[0].register'),'RENAMED');
    assert.equal(run('data.panels[0].registers.value'),'RENAMED');
    assert.equal(run('data.sensors[0].can_id'),'600');
    assert.equal(run('data.sensors[0].mask'),'0xFF');
    assert.equal(run('data.sensors[0].scale'),'0.5');
    assert.equal(run("Object.hasOwn(data.sensors[0],'raw_min')"),false);
    assert.equal(run("Object.hasOwn(data.sensors[0],'signed')"),false);
    assert.equal(run("Object.hasOwn(data.sensors[0],'timeout')"),false);
    assert.equal(run('JSON.stringify(data.sensors[0].x_values)'), '["10","0"]');
    assert.equal(run('data.logging.frames[0].can_id'),'600');
    assert.equal(run('live.token'),'capture');assert.equal(run('history.length'),1);
    run("$('undo').click()");assert.equal(run('JSON.stringify(data)'),original);
});

test('sensor editing at native capacity excludes its own field from overlap and refuses stale edits',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    run(`data={sensors:Array.from({length:128},(_,i)=>({register:'R'+i,name:'Sensor',can_id:(0x100+i).toString(16),
        can_data_offset:'0',can_data_width:'1'})),panels:[]};baseline=last=JSON.stringify(data);tab='Sensors';render();`);
    get('editSensorProperties').click();
    assert.equal(get('creationApply').disabled,false);
    assert.equal(get('creationNote').textContent,'');
    get('create-name').value='Changed';get('create-name').oninput();
    run("data.sensors[1].name='Other';changed()");
    get('creationApply').click();
    assert.match(get('creationStatus').textContent,/Configuration changed/);
    assert.equal(run('data.sensors[0].name'),'Sensor');
    run("$('creationDialog').close();render()");
    get('editSensorProperties').click();get('create-name').value='Changed';get('create-name').oninput();
    get('creationApply').click();
    assert.equal(run('data.sensors.length'),128);assert.equal(run('data.sensors[0].name'),'Changed');
});

test('panel property editing retains native aliases, custom formats, omitted defaults, geometry and existing assignments',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    const set=(k,v)=>{const x=get('create-'+k);x.value=v;(x.oninput||x.onchange)()};
    run(`data={sensors:[{register:'R',name:'Temp',can_id:'600',can_data_offset:'0',can_data_width:'1'}],
      panels:[{type:'radial_temperature',row_index:'1',layer_index:'2',column_span:'2',label:'Temp',
        units:'°F',output_format:'%6.2lf',min_value:'-4.0000',max_value:'120.00',foreground_color:'00FFA600',
        registers:{value:'R'}}]};baseline=last=JSON.stringify(data);tab='Dashboard';layoutSelected=0;layoutLayer=2;panelDetail='properties';render();`);
    const original=run('JSON.stringify(data)');
    get('editPanelProperties').click();
    assert.equal(get('create-units').value,'°F');
    assert.equal(get('create-output_format').value,'%6.2lf');
    assert.equal(get('create-border').value,'false');
    assert.equal(get('create-row_index'),null);
    assert.equal(get('creationApply').disabled,false);
    get('creationApply').click();assert.equal(run('JSON.stringify(data)'),original);assert.equal(run('history.length'),0);
    get('editPanelProperties').click();set('output_format','%n');assert.equal(get('creationApply').disabled,true);
    set('output_format','%f %g');assert.equal(get('creationApply').disabled,true);
    set('output_format','%6.2lf');set('max_value','-4');assert.equal(get('creationApply').disabled,true);
    set('max_value','120.00');set('label','Water');
    assert.equal(get('creationApply').disabled,false);get('creationApply').click();
    assert.equal(run('data.panels[0].label'),'Water');
    assert.equal(run('data.panels[0].min_value'),'-4.0000');
    assert.equal(run('data.panels[0].units'),'°F');
    assert.equal(run('data.panels[0].output_format'),'%6.2lf');
    assert.equal(run("Object.hasOwn(data.panels[0],'border')"),false);
    assert.equal(run("Object.hasOwn(data.panels[0],'low_warn')"),false);
    assert.equal(run("Object.hasOwn(data.panels[0],'background_color')"),false);
    assert.equal(run('data.panels[0].foreground_color'),'00FFA600');
    assert.equal(run('data.panels[0].column_span'),'2');
    assert.equal(run('history.length'),1);
    run("$('undo').click()");assert.equal(run('JSON.stringify(data)'),original);
});

test('changing existing panel type is explicit, preserves shared layout and removes incompatible fields',()=>{
    const {run,document,context}=setup(),get=id=>document.getElementById(id);
    const set=(k,v)=>{const x=get('create-'+k);x.value=v;(x.oninput||x.onchange)()};
    run(`data={sensors:[{register:'R',name:'Pressure',can_id:'600',can_data_offset:'0',can_data_width:'1'}],
      panels:[{type:'radial_pressure',row_index:'1',column_index:'2',row_span:'2',layer_index:'2',
        label:'Oil',units:'psi',min_value:'0',max_value:'8',low_warn:'1',high_warn:'7',output_format:'%.1f',
        background_color:'0x001122',registers:{value:'R'}}]};
      baseline=last=JSON.stringify(data);tab='Dashboard';layoutSelected=0;layoutLayer=2;panelDetail='properties';render();`);
    const original=run('JSON.stringify(data)');
    get('editPanelProperties').click();set('type','radial_temperature');
    assert.equal(get('create-min_value').value,'');
    assert.equal(get('creationApply').disabled,true);
    set('type','linear_pressure');
    assert.equal(get('create-min_value').value,'0');assert.equal(get('create-max_value').value,'8');
    assert.equal(get('create-role-value').value,'R');
    assert.equal(get('creationApply').disabled,false);
    set('type','gps');assert.equal(get('creationApply').disabled,true);
    set('type','text');assert.equal(get('create-max_value'),null);assert.equal(get('creationApply').disabled,false);
    set('type','info');assert.equal(get('create-label'),null);assert.equal(get('creationApply').disabled,false);
    context.confirm=()=>false;get('creationApply').click();assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(get('creationDialog').open,true);
    context.confirm=()=>true;get('creationApply').click();
    assert.equal(run('data.panels[0].type'),'info');
    assert.deepEqual(JSON.parse(run('JSON.stringify(rect(data.panels[0]))')),[1,2,2,1]);
    assert.equal(run('data.panels[0].layer_index'),'2');
    assert.equal(run('data.panels[0].background_color'),'0x001122');
    for(const k of ['min_value','max_value','output_format','registers','label','low_warn','high_warn'])
        assert.equal(run('Object.hasOwn(data.panels[0],'+JSON.stringify(k)+')'),false,k);
    assert.equal(run('history.length'),1);run("$('undo').click()");assert.equal(run('JSON.stringify(data)'),original);
});

test('associated sensors form repairs ambiguous or missing roles and independently adds and removes optional TPMS inputs',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    const set=(k,v)=>{const x=get('create-'+k);x.value=v;(x.oninput||x.onchange)()};
    run(`var inputs=Object.fromEntries(DEP_TPMS_REQUIRED.map((r,i)=>[r,'R'+i]));
      data={sensors:Object.values(inputs).map(register=>({register,name:register,can_id:'600',can_data_offset:'0',can_data_width:'1'})),
        panels:[{type:'tpms',pressure_units:'psi',temperature_units:'F',registers:{...inputs,front_left_pressure:'MISSING',
          value:'R1'}}]};
      data.sensors.push({register:'LEAK',name:'Leak',can_id:'601',can_data_offset:'0',can_data_width:'1'});
      data.sensors.push({register:'DUP',name:'A',can_id:'602',can_data_offset:'0',can_data_width:'1'},{register:'DUP',name:'B',can_id:'603',can_data_offset:'0',can_data_width:'1'});
      baseline=last=JSON.stringify(data);tab='Dashboard';layoutSelected=0;layoutLayer=0;panelDetail='sensors';render();`);
    const original=run('JSON.stringify(data)');
    get('editPanelAssignments').click();
    assert.match(get('creationDialog').textContent,/Applying will remove inputs not supported.*value/);
    assert.equal(get('create-role-front_left_pressure').value,'MISSING');
    assert.equal(get('creationApply').disabled,true);
    assert.equal(get('create-role-front_left_pressure').querySelectorAll('option').some(o=>o.value==='DUP'),false);
    set('role-front_left_pressure','R0');set('role-front_left_leak','LEAK');
    assert.equal(run('JSON.stringify(data)'),original);
    assert.equal(get('creationApply').disabled,false);get('creationApply').click();
    assert.equal(run('data.panels[0].registers.front_left_pressure'),'R0');
    assert.equal(run('data.panels[0].registers.front_left_leak'),'LEAK');
    assert.equal(run("Object.hasOwn(data.panels[0].registers,'value')"),false);
    assert.equal(run('data.panels[0].pressure_units'),'psi');
    assert.equal(run('history.length'),1);
    get('editPanelAssignments').click();set('role-front_left_leak','');get('creationApply').click();
    assert.equal(run("Object.hasOwn(data.panels[0].registers,'front_left_leak')"),false);
    assert.equal(run('history.length'),2);
    run("$('undo').click();$('undo').click()");assert.equal(run('JSON.stringify(data)'),original);
});

test('name-only sensor edits preserve live history identity while new decoding rules request a monitor restart',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    const set=(k,v)=>{const x=get('create-'+k);x.value=v;(x.oninput||x.onchange)()};
    run(`data={sensors:[{register:'A',name:'Old',can_id:'123',can_data_offset:'1',can_data_width:'1'}],panels:[]};
        baseline=last=JSON.stringify(data);tab='Sensors';render();live.token='session';
        var sensorRef=data.sensors[0],statsRef=liveStatsFor(sensorRef);`);
    get('editSensorProperties').click();set('name','New');get('creationApply').click();
    assert.equal(run('data.sensors[0]===sensorRef'),true);
    assert.equal(run('liveStatsFor(sensorRef)===statsRef'),true);
    get('editSensorProperties').click();set('multiplexed','true');set('multiplexer_value','5');
    assert.match(get('creationNote').textContent,/Stop and start the monitor/);
    get('creationApply').click();
    assert.equal(run('live.token'),'session');
    assert.equal(run('liveStatsFor(sensorRef)===statsRef'),false);
});

test('panel and assignment drafts cancel without changes and reject stale configuration snapshots',()=>{
    const {run,document}=setup(),get=id=>document.getElementById(id);
    const set=(k,v)=>{const x=get('create-'+k);x.value=v;(x.oninput||x.onchange)()};
    run(`data={sensors:[{register:'A',name:'A',can_id:'123',can_data_offset:'0',can_data_width:'1'},
        {register:'B',name:'B',can_id:'124',can_data_offset:'0',can_data_width:'1'}],
        panels:[{type:'text',label:'A',registers:{value:'A'}}]};
        baseline=last=JSON.stringify(data);tab='Dashboard';layoutSelected=0;panelDetail='properties';render();`);
    const original=run('JSON.stringify(data)');
    get('editPanelProperties').click();set('label','Other');set('role-value','B');
    get('creationDialog').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    assert.equal(run('JSON.stringify(data)'),original);
    get('editPanelProperties').click();set('label','Other');
    run("data.sensors[0].name='Changed';changed()");
    get('creationApply').click();assert.match(get('creationStatus').textContent,/Configuration changed/);
    assert.equal(run('data.panels[0].label'),'A');
    run("$('creationDialog').close();$('undo').click();panelDetail='sensors';render()");
    get('editPanelAssignments').click();set('role-value','B');
    run("data.panels[0].label='Intervening edit';changed()");
    get('creationApply').click();assert.match(get('creationStatus').textContent,/Configuration changed/);
    assert.equal(run('data.panels[0].registers.value'),'A');
});

test('new configuration is unsaved; undo and redo branch correctly and reset on new or load', async ()=>{
    const {run,context,document}=setup();
    const get=id=>document.getElementById(id);
    const newButton=get('commands').querySelectorAll('button').find(b=>b.textContent==='New configuration…');
    newButton.click();
    assert.equal(run('configSource'),'new');assert.equal(run('dirty'),true);
    assert.match(get('configName').textContent,/Untitled \(new\) \(modified\)/);
    const initial=run('JSON.stringify(data)');
    assert.equal(run('JSON.stringify(parse(emit(data)))'),initial);
    assert.equal(run('tab'),'Dashboard');assert.equal(run('data.sensors.length'),0);
    assert.equal(run('data.panels.length'),0);assert.equal(get('undo').disabled,true);
    run("data.style='japanese_vfd';changed();data.glow='0.5';changed()");
    get('undo').click();assert.equal(run('data.glow'),'0.15');
    get('undo').click();assert.equal(run('JSON.stringify(data)'),initial);assert.equal(run('dirty'),true);
    assert.equal(get('editMenuRedo').disabled,false);
    get('redo').click();assert.equal(run('data.style'),'japanese_vfd');
    run('changed()');assert.equal(run('redoHistory.length'),1);
    get('redo').click();assert.equal(run('data.glow'),'0.5');
    get('undo').click();
    run("data.glow='0.3';changed()");
    assert.equal(get('redo').disabled,true);
    context.confirm=()=>false;
    newButton.click();assert.equal(run('data.glow'),'0.3');
    context.confirm=()=>true;
    get('file').files=[{name:'local.yaml',text:async()=> 'sensors: []\npanels: []\n'}];
    await get('file').onchange();
    assert.equal(run('configSource'),'local');assert.equal(run('dirty'),false);
    assert.equal(run('history.length+redoHistory.length'),0);
    newButton.click();assert.equal(run('JSON.stringify(data)'),initial);
    assert.equal(run('remoteRevision'),null);
});

test('Save As browses a destination, reviews before writing, adopts saved baseline and preserves undo/redo',async()=>{
    const root='/home/joe',nested=root+'/setups',source=root+'/config.yaml',dest=nested+'/track setup.yml',other=nested+'/other.yaml';
    const yaml='sensors: []\npanels: []\n';
    const files=new Map([[source,yaml],[other,'sensors: []\npanels: []\ntheme: classic\n']]);
    let writes=0,conflict=false;
    const {run,document}=setup({location:{protocol:'http:',hostname:'localhost'},fetch:async(url,options)=>{
        const u=new URL(url,'http://localhost:8080'),p=u.searchParams.get('path');
        const body=options?.body?JSON.parse(options.body):null;
        let j,status=200;
        const file=path=>({name:path.split('/').pop(),path,type:'file',size:200});
        const rev=path=>'rev:'+files.get(path);
        if(u.pathname==='/api/recordings')j={files:[]};
        else if(u.pathname==='/api/files'){
            const path=p||root;
            j={path,roots:[root],parent:path===nested?root:null,default_config:source,
                entries:path===root?[{name:'setups',path:nested,type:'directory'},file(source)]:[...files.keys()].filter(f=>f.startsWith(nested+'/')).map(file)};
        }else if(u.pathname==='/api/config/save-as/preview'){
            const old=files.get(body.path);
            j={path:body.path,exists:old!==undefined,revision:old===undefined?null:rev(body.path),before_yaml:old??null,
                changed:old!==body.yaml,diff:'- Current\n+ Proposed',truncated:false};
        }else if(u.pathname==='/api/config/save-as'){
            writes++;
            const old=files.get(body.path);
            assert.equal(body.revision,old===undefined?null:rev(body.path));
            if(conflict){status=409;j={error:'Destination changed'};}
            else{files.set(body.path,body.yaml);j={path:body.path,revision:rev(body.path),changed:old!==body.yaml,backup:old!==undefined&&old!==body.yaml?'other.bak':null};}
        }else throw Error('Unexpected '+url);
        return {ok:status===200,status,json:async()=>j};
    }});
    const get=id=>document.getElementById(id);
    const cancel=()=>get('deploymentReview').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    async function pick(path){
        await run('remoteSaveAs()');
        get('remotePickerFile').value=path;get('remotePickerFile').oninput();
        await get('remotePickerOpen').click();
    }
    run("newConfiguration();data.style='japanese_vfd';changed();data.glow='0.3';changed()");
    get('undo').click();
    await run('remoteSaveAs()');
    assert.equal(get('remotePickerOpen').textContent,'Review Save As');
    await get('remotePickerList').querySelectorAll('button').find(b=>b.textContent==='▸ setups').click();
    get('remotePickerFile').value='track setup.yml';get('remotePickerFile').oninput();
    await get('remotePickerOpen').click();
    assert.equal(get('deploymentReview').open,true);
    assert.match(get('deploymentSummary').textContent,/creating a new file/);
    assert.match(get('deploymentReview').querySelector('.deployment-path').textContent,/track setup.yml/);
    assert.equal(writes,0);cancel();assert.equal(run('configSource'),'new');
    await pick(dest);await get('deploymentApply').click();
    assert.equal(writes,1);assert.equal(run('configPath'),dest);assert.equal(run('dirty'),false);
    assert.equal(run('remoteRevision'),'rev:'+files.get(dest));assert.equal(files.get(source),yaml);
    assert.equal(run('redoHistory.length'),1);get('redo').click();assert.equal(run('dirty'),true);
    get('undo').click();assert.equal(run('dirty'),false);
    await pick(dest);assert.match(get('remotePickerStatus').textContent,/currently loaded remote file/);
    get('remoteFilePicker').querySelectorAll('button').find(b=>b.textContent==='Cancel').click();
    await pick(other);assert.match(get('deploymentSummary').textContent,/backed up/);
    conflict=true;await get('deploymentApply').click();assert.equal(run('configPath'),dest);
    assert.match(get('deploymentStatus').textContent,/Review the destination again/);cancel();
    conflict=false;await pick(other);await get('deploymentApply').click();
    assert.equal(run('configPath'),other);assert.match(get('issues').textContent,/other.bak/);
    await pick(dest);assert.match(get('deploymentSummary').textContent,/identical YAML/);
    assert.equal(get('deploymentApply').disabled,false);await get('deploymentApply').click();
    assert.equal(run('configPath'),dest);assert.equal(run('dirty'),false);
    await pick(nested+'/never.yaml');
    run("data.theme='classic';changed()");
    await get('deploymentApply').click();assert.match(get('deploymentStatus').textContent,/editor changed/);
    assert.equal(files.has(nested+'/never.yaml'),false);
});

test('new logging overrides accept explicit valid CAN IDs and intervals and are undoable',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run("newConfiguration();tab='Logging';render()");
    get('newLoggingCanId').value='0x123';get('newLoggingInterval').value='-1';
    get('addLoggingOverride').click();
    assert.match(get('newLoggingStatus').textContent,/interval/);
    get('newLoggingInterval').value='40';get('addLoggingOverride').click();
    assert.equal(run('data.logging.frames[0].can_id'),'0x123');
    assert.equal(run('data.logging.frames[0].interval_ms'),'40');
    get('newLoggingCanId').value='123';get('newLoggingInterval').value='100';
    get('addLoggingOverride').click();
    assert.match(get('newLoggingStatus').textContent,/already exists/);
    assert.equal(run('history.length'),1);get('undo').click();
    assert.equal(run('data.logging.frames.length'),0);
    get('redo').click();assert.equal(run('data.logging.frames.length'),1);
});

test('sensor search combines text and hexadecimal ID matching with usage filtering, and drilling opens the target',()=>{
    const {run,document}=setup();
    run(`data={sensors:[
        {register:'WATER',name:'Coolant temperature',can_id:'0x123',can_data_offset:'0',can_data_width:'1'},
        {register:'INTAKE',name:'Intake temperature',can_id:'00000123',can_data_offset:'1',can_data_width:'1'},
        {register:'OIL',name:'Oil pressure',can_id:'0x456',can_data_offset:'0',can_data_width:'1'}
    ],panels:[{type:'text_temperature',registers:{value:'WATER'}}]};
    baseline=last=JSON.stringify(data);tab='Sensors';render()`);
    const get=id=>document.getElementById(id);
    const search=value=>{get('sensorSearch').value=value;get('sensorSearch').oninput()};
    assert.equal(get('sensorCount').textContent,'3 of 3 sensors');
    search('0x000123');assert.equal(get('sensorCount').textContent,'2 of 3 sensors');
    assert.equal(get('sensorSearch').focused,true);
    get('sensorUsage').value='Used';get('sensorUsage').onchange();
    assert.equal(get('sensorCount').textContent,'1 of 3 sensors');
    search('oil');assert.equal(get('sensorCount').textContent,'0 of 3 sensors');
    assert.equal(run('idx'),-1);
    get('list').querySelectorAll('button').find(b=>b.textContent==='Clear filters').click();
    assert.equal(get('sensorCount').textContent,'3 of 3 sensors');
    search('coolant');assert.equal(run('idx'),0);
    run("go('Sensors',2)");
    assert.equal(run('idx'),2);assert.equal(get('sensorSearch').value,'');
    assert.equal(run('dirty'),false);assert.equal(run('history.length'),0);
});

test('unsaved-page guard and keyboard history respect input fields and open dialogs',()=>{
    const {run,document,windowListeners}=setup();
    const get=id=>document.getElementById(id);
    const commands=title=>get('commands').querySelectorAll('button').filter(b=>b.textContent===title);
    assert.equal(commands('Configuration · Local…')[0].disabled,false); // Load
    assert.equal(commands('Configuration · Local…')[1].disabled,true);  // Save
    assert.equal(commands('Locally')[0].disabled,true);
    run("data={sensors:[],panels:[],theme:'classic'};configPath='track.yml';configSource='local';original=emit(data)+'\\n';baseline=last=JSON.stringify(data);render();check()");
    assert.equal(windowListeners.has('beforeunload'),false);
    assert.equal(commands('Configuration · Local…')[1].disabled,false);
    assert.equal(run('exportFilename()'),'track.yml');
    run("data.theme='japanese_vfd';changed()");
    assert.equal(windowListeners.has('beforeunload'),true);
    let guarded=false;windowListeners.get('beforeunload')({preventDefault(){guarded=true}});
    assert.equal(guarded,true);
    const key=(key,target=document.body,extra={})=>{
        let prevented=false;
        document.dispatch('keydown',{key,target,metaKey:true,preventDefault(){prevented=true},...extra});
        return prevented;
    };
    assert.equal(key('z',document.createElement('input')),false);
    run('openComparison()');assert.equal(key('z'),false);
    get('comparisonDialog').close();
    assert.equal(key('z'),true);assert.equal(run('dirty'),false);
    assert.equal(windowListeners.has('beforeunload'),false);
    assert.equal(key('z',document.body,{shiftKey:true}),true);assert.equal(run('dirty'),true);
    assert.equal(windowListeners.has('beforeunload'),true);
    assert.equal(key('z'),true);assert.equal(run('data.theme'),'classic');
    assert.equal(key('y',document.body,{ctrlKey:true,metaKey:false}),true);assert.equal(run('data.theme'),'japanese_vfd');
    run("configSource='remote';configPath='/home/joe/configs/track setup.yaml'");
    assert.equal(run('exportFilename()'),'track setup.yaml');
});

test('remote reconnect preserves the editor and validation distinguishes local, native and unavailable',async()=>{
    let reachable=false,validation='pass',writes=0;
    const {run,document}=setup({location:{protocol:'http:',hostname:'localhost'},fetch:async(url,opts)=>{
        if(!reachable)throw Error('Connection refused');
        if(url==='/api/recordings')return {ok:true,json:async()=>({files:[]})};
        if(url==='/api/config/validate'){
            assert.equal(opts.method,'POST');
            if(validation==='fail')return {ok:false,status:422,json:async()=>({error:'Native validation failed'})};
            if(validation==='unexpected')return {ok:true,json:async()=>({})};
            return {ok:true,json:async()=>({valid:true})};
        }
        if(opts.method==='POST'||opts.method==='PUT')writes++;
        throw Error('Unexpected '+url);
    }});
    await new Promise(resolve=>setImmediate(resolve));
    const get=id=>document.getElementById(id);
    assert.equal(get('remoteStatus').hidden,false);
    assert.equal(get('remoteRetry').disabled,false);
    run("newConfiguration();data.style='japanese_vfd';changed();check()");
    const snapshot=run('JSON.stringify(data)');
    assert.equal(get('validationScope').textContent,'Local check');
    reachable=true;await get('remoteRetry').click();
    assert.equal(get('remoteStatus').hidden,true);assert.equal(run('remoteConnected'),true);
    assert.equal(run('JSON.stringify(data)'),snapshot);assert.equal(run('dirty'),true);
    const save=get('commands').querySelectorAll('button').filter(b=>b.textContent==='Configuration · Remote…')[1];
    assert.equal(save.disabled,true); // New file must use Save As.
    await run('remoteValidate.click()');
    assert.equal(get('validationScope').textContent,'Native check');
    assert.equal(get('validationSummary').textContent,'Validation Passed');
    run('check(false)');assert.equal(get('validationScope').textContent,'Native check');
    run("data.glow='0.5';changed()");
    assert.equal(get('validationScope').hidden,true);
    validation='fail';await run('remoteValidate.click()');
    assert.equal(get('validationScope').textContent,'Native check');assert.equal(get('validationSummary').dataset.state,'fail');
    validation='unexpected';await run('remoteValidate.click()');
    assert.equal(get('validationSummary').textContent,'Validation unavailable');
    assert.equal(get('validationScope').hidden,true);
    reachable=false;await run('remoteValidate.click()');
    assert.equal(get('remoteStatus').hidden,false);
    assert.equal(run('remoteConnected'),false);assert.equal(get('validationSummary').dataset.state,'pending');
    reachable=true;await get('remoteRetry').click();
    assert.equal(get('remoteStatus').hidden,true);
    assert.equal(run('history.length'),2);assert.equal(writes,0);
});

test('stale file reads cannot replace a newer configuration; new files have no saved comparison baseline',async()=>{
    const {run,document,context}=setup();
    const get=id=>document.getElementById(id);
    let finish;
    get('file').files=[{name:'slow.yaml',text:()=>new Promise(resolve=>finish=resolve)}];
    const slow=get('file').onchange();
    run('newConfiguration()');finish('sensors: []\npanels: []\n');await slow;
    assert.equal(run('configSource'),'new');
    run('openComparison()');
    assert.equal(get('compareBaseline').disabled,true);
    assert.match(get('comparisonStatus').textContent,/no saved baseline/);
    get('comparisonFile').files=[{name:'reference.yaml',text:async()=> 'sensors: []\npanels: []\n'}];
    await get('comparisonFile').onchange();
    assert.match(get('comparisonSource').textContent,/reference.yaml/);
    get('comparisonDialog').close();
    context.confirm=()=>false;
    get('file').files=[{name:'local.yml',text:async()=> 'sensors: []\npanels: []\n'}];await get('file').onchange();
    assert.equal(run('configSource'),'new');
    context.confirm=()=>true;await get('file').onchange();
    assert.equal(run('configPath'),'local.yml');
    assert.equal(run('dirty'),false);run('openComparison()');
    assert.equal(get('compareBaseline').disabled,false);
    assert.match(get('comparisonSource').textContent,/Loaded \/ saved baseline/);
});

test('unloading recorded CAN exits playback but preserves an independent live monitor and the editor',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run("newConfiguration();tab='Playback';loadDump('a.dump','a.dump','local','(1) can0 123#01\\n(2) can0 123#02');playbackStart()");
    assert.equal(run('playback.active'),true);const snapshot=run('JSON.stringify(data)');
    get('dumpClear').click();
    assert.equal(run('playback.active'),false);assert.equal(get('dumpRow').hidden,true);
    assert.equal(run('dumpFrames.length'),0);assert.equal(run('playback.sources.size'),0);
    run("loadDump('b.dump','b.dump','local','can0 123#03');live.token='test-token';live.snapshot={frames:[]};liveControls()");
    get('dumpClear').click();
    assert.equal(run('live.token'),'test-token');assert.equal(run('JSON.stringify(live.snapshot)'),'{"frames":[]}');
    assert.equal(run('JSON.stringify(data)'),snapshot);
});

test('logging grid combines numeric sensor IDs, overrides, dump and snapshot IDs without modifying YAML',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data={sensors:[
        {register:'TEMP',name:'Coolant',can_id:'0x123',can_data_offset:'0',can_data_width:'1'},
        {register:'RPM',can_id:'00000123',can_data_offset:'1',can_data_width:'1'}
    ],panels:[],logging:{frames:[{can_id:'456',interval_ms:'20'}]}};
    baseline=last=JSON.stringify(data);
    loadDump('test.dump','test.dump','local','can0 123#01\\ncan0 789#02');
    live.snapshot={frames:[{id:0x777},{id:0x123}]};tab='Logging';render()`);
    assert.equal(get('loggingCount').textContent,'4 of 4 CAN IDs');
    assert.match(get('loggingRow-123').textContent,/TEMP, RPM/);
    assert.match(get('loggingRow-123').textContent,/Configured.*Dump.*Snapshot/);
    assert.equal(get('loggingEnabled-123').value,'on');
    assert.equal(get('loggingInterval-123').value,'100');
    assert.equal(get('loggingInterval-456').value,'20');
    assert.equal(run('dirty'),false);
    get('loggingSearch').value='coolant';get('loggingSearch').oninput();
    assert.equal(get('loggingCount').textContent,'1 of 4 CAN IDs');
    assert.equal(get('loggingRow-456'),null);
    get('loggingSearch').value='';get('loggingSearch').oninput();
    run("go('Logging',0,0x789)");
    assert.equal(get('loggingCount').textContent,'1 of 4 CAN IDs');
    assert.ok(get('loggingRow-789'));
    get('dumpClear').click();
    assert.equal(run('loggingState.dumpRef===dumpFrames'),true);
    assert.equal(get('loggingRow-789'),null);
});

test('logging defaults, individual toggles, intervals, reset, and undo/redo preserve explicit policy',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data={sensors:[
        {register:'A',can_id:'123',can_data_offset:'0',can_data_width:'1'},
        {register:'B',can_id:'456',can_data_offset:'0',can_data_width:'1'}
    ],panels:[],logging:{default_interval_ms:'100',frames:[{can_id:'456',interval_ms:'20'}]}};
    baseline=last=JSON.stringify(data);tab='Logging';render()`);
    const change=(id,value)=>{get(id).value=value;get(id).onchange()};
    change('loggingEnabled-123','off');
    assert.equal(run("data.logging.frames.find(f=>sensorCanId(f)===0x123).enabled"),'false');
    assert.equal(get('loggingEnabled-123').value,'off');
    assert.equal(get('loggingInterval-123').value,'100');
    change('loggingInterval-123','0');
    assert.equal(get('loggingEnabled-123').value,'off');
    assert.equal(run("data.logging.frames.find(f=>sensorCanId(f)===0x123).interval_ms"),'0');
    change('loggingEnabled-123','on');
    assert.equal(get('loggingEnabled-123').value,'on');
    assert.equal(get('loggingInterval-123').value,'0');
    assert.match(get('loggingRow-123').textContent,/Every frame/);
    const undoBefore=run('history.length');
    change('loggingInterval-123','-1');
    assert.match(get('loggingStatus').textContent,/whole number/);
    assert.equal(run('history.length'),undoBefore);
    change('loggingDefaultEnabled','off');change('loggingDefaultInterval','500');
    assert.equal(get('loggingEnabled-456').value,'on'); // explicit legacy override
    get('loggingReset-123').click();
    assert.equal(get('loggingEnabled-123').value,'off');
    assert.equal(get('loggingInterval-123').value,'500');
    get('undo').click();
    assert.equal(get('loggingEnabled-123').value,'on');
    get('redo').click();
    assert.equal(get('loggingEnabled-123').value,'off');
    change('loggingInterval-123','50'); // interval adjustment while inherited OFF
    assert.equal(run("data.logging.frames.find(f=>sensorCanId(f)===0x123).enabled"),'false');
    change('loggingDefaultEnabled','on');
    assert.equal(get('loggingEnabled-123').value,'off'); // explicit OFF is independent
    get('loggingScope').value='Off';get('loggingScope').onchange();
    assert.equal(get('loggingCount').textContent,'1 of 2 CAN IDs');
    assert.match(run('emit(data)'),/enabled: false/);
    assert.equal(run("dependencyGraph(data).issues.length"),0);
});

test('logging flags validate explicitly and dependency status reports exclusion; duplicate entries remain repairable',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run(`data={sensors:[{register:'A',can_id:'123',can_data_offset:'0',can_data_width:'1'}],
      panels:[],logging:{default_enabled:'false',frames:[
        {can_id:'456',interval_ms:'0',enabled:'false'},
        {can_id:'789',interval_ms:'30',enabled:'maybe'},
        {can_id:'0x789',interval_ms:'40'}
      ]}};
      baseline=last=JSON.stringify(data);tab='Logging';render();
      var logGraph=dependencyGraph(data)`);
    assert.equal(run('dependencyRateText(logGraph.frames.get(0x123),logGraph)'),'Off (default)');
    assert.equal(run('dependencyRateText(logGraph.frames.get(0x456),logGraph)'),'Off (override)');
    assert.ok(run("logGraph.issues.some(i=>i.code==='logging_enabled')"));
    assert.ok(run("logGraph.issues.some(i=>i.code==='duplicate_logging')"));
    assert.match(get('loggingRow-789').textContent,/Conflict/);
    const remove=get('edit').querySelectorAll('button').find(b=>b.textContent==='Remove entry 2');
    remove.click();
    assert.equal(get('loggingEnabled-789').value,'on');
    run("data.logging.default_enabled='maybe';changed();check()");
    assert.equal(get('validationSummary').dataset.state,'fail');
    assert.match(get('validationDetail').textContent,/default_enabled/);
});

test('logging grid paginates observed IDs and new overrides can explicitly exclude an unconfigured ID',()=>{
    const {run,document}=setup();
    const get=id=>document.getElementById(id);
    run("newConfiguration();live.snapshot={frames:Array.from({length:250},(_,id)=>({id}))};tab='Logging';render()");
    assert.equal(get('loggingCount').textContent,'250 of 250 CAN IDs');
    assert.equal(get('loggingGrid').querySelectorAll('tr').length,101);
    get('loggingPagination').querySelectorAll('button').find(b=>b.textContent==='Next').click();
    assert.ok(get('loggingRow-64'));
    get('newLoggingCanId').value='0x777';get('newLoggingInterval').value='25';get('newLoggingEnabled').value='off';
    get('addLoggingOverride').click();
    assert.equal(run('data.logging.frames[0].enabled'),'false');
    get('loggingSearch').value='0x777';get('loggingSearch').oninput();
    assert.equal(get('loggingCount').textContent,'1 of 251 CAN IDs');
    assert.equal(get('loggingEnabled-777').value,'off');
});
