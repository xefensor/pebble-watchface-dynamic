'use strict';

var settings=require('./settings-state');
var fonts=require('./font-assets');
var KEY='dynamic-settings-delivery-v1';
var fields=['BACKGROUND_COLOR','TEXT_COLOR','ACCENT_COLOR','NIGHT_BACKGROUND_COLOR','NIGHT_TEXT_COLOR','NIGHT_ACCENT_COLOR','CLOCK_FORMAT','SHOW_STATUS','ANIMATIONS','NOTIFICATION_VIBRATION','TEXT_SIZE','APPEARANCE_MODE','MANUAL_APPEARANCE','SCREEN_SPLIT','READING_LAYOUT','HIDE_READING_TITLES','SHAKE_READINGS','LOWER_BACKGROUND_COLOR','LOWER_TEXT_COLOR','NIGHT_LOWER_BACKGROUND_COLOR','NIGHT_LOWER_TEXT_COLOR'];
function equal(a,b){return JSON.stringify(a)===JSON.stringify(b);}
var AUTO_DECORATION=0x1000000;
var allFields=fields.concat(fonts.fields,['DATE_FORMAT','SHOW_DECORATIONS','DECORATION_COLOR','NIGHT_DECORATION_COLOR','BLACK_CORNERS']);
function hasFonts(v){return v.slice(21,26).some(Boolean);}
function canonical(v){if(v.length===31&&!v[30])v=v.slice(0,30);if(v.length===30&&v[28]===AUTO_DECORATION&&v[29]===AUTO_DECORATION)v=v.slice(0,28);if(v.length===28&&v[27]===1)v=v.slice(0,27);if(v.length===27&&!v[26])v=v.slice(0,26);return v.length===26&&!hasFonts(v)?v.slice(0,21):v;}
function values(value){return canonical(allFields.map(function(key,i){
  if(i===28||i===29)return value[(i===29?'NIGHT_':'')+'USE_DECORATION_COLOR']?Number(value[key]||0):AUTO_DECORATION;
  if(i===27)return Number(value[key]!==false&&value[key]!==0);
  return Number(value[key]||0);
}));}
function valid(v){return Array.isArray(v)&&(v.length===13||v.length===21||v.length===26||v.length===27||v.length===28||v.length===30||v.length===31)&&v.every(function(n,i){
  if(i===28||i===29)return Number.isInteger(n)&&n>=0&&n<=AUTO_DECORATION;
  if(i===26||i===27||i===30)return n===0||n===1;
  if(i>=21)return fonts.allowed(n,allFields[i]);
  return Number.isInteger(n)&&n>=0&&(i<6||i>=17?n<=0xffffff:i===6?[0,12,24].indexOf(n)>=0:i===9||i===11||i===14?n<=2:i===10?n<=3:n<=1);
});}
function put(b,at,n){for(var i=0;i<4;i++)b[at+i]=(n>>>(8*i))&255;}
function get(b,at){return (b[at]|b[at+1]<<8|b[at+2]<<16|b[at+3]<<24)>>>0;}
function encode(v,revision,status,hello,typography,dateFormat,decorations,decorationColors,blackCorners){
  if(blackCorners)decorationColors=true;
  if((typography||dateFormat||decorations||decorationColors)&&v.length===21)v=v.concat([0,0,0,0,0]);
  if((dateFormat||decorations||decorationColors)&&v.length===26)v=v.concat(0);
  if((decorations||decorationColors)&&v.length===27)v=v.concat(1);
  if(decorationColors&&v.length===28)v=v.concat(AUTO_DECORATION,AUTO_DECORATION);
  if(blackCorners&&v.length===30)v=v.concat(0);
  var b=[v.length===13?1:v.length===21?2:v.length===26?3:v.length===27?4:v.length===28?5:v.length===30?6:7,v.length,status||0,hello?1:0];
  put(b,4,revision);v.forEach(function(n,i){put(b,8+4*i,n);});return b;
}
function decode(input){
  if(!input||[60,92,112,116,120,128,132].indexOf(input.length)<0)return null;
  var b=Array.prototype.slice.call(input);
  var counts=[0,13,21,26,27,28,30,31];
  if(!b.every(function(n){return Number.isInteger(n)&&n>=0&&n<=255;})||!counts[b[0]]||
      b[1]!==counts[b[0]]||b.length!==8+4*b[1]||b[2]>1||b[3]>1)return null;
  var v=allFields.slice(0,b[1]).map(function(_,i){return get(b,8+4*i);});
  if(!valid(v))return null;
  var result={values:canonical(v),revision:get(b,4),status:b[2],hello:b[3]===1};
  if(b[0]>=3)result.typography=true;
  if(b[0]>=4)result.dateFormat=true;
  if(b[0]>=5)result.decorations=true;
  if(b[0]>=6)result.decorationColors=true;
  if(b[0]>=7)result.blackCorners=true;
  return result;
}
function next(n){return ((n+1)>>>0)||1;}
function matches(receipt,record){var r=decode(receipt);return !!r&&!r.status&&r.revision===record.revision&&equal(r.values,record.values);}
function read(storage){
  var desired=settings.read(storage);if(!desired)return null;
  var v=values(desired),record;
  try{record=JSON.parse(storage.getItem(KEY));}catch(ignored){}
  var healthy=!!record&&record.version===2&&Number.isInteger(record.revision)&&record.revision>0&&record.revision<=0xffffffff&&valid(record.values)&&
    (record.applied===null||!!decode(record.applied))&&(record.error===null||typeof record.error==='string');
  if(!healthy)record={version:2,revision:1,values:v,applied:null,error:null,fontChanges:hasFonts(v)};
  var stored=healthy&&equal(record.values,v);
  if(!equal(record.values,v))record={version:2,revision:next(record.revision),values:v,
    applied:null,error:null,fontChanges:record.fontChanges===true||hasFonts(record.values)||hasFonts(v)};
  return {settings:desired,record:record,stored:stored};
}
function commit(storage,record){try{var text=JSON.stringify(record);storage.setItem(KEY,text);return storage.getItem(KEY)===text;}catch(ignored){return false;}}
function status(storage){
  try{var state=read(storage);if(!state)return {ok:false};
    var applied=state.stored&&matches(state.record.applied,state.record);
    return {ok:true,settings:state.settings,delivery:{applied:applied,pending:!applied,error:state.record.error,state:applied?'saved':!hasNative(storage)?'none':state.record.error?'failed':'pending'}};
  }catch(ignored){return {ok:false};}
}
function hasNative(storage){
  var raw=JSON.parse(storage.getItem('clay-settings')||'{}');
  return allFields.concat(['USE_DECORATION_COLOR','NIGHT_USE_DECORATION_COLOR','NIGHT_PALETTE','USE_12_HOUR']).some(function(key){return raw[key]!==undefined||raw[10000+settings.names.indexOf(key)]!==undefined||raw[settings.names.indexOf(key)]!==undefined;});
}
function adopt(storage,v){
  var current=settings.read(storage);if(!current)return false;
  allFields.slice(0,v.length).forEach(function(key,i){
    if(i===28||i===29){
      var mode=(i===29?'NIGHT_':'')+'USE_DECORATION_COLOR';
      current[mode]=v[i]!==AUTO_DECORATION;
      if(current[mode])current[key]=v[i];
    }else current[key]=typeof settings.defaults[key]==='boolean'?!!v[i]:v[i];
  });
  current.NIGHT_PALETTE=current.APPEARANCE_MODE===1;
  return settings.save(storage,current).ok;
}
module.exports={key:KEY,fields:fields,values:values,valid:valid,hasFonts:hasFonts,equal:equal,encode:encode,decode:decode,next:next,matches:matches,read:read,commit:commit,status:status,hasNative:hasNative,adopt:adopt,put:put,get:get};
