#!/usr/bin/env python3
"""Upgrade a real published PBW to the release PBW in an isolated native emulator."""
import argparse, base64, hashlib, json, os, signal, struct, subprocess, tempfile, threading, time, uuid, zipfile
from pathlib import Path
from PIL import Image

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('platform',choices=('emery','gabbro'))
parser.add_argument('published',type=Path)
parser.add_argument('candidate',type=Path)
parser.add_argument('output',type=Path)
parser.add_argument('sdk_data',type=Path)
args=parser.parse_args()
root=Path(__file__).resolve().parents[1]
out=args.output.resolve()
out.mkdir(parents=True,exist_ok=False)
for d in ('temp','config','data/pebble-sdk'):(out/d).mkdir(parents=True)
sdk=args.sdk_data.resolve()/'pebble-sdk/SDKs'
(out/'data/pebble-sdk/SDKs').symlink_to(sdk,target_is_directory=True)
os.environ.update(TMPDIR=str(out/'temp'),XDG_CONFIG_HOME=str(out/'config'),
                  XDG_DATA_HOME=str(out/'data'),SDL_AUDIODRIVER='dummy',
                  PEBBLE_QEMU_PATH=str(sdk/'current/toolchain/bin/qemu-pebble'))
tempfile.tempdir=None
from libpebble2.services.appmessage import AppMessageService, ByteArray
from libpebble2.services.screenshot import Screenshot
from libpebble2.protocol.apps import AppRunState, AppRunStateStart, AppRunStateStop
from libpebble2.protocol.system import TimeMessage, SetUTC
from libpebble2.communication.transports.qemu.protocol import QemuBluetoothConnection
from pebble_tool.commands.emucontrol import send_data_to_qemu
from pebble_tool.commands.install import ToolAppInstaller
from pebble_tool.commands.base import PebbleCommand

def native(source,name):
    with zipfile.ZipFile(source) as bundle, zipfile.ZipFile(out/name,'w') as stripped:
        info=json.loads(bundle.read('appinfo.json'))
        for item in bundle.namelist():
            if item=='appinfo.json' or item.startswith(args.platform+'/'):
                stripped.writestr(item,bundle.read(item))
        return info
old=native(args.published,'published-native.pbw')
new=native(args.candidate,'candidate-native.pbw')
target=uuid.UUID(new['uuid'])
assert uuid.UUID(old['uuid'])==target and old['versionLabel']=='1.0.4' and new['versionLabel']=='1.0.5'
for key in ('targetPlatforms','usesPermissions','watchapp','plugin','capabilities'):
    assert old[key]==new[key],key
keys=new['messageKeys'];assert all(keys[k]==v for k,v in old['messageKeys'].items())
class Native(PebbleCommand):valid_connections={'emulator'}
watch=Native()._connect(argparse.Namespace(v=0,emulator=args.platform,sdk=None,vnc=False,sunlight=False))
service=AppMessageService(watch)
cond=threading.Condition()
display=[];fonts=[];sessions=[];ack={}
def receive(_,app,payload):
    if app!=target:return
    with cond:
        for key,dst in [('DISPLAY_PREFERENCES_RESULT',display),('FONT_RESULT',fonts)]:
            if keys[key] in payload:dst.append(bytes(payload[keys[key]]))
        if payload.get(keys['REQUEST_ACTIVITIES'],0)>=2:sessions.append(payload[keys['REQUEST_ACTIVITIES']])
        cond.notify_all()
def receipt(ok):
    def accept(packet,app):
        if app==target:
            with cond:ack[packet]=ok;cond.notify_all()
    return accept
service.register_handler('appmessage',receive)
service.register_handler('ack',receipt(True))
service.register_handler('nack',receipt(False))
def send(key,data):
    with cond:
        packet=service.send_message(target,{keys[key]:ByteArray(bytes(data))})
        assert cond.wait_for(lambda:packet in ack,10) and ack.pop(packet),key
def wait_display(value):
    with cond:assert cond.wait_for(lambda:value in display,15),'Missing exact display receipt'
def hello(start,size):
    with cond:
        def current():return next((f for f in display[start:] if len(f)==size and f[3]==1),None)
        assert cond.wait_for(current,15),(size,[len(f) for f in display[start:]])
        return current()
def start_app():
    watch.send_packet(AppRunState(data=AppRunStateStart(uuid=target)))
def stop_app():
    watch.send_packet(AppRunState(data=AppRunStateStop(uuid=target)));time.sleep(.4)
def fixed_clock():
    watch.send_packet(TimeMessage(message=SetUTC(unix_time=1793538300,utc_offset=0,tz_name='UTC')))
def shot(name):
    size=(200,228) if args.platform=='emery' else (260,260)
    pix=b''.join(Screenshot(watch).grab_image())
    Image.frombytes('RGB',size,pix).save(out/(name+'.png'))
    return hashlib.sha256(pix).hexdigest()
try:
    send_data_to_qemu(watch.transport,QemuBluetoothConnection(connected=True))
    fixed_clock()
    ToolAppInstaller(watch,str(out/'published-native.pbw'),quiet=True).install()
    seed=bytearray(hello(0,116))
    _,_,status,_=seed[:4];assert seed[:2]==bytes((4,27)) and not status
    js="""const fs=require('node:fs');const compiler=require('./src/pkjs/font-compiler');
    import('fontkitten').then(k=>{const f=compiler.compile(k.create(fs.readFileSync('./resources/fonts/RobotoCondensed-Bold.ttf')));
    console.log(JSON.stringify({id:f.id,data:Buffer.from(f.bytes).toString('base64')}));});"""
    asset=json.loads(subprocess.check_output(['node','-e',js],cwd=root,text=True))
    font=base64.b64decode(asset['data']);fid=asset['id'];revision=700
    def transfer(op,position,tail=b''):
        at=len(fonts)
        header=struct.pack('<BBBBIII',1,op,0,0,revision,fid,position)
        send('FONT_DATA',header+tail)
        with cond:assert cond.wait_for(lambda:len(fonts)>at,10)
        reply=fonts[-1]
        assert reply[:12]==header[:12],reply.hex()
        return int.from_bytes(reply[12:16],'little')
    offset=transfer(1,len(font));assert offset==0
    while offset<len(font):
        next_offset=transfer(2,offset,font[offset:offset+1024]);assert next_offset>offset
        offset=next_offset
    seed[3]=0;struct.pack_into('<I',seed,4,revision)
    changes={0:0xc2fea3,1:0x001100,2:0x005500,3:0x111233,4:0xfef1ff,
        5:0xaaaaff,6:12,7:0,8:0,10:3,11:2,12:1,13:1,14:2,15:1,16:1,
        17:0x445599,18:0xffffff,19:0x001122,20:0xffffff,21:fid,26:1}
    for field,v in changes.items():struct.pack_into('<I',seed,8+4*field,v)
    send('DISPLAY_PREFERENCES',seed);wait_display(seed);time.sleep(.5);old_pixels=shot('old-saved')
    stop_app()
    at=len(display)
    ToolAppInstaller(watch,str(out/'candidate-native.pbw'),quiet=True).install()
    migrated=hello(at,128)
    assert migrated[:4]==bytes((6,30,0,1))
    assert migrated[4:116]==seed[4:116],'1.0.4 settings changed on upgrade'
    assert struct.unpack_from('<III',migrated,116)==(1,0x1000000,0x1000000),'Unexpected decoration defaults'
    fixed_clock()
    with cond:assert cond.wait_for(lambda:bool(sessions),10),'Missing reading session'
    fixture=json.loads(subprocess.check_output(['node','scripts/native-preview-fixtures.js'],
        input=json.dumps({'now':1793538300,'session':sessions[-1],'sequence':100}),
        cwd=root,text=True))
    reading=next(frame['bytes']['COMPLICATION_DATA'] for frame in fixture['presets']
                 if frame['name']=='idle-24-light')
    send('COMPLICATION_DATA',bytes(reading))
    assert transfer(1,len(font))==len(font),'The upgraded watch no longer has the saved glyph asset'
    time.sleep(.6);new_pixels=shot('new-migrated')
    # Change only decoration colors, then restart without replaying the font.
    applied=bytearray(migrated);applied[3]=0
    struct.pack_into('<I',applied,4,revision+1)
    struct.pack_into('<III',applied,116,1,0x005555,0xaaffaa)
    send('DISPLAY_PREFERENCES',applied);wait_display(applied);time.sleep(.55);decor=shot('new-custom-decoration')
    assert decor!=new_pixels,'Decoration override did not reach the screen'
    stop_app();at=len(display);start_app()
    persisted=hello(at,128);assert persisted[4:]==applied[4:],'New settings did not persist'
    fixed_clock();time.sleep(.6);assert shot('new-restarted')==decor,'Saved-font or palette pixels did not survive restart'
    digest=lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    report={'result':'PASS','platform':args.platform,'publishedSha256':digest(args.published),
      'candidateSha256':digest(args.candidate),'existingFieldsRetained':27,'fontAssetBytes':len(font),
      'wireKeysUnchanged':len(old['messageKeys']),'newDecorationSettingsPersisted':True,
      'pixelHashes':{'before':old_pixels,'after':new_pixels,'newDecorationsAfterRestart':decor},
      'scope':'Isolated native emulator; no physical watch or live phone account.'}
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))
finally:
    try:stop_app();service.shutdown()
    finally:
        for attr in ('pypkjs_pid','qemu_pid'):
            pid=getattr(watch.transport,attr,None)
            if pid:
                try:os.kill(pid,signal.SIGTERM)
                except ProcessLookupError:pass
