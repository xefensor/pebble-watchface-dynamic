'use strict';
// Simulator for the exact packaged phone entry points, controlled by the native
// watch harness over pipes. No phone service or account is accessed.
const fs=require('node:fs'),vm=require('node:vm'),readline=require('node:readline');
const root=process.argv[2],store=new Map(),pending=new Map(),events={};let config,id=0;
const output=value=>process.stdout.write(JSON.stringify(value)+'\n');
const storage={getItem:key=>store.get(key)??null,setItem:(key,value)=>store.set(key,String(value))};

const EPOCH=Math.floor(Date.UTC(2026,10,1,13,0,0)/1000);
const {setImmediate}=global;
class SimDate extends Date { static now(){return (EPOCH+300)*1000;} }
const source=[];
const string=text=>({shortText:{text}});
const props=[
  {instanceId:'0',properties:{category:string('weather'),item:string('location'),property:string('temperature'),index:{numericValue:{value:0}},label:string('Temperature')}},
  {instanceId:'1',properties:{category:string('weather'),item:string('location'),property:string('precipitation'),index:{numericValue:{value:0}},label:string('Chance of rain')}},
  {instanceId:'2',properties:{category:string('weather'),item:string('location'),property:string('high'),index:{numericValue:{value:0}},label:string('High')}},
  {instanceId:'3',properties:{category:string('weather'),item:string('location'),property:string('low'),index:{numericValue:{value:0}},label:string('Low')}}
];
const numeric=(value,unit)=>({numericValue:{value,unit},shortText:{text:value+unit}});
let variant='valid';
function data(spec) {
 if(spec.category==='preferences'&&spec.item==='complications')return {instances:props};
 if(spec.category==='weather'&&spec.item==='location') {
  let values=variant==='missing'?[75,null,0,83,56]:variant==='future'?[5,70,100,35,0,10]:[45,70,100,35,0,10];
  if(process.env.RAW_CHMU==='1')values=[9,...values];
  const properties={name:string('Sample place'),temperature:numeric(18,'°C'),precipitation:numeric(40,'%'),high:numeric(25,'°C'),low:numeric(8,'°C')};
  if(spec.properties?.includes('hourly_precipitation')&&variant!=='none')
   properties.hourly_precipitation={series:{start:EPOCH,stepSec:3600,numericValue:{unit:'%',values}}};
  return {pluginUuid:process.env.RAW_CHMU==='1'?'00866104-6ce5-4ae3-952f-9800f437442c':'stock',validUntilMs:(EPOCH+7200)*1000,instances:[{instanceId:'place',properties}]};
 }
 return {instances:[]};
}
function subscribeToSource(spec) {
 const active={spec,closed:false};
 source.push(active);
 setImmediate(()=>{if(!active.closed)spec.onData(data(spec));});
 return {unsubscribe(){active.closed=true;}};
}
const context={localStorage:storage,Date:SimDate,setTimeout,clearTimeout,navigator:{language:'en'},console:{log(){},error(){}}};
vm.runInNewContext(fs.readFileSync(root+'/plugin.js','utf8'),{...context,Pebble:{registerSourceHandler(){},registerConfigHandler(handler){config=handler;}}});
readline.createInterface({input:process.stdin}).on('line',line=>{
 const command=JSON.parse(line);
 if(command.type==='transport'){
  const callbacks=pending.get(command.id);pending.delete(command.id);if(callbacks)(command.ok?callbacks.ok:callbacks.fail)();return;
 }
 if(command.type==='native'){if(events.appmessage)events.appmessage({payload:command.payload});return;}
 if(command.type==='start'){
  vm.runInNewContext(fs.readFileSync(root+'/pebble-js-app.js','utf8'),{...context,Pebble:{addEventListener(name,handler){events[name]=handler;},subscribeToSource,sendAppMessage(payload,ok,fail){pending.set(++id,{ok,fail});output({type:'send',id,payload});}}});
  events.ready();output({type:'response',id:command.id,result:{ok:true}});return;
 }
 const respond=result=>output({type:'response',id:command.id,result});
 if(command.message?.type==='weatherControl') {
  variant=command.message.variant;
  for(const a of source)if(!a.closed&&a.spec.category==='weather')a.spec.onData(data(a.spec));
  respond(source.filter(a=>!a.closed&&a.spec.category==='weather').map(x=>x.spec.properties));
  return;
 }

 if(events.configmessage)events.configmessage({data:command.message,respond});else config(command.message,respond);
});
