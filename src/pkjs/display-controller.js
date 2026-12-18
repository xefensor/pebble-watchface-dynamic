'use strict';
var state=require('../common/display-state');
var assets=require('../common/font-assets');
var createFontDelivery=require('./font-delivery').create;
function create(options){
  var storage=options.storage,send=options.send,later=options.later||setTimeout,cancel=options.cancel||clearTimeout;
  // Older watches negotiate the original display format in their hello.
  var typography=null,dateFormat=null,decorations=null,decorationColors=null,blackCorners=null,installed=[];
  var fonts=createFontDelivery(storage,send,later,cancel);
  var generation=0,timer=null,attempts=0,activeRevision=null,mismatch=false,revisionPending=false,invalidated=null,confirmed=false;
  function stop(){if(timer!==null)cancel(timer);timer=null;fonts.stop();}
  function status(){var result=state.status(storage);if(result.ok&&(mismatch||revisionPending)){result.delivery.applied=false;result.delivery.pending=true;result.delivery.state='pending';}return result;}
  function retry(g){if(g!==generation||attempts>=3)return;stop();timer=later(function(){timer=null;deliver(g);},500*attempts);}
  function deliver(g,value){
    if(g!==generation||attempts>=3||!send||revisionPending)return;
    // The synchronous reconciliation already has a verified snapshot; only
    // asynchronous retries need a fresh read of shared phone settings.
    if(!value)try{value=state.read(storage);}catch(ignored){return;}
    if(!value||!value.stored||!mismatch&&state.matches(value.record.applied,value.record))return;
    ++attempts;
    if(state.hasFonts(value.record.values)&&typography===false||value.record.values.length===27&&dateFormat!==true)return;
    if(value.record.values.length===28&&decorations!==true){
      if(decorations===false){
        value.record.error='watch_save_unconfirmed';value.record.applied=null;state.commit(storage,value.record);
      }
      return;
    }
    if((value.record.values.length===30&&decorationColors!==true)||(value.record.values.length===31&&blackCorners!==true)){
      if(value.record.values.length===31?blackCorners===false:decorationColors===false){
        value.record.error='watch_save_unconfirmed';value.record.applied=null;state.commit(storage,value.record);
      }else if(value.record.values.length===31){
        // PKJS can start after the native hello. Ask again only for a setting
        // that requires v7, within the same bounded delivery retry budget.
        send({DISPLAY_PREFERENCES:1},function(){retry(g);},function(){retry(g);});
      }
      return;
    }
    var useTypography=typography===true||state.hasFonts(value.record.values)||value.record.fontChanges===true;
    var ids=assets.selected(value.record.values.slice(state.fields.length,state.fields.length+assets.fields.length)).filter(function(id){return installed.indexOf(id)<0;});
    fonts.stage(value.record.revision,ids,function(error){
      if(g!==generation)return;
      if(error){
        value.record.error=error;
        value.record.applied=null;
        state.commit(storage,value.record);
        return;
      }
      send({DISPLAY_PREFERENCES:state.encode(value.record.values,value.record.revision,0,false,useTypography,dateFormat===true,decorations===true,decorationColors===true,blackCorners===true)},
        function(){retry(g);},function(){retry(g);});
    });
  }
  function reconcile(force){
    confirmed=false;
    if(force){mismatch=true;revisionPending=true;++generation;stop();activeRevision=null;}
    var value;try{
      var old=JSON.parse(storage.getItem(state.key)||'null');
      if(old&&old.version!==2&&(old.state==='pending'||old.state==='failed')&&old.payload){
        var selected={};state.fields.concat(['NIGHT_PALETTE','USE_12_HOUR']).forEach(function(key){var n=options.keys&&options.keys[key];var input=old.payload[key]!==undefined?old.payload[key]:old.payload[n===undefined?require('../common/settings-state').names.indexOf(key):n];if(input!==undefined)selected[key]=input;});
        var migrated=require('../common/settings-state').patch(storage,selected);if(!migrated.ok)return false;
        if(options.changed)options.changed();
      }
      if(!state.hasNative(storage))return false;value=state.read(storage);
    }catch(ignored){return false;}
    if(!value)return false;
    if(force||revisionPending||value.record.revision===invalidated){
      mismatch=true;invalidated=value.record.revision;value.record.revision=state.next(value.record.revision);value.record.applied=null;value.record.error=null;
      if(!state.commit(storage,value.record)){revisionPending=true;return false;}revisionPending=false;
    }else if(!value.stored&&!state.commit(storage,value.record))return false;
    // Only skip unrelated high-frequency presentation receipts while a
    // matching result is durably stored and there is no pending recovery.
    confirmed=!mismatch&&!revisionPending&&value.stored&&value.record.error===null&&
      state.matches(value.record.applied,value.record);
    // Source traffic and duplicate ready probes must not renew the retry budget.
    if(activeRevision===value.record.revision)return true;
    value.stored=true;
    ++generation;stop();attempts=0;activeRevision=value.record.revision;deliver(generation,value);return true;
  }
  function receive(input){
    var received=state.decode(input);if(!received)return false;
    if(received.hello){
      typography=!!received.typography;dateFormat=!!received.dateFormat;decorations=!!received.decorations;decorationColors=!!received.decorationColors;blackCorners=!!received.blackCorners;
      installed=assets.selected(received.values.slice(state.fields.length,state.fields.length+assets.fields.length));
    }
    try{
      if(received.hello&&!received.status&&!state.hasNative(storage)){
        if(!state.adopt(storage,received.values))return false;
        if(options.changed)options.changed();
      }
      var value=state.read(storage);if(!value)return false;
      if(!revisionPending&&value.stored&&value.record.revision!==invalidated&&received.revision===value.record.revision&&state.equal(received.values,value.record.values)&&
          (!typography&&!value.record.fontChanges||received.typography)&&(!blackCorners||received.blackCorners)){
        if(!received.status){
          if(!mismatch&&value.record.error===null&&state.matches(value.record.applied,value.record)){
            confirmed=true;stop();return true;
          }
          installed=assets.selected(received.values.slice(state.fields.length,state.fields.length+assets.fields.length));
          value.record.applied=state.encode(received.values,received.revision,0,false,received.typography,received.dateFormat,received.decorations,received.decorationColors,received.blackCorners);value.record.error=null;
          if(!state.commit(storage,value.record)){mismatch=true;confirmed=false;return false;}
          mismatch=false;invalidated=null;confirmed=true;stop();return true;
        }
        mismatch=true;confirmed=false;value.record.applied=null;value.record.error='watch_save_unconfirmed';state.commit(storage,value.record);return false;
      }
      if(received.hello){mismatch=true;revisionPending=true;invalidated=value.record.revision;++generation;stop();activeRevision=null;reconcile(false);}
    }catch(ignored){}
    return false;
  }
  return {reconcile:reconcile,receive:receive,status:status,receiveFont:fonts.receive,confirmed:function(){return confirmed;}};
}
module.exports={create:create};
