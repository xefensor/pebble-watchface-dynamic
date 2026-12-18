#!/usr/bin/env python3
"""Capture both the exact native payload and the packaged phone bridge in QEMU."""
import argparse, datetime, hashlib, json, os, queue, signal, subprocess, tempfile, threading, time, uuid, zipfile
from pathlib import Path
from PIL import Image, ImageChops
ag=argparse.ArgumentParser()
ag.add_argument("platform", choices=("emery","gabbro"));ag.add_argument("pbw",type=Path);ag.add_argument("out",type=Path);ag.add_argument("sdkdata",type=Path)
ag.add_argument("--matrix",action="store_true",help="Capture all preview scenes and expanded reading modes")
ag.add_argument("--pairs",action="store_true",help="Check both activity orders across the complication and colour combinations")
ag.add_argument("--spacing",action="store_true",help="Prove the reading rail and lower shelf in matched one/two-activity scenes")
ag.add_argument("--reading-pages",choices=("baseline","candidate"),
                help="Capture actual shake navigation before/after the in-rail page markers")
ag.add_argument("--rain-labels",action="store_true",help="Capture matching current vs. future hourly readings")
ag.add_argument("--black-corners", action="store_true", help="Validate opt-in Time 2 corner pixels and Round 2 invariance")
ag.add_argument("--release-gallery",action="store_true",help="Capture the five curated, unframed Store screenshots")
ag.add_argument("--release-activities",action="store_true",help="Cover generic non-Timer activity pairs and intentionally unfit secondary values")
args=ag.parse_args()
out=args.out.resolve();out.mkdir(parents=True,exist_ok=False);home=out/"isolated"
for d in (home/"temp",home/"config",home/"data/pebble-sdk"):d.mkdir(parents=True)
sdk=args.sdkdata.resolve()/"pebble-sdk/SDKs"
(home/"data/pebble-sdk/SDKs").symlink_to(sdk,target_is_directory=True)
os.environ.update(TMPDIR=str(home/"temp"),XDG_DATA_HOME=str(home/"data"),XDG_CONFIG_HOME=str(home/"config"),SDL_AUDIODRIVER="dummy",PEBBLE_QEMU_PATH=str(sdk/"current/toolchain/bin/qemu-pebble"))
tempfile.tempdir=None
from libpebble2.services.appmessage import AppMessageService, ByteArray, Uint32, CString
from libpebble2.services.screenshot import Screenshot
from libpebble2.protocol.system import TimeMessage, SetUTC
from libpebble2.protocol.apps import AppRunState, AppRunStateStart, AppRunStateStop
from libpebble2.communication.transports.qemu.protocol import QemuContentSize,QemuTimelinePeek,QemuBluetoothConnection,QemuTimeFormat,QemuTap
from pebble_tool.commands.emucontrol import send_data_to_qemu
from pebble_tool.commands.install import ToolAppInstaller
from pebble_tool.commands.base import PebbleCommand
native=out/"native.pbw"
with zipfile.ZipFile(args.pbw) as z,zipfile.ZipFile(native,"w") as stripped:
 info=json.loads(z.read("appinfo.json"));keys=info["messageKeys"];inv={v:k for k,v in keys.items()};target=uuid.UUID(info["uuid"])
 for name in ("plugin.js","pebble-js-app.js"): (out/name).write_bytes(z.read(name))
 for name in z.namelist():
  if name=="appinfo.json" or name.startswith(args.platform+"/"): stripped.writestr(name,z.read(name))
 assert info["uuid"]=="cc1281f1-3b4d-45b5-b235-6881b1fd8fbd" and "HOURLY_RAIN_DATA" in keys
class Watch(PebbleCommand):valid_connections={'emulator'}
p=Watch()._connect(argparse.Namespace(v=0,emulator=args.platform,sdk=None,vnc=False,sunlight=False))
w,h=(200,228) if args.platform=="emery" else (260,260)
service=AppMessageService(p)
phone=subprocess.Popen(['node',str(Path(__file__).with_name('capture-stage-phone.cjs')),str(out)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
lock=threading.Lock(); txlock=threading.Lock(); lines=queue.Queue(); pending={};responses={};replies=[];notes=[];requests=0;closed=False
def write(packet):
 with lock:
  if not closed: phone.stdin.write(json.dumps(packet)+'\n');phone.stdin.flush()
def read():
 for line in phone.stdout: lines.put(json.loads(line))
threading.Thread(target=read,daemon=True).start()
def receive(t,app,payload):
 if app!=target:return
 packet={inv[v]:list(x) if isinstance(x,(bytes,bytearray)) else x for v,x in payload.items() if v in inv}
 for k in ('DISPLAY_PREFERENCES_RESULT','FONT_RESULT','REQUEST_ACTIVITIES','ACTIVITY_PRESENTED'):
  if k in packet:replies.append((k,packet[k]))
 write({'type':'native','payload':packet})
def result(t,app,ok):
 if app!=target:return
 with txlock: ident=pending.pop(t,None);notes.append(('ack' if ok else 'nack',t,ident))
 if ident is not None:write({'type':'transport','id':ident,'ok':ok})
handlers=[service.register_handler('appmessage',receive),
 service.register_handler('ack',lambda t,a:result(t,a,True)),
 service.register_handler('nack',lambda t,a:result(t,a,False))]
def pump(timeout=.025):
 try: line=lines.get(timeout=timeout)
 except queue.Empty:return
 if line['type']=='response':responses[line['id']]=line['result'];return
 if line['type']=='send':
  data={keys.get(k,int(k) if k.isdecimal() else -1):ByteArray(bytes(v)) if isinstance(v,list) else CString(v) if isinstance(v,str) else Uint32(v) for k,v in line['payload'].items()}
  assert -1 not in data,line
  with txlock:
   t=service.send_message(target,data);pending[t]=line['id']
   d=line['payload']
   notes.append(('send',t,list(d),next((v for k,v in d.items() if k=='HOURLY_RAIN_DATA' or k==str(keys['HOURLY_RAIN_DATA'])),[])))
def request(m=None,start=False):
 global requests
 requests+=1; tag=requests
 write({'type':'start' if start else 'request','id':tag,'message':m})
 until=time.monotonic()+8
 while tag not in responses and time.monotonic()<until:pump()
 assert tag in responses,(m and m.get('type'),'no phone response')
 return responses.pop(tag)
def wait(cond,seconds=12):
 until=time.monotonic()+seconds
 while not cond() and time.monotonic()<until:pump()
 return bool(cond())
def quiet(seconds):
 until=time.monotonic()+seconds
 while time.monotonic()<until:pump()
def pref(v):return bytes(v)
def collect(i=0):return [pref(r) for k,r in replies[i:] if k=='DISPLAY_PREFERENCES_RESULT' and len(r) in (60,76,92,112,116,120,128,132)]
def control(m):send_data_to_qemu(p.transport,m)
def set_time(hour=13,minute=5):
 utc=int(datetime.datetime(2026,11,1,hour,minute,tzinfo=datetime.timezone.utc).timestamp())
 p.send_packet(TimeMessage(message=SetUTC(unix_time=utc,utc_offset=0,tz_name="UTC")))
def shot(stem):
 image=Image.frombytes("RGB",(w,h),b"".join(Screenshot(p).grab_image()))
 image.save(out/(stem+".png"));return image
def fields(frame, desired, hello):
 assert frame[:4]==bytes((4,27,0,hello))
 actual=[int.from_bytes(frame[8+i*4:12+i*4],"little") for i in range(27)]
 order=['BACKGROUND_COLOR','TEXT_COLOR','ACCENT_COLOR','NIGHT_BACKGROUND_COLOR','NIGHT_TEXT_COLOR','NIGHT_ACCENT_COLOR','CLOCK_FORMAT','SHOW_STATUS','ANIMATIONS','NOTIFICATION_VIBRATION','TEXT_SIZE','APPEARANCE_MODE','MANUAL_APPEARANCE','SCREEN_SPLIT','READING_LAYOUT','HIDE_READING_TITLES','SHAKE_READINGS','LOWER_BACKGROUND_COLOR','LOWER_TEXT_COLOR','NIGHT_LOWER_BACKGROUND_COLOR','NIGHT_LOWER_TEXT_COLOR','FONT_WATCHFACE','FONT_CLOCK','FONT_DATE','FONT_READINGS','FONT_ACTIVITIES','DATE_FORMAT']
 assert actual==[int(desired[k]) for k in order],[(k,v,desired[k]) for k,v in zip(order,actual) if v!=desired[k]]
def wait_apply(desired):
 until=time.monotonic()+27
 while time.monotonic()<until:
  current=request({'type':'display_status'})
  if current.get('delivery',{}).get('applied'):
   assert current['settings']==desired
   return
  if current.get('delivery',{}).get('state')=='failed':raise AssertionError(current.get('delivery'))
  quiet(.09)
 raise AssertionError(('wait native confirm',current.get('delivery')))
def equal(a,b):return ImageChops.difference(a,b).getbbox() is None
def rain_packets():return [x[3] for x in notes if x[0]=='send' and x[3]]
def save(settings):
 result=request({'type':'save_settings','settings':settings})
 assert result['ok'] and result['settings']==settings,result
 wait_apply(settings);quiet(.28)
def tray_area():
 return (20,170 if args.platform=='emery' else 193,w-20,h-5)
cases=[]
try:
 control(QemuBluetoothConnection(connected=True));control(QemuContentSize(size=2))
 control(QemuTimeFormat(is_24_hour=True));set_time()
 ToolAppInstaller(p,str(native),quiet=True).install(); request(start=True)
 before=len(replies)
 p.send_packet(AppRunState(data=AppRunStateStop(uuid=target)));quiet(.23)
 p.send_packet(AppRunState(data=AppRunStateStart(uuid=target)))
 assert wait(lambda:any(f[3] for f in collect(before))),"initial native hello missing"
 page=request({'type':'load_settings','language':'en'});assert page.get('ok')
 initial={**page['settings'],**dict(CLOCK_FORMAT=24,ANIMATIONS=False,SHOW_STATUS=False,TEXT_SIZE=2)}
 source=Path(__file__).resolve().parents[1]
 now=int(datetime.datetime(2026,11,1,13,5,tzinfo=datetime.timezone.utc).timestamp())
 def activity(label,seq,settle=.35,mode='fixtures'):
  token=max(int(v) for key,v in replies if key=='REQUEST_ACTIVITIES' and int(v)>=2)
  fixtures=json.loads(subprocess.check_output(['node',str(source/'scripts/native-preview-fixtures.js')],
      input=json.dumps({'now':now,'session':token,'sequence':seq,'mode':mode}),cwd=source,text=True))['presets']
  preset=next(x for x in fixtures if x['name']==label)
  data=preset['bytes']
  service.send_message(target,{keys[k]:ByteArray(bytes(data[k])) for k in ('ACTIVITY_DATA','CONTEXT_STATE')});quiet(settle)
  return preset.get('viewSequence')
 normal={**initial,'SHOW_HOURLY_RAIN':True}
 save(normal);save(normal)
 assert wait(lambda:bool(rain_packets() and len(rain_packets()[-1])==14),5)
 black_corners=None
 if args.black_corners:
  assert initial['BLACK_CORNERS'] is False
  sample={**normal,'BACKGROUND_COLOR':0xffffff,'TEXT_COLOR':0,'LOWER_BACKGROUND_COLOR':0xffffaa,
          'LOWER_TEXT_COLOR':0,'SCREEN_SPLIT':True,'SHOW_HOURLY_RAIN':False}
  set_time();save(sample);off=shot('corners-off')
  save({**sample,'BLACK_CORNERS':True});on=shot('corners-on')
  runs=((0,17,1),(1,14,1),(2,12,1),(3,10,1),(4,9,1),(5,7,1),(6,6,1),(7,5,2),
        (9,4,1),(10,3,2),(12,2,2),(14,1,3))
  mask={(a,b) for y,wide,tall in runs for sx in range(wide) for sy in range(y,y+tall)
        for a in (sx,w-1-sx) for b in (sy,h-1-sy)}
  changed={(x,y) for y in range(h) for x in range(w) if off.getpixel((x,y))!=on.getpixel((x,y))}
  if args.platform=='emery':
   assert 350<len(changed)<=len(mask) and changed<=mask, len(changed)
   assert all(on.getpixel(xy)==(0,0,0) for xy in mask)
  else:
   assert not changed, 'Round 2 pixels must not change'
  before=len(replies)
  p.send_packet(AppRunState(data=AppRunStateStop(uuid=target)));quiet(.22)
  p.send_packet(AppRunState(data=AppRunStateStart(uuid=target)))
  assert wait(lambda:any(len(f)==132 and f[3] and f[128]==1 for f in collect(before))),'Corner setting not persisted'
  set_time();quiet(.4)
  assert equal(on,shot('corners-reopened'))
  save(sample);assert equal(off,shot('corners-restored'))
  save(normal);quiet(.35)
  black_corners={'defaultOff':True,'persisted':True,'changedPixels':len(changed),'restoredExactly':True}
 base=shot('idle-dynamic-default')
 activity('music-24-light',10000)
 musicbase=shot('music-dynamic-default')
 assert not equal(musicbase,base)
 activity('idle-24-light',11000)
 assert equal(base,shot('idle-before-preset'))
 pebble={**normal,'FONT_WATCHFACE':1,'FONT_CLOCK':3}
 save(pebble)
 applied=collect()[-1]
 assert [int.from_bytes(applied[8+i*4:12+i*4],'little') for i in range(21,26)]==[1,3,0,0,0]
 idle=shot('idle-pebble-os')
 assert not equal(base,idle),'preset could not change native type'
 activity('music-24-light',12000)
 music=shot('music-pebble-os')
 assert not equal(music,musicbase) and not equal(music,idle)
 activity('idle-24-light',13000)
 assert equal(idle,shot('idle-after-music'))
 activity('timer-24-light',14000)
 timer=shot('timer-pebble-os')
 assert not equal(idle,timer) and not equal(music,timer)
 activity('idle-24-light',15000)
 assert equal(idle,shot('idle-after-timer'))
 control(QemuTimelinePeek(enabled=True));quiet(.42)
 assert not equal(idle,shot('peek-pebble-os'))
 control(QemuTimelinePeek(enabled=False));quiet(.45)
 assert equal(idle,shot('idle-after-peek'))
 before=len(replies)
 p.send_packet(AppRunState(data=AppRunStateStop(uuid=target)));quiet(.22)
 p.send_packet(AppRunState(data=AppRunStateStart(uuid=target)))
 assert wait(lambda:any(f[3] for f in collect(before))),"native hello after restart missing"
 hello=next(f for f in collect(before) if f[3])
 assert [int.from_bytes(hello[8+i*4:12+i*4],'little') for i in range(21,26)]==[1,3,0,0,0]
 large={**pebble,'TEXT_SIZE':3,'CLOCK_FORMAT':12,'DATE_FORMAT':1,'APPEARANCE_MODE':2,'MANUAL_APPEARANCE':1,
        'NIGHT_BACKGROUND_COLOR':0x112233,'NIGHT_TEXT_COLOR':0xffeecc}
 save(large);shot('12h-large-dark-pebble-os')
 save({**normal,'SHOW_HOURLY_RAIN':False})
 reset=shot('original-default-restored-no-rain')
 save(normal)
 # The same phone process does not force a new transport save when role bytes
 # match, but the rain enable/clear always follows its own source path.
 assert wait(lambda:bool(rain_packets() and len(rain_packets()[-1])==14),5)
 quiet(.35)
 assert equal(base,shot('original-default-restored'))
 assert not any(e[0]=='send' and ('FONT_DATA' in e[2] or str(keys['FONT_DATA']) in e[2]) for e in notes),'unexpected font asset transfer'
 if args.matrix:
  scene_dir=out/'stages'
  scene_dir.mkdir()
  seq=16000
  for theme in ('light','dark'):
   for fmt in (12,24):
    palette={'BACKGROUND_COLOR':0xffffff,'TEXT_COLOR':0x000000,
             'NIGHT_BACKGROUND_COLOR':0x000000,'NIGHT_TEXT_COLOR':0xffffff,
             'ACCENT_COLOR':0x55aaff,'NIGHT_ACCENT_COLOR':0x55aaff}
    sample={**normal,**palette,'SHOW_HOURLY_RAIN':False,'CLOCK_FORMAT':fmt,'SHOW_NOTIFICATIONS':True,'NOTIFICATION_PREVIEW':True,
      'APPEARANCE_MODE':2,'MANUAL_APPEARANCE':int(theme=='dark')}
    save(sample)
    for scene in ('idle','music','timer','notification','notification-summary','timeline'):
     set_time()
     control(QemuTimeFormat(is_24_hour=fmt==24))
     activity(('idle' if scene=='timeline' else scene)+'-'+str(fmt)+'-'+theme,seq)
     seq+=30
     if scene=='timeline':
      control(QemuTimelinePeek(enabled=True));quiet(.42)
     image=shot('stage-'+scene+'-'+str(fmt)+'-'+theme)
     image.save(scene_dir/(scene+'-'+str(fmt)+'-'+theme+'.png'))
     if scene=='timeline':
      control(QemuTimelinePeek(enabled=False));quiet(.45)
  for layout in (1,2):
   for state in ('idle','timer','notification'):
    test={**normal,'CLOCK_FORMAT':24,'READING_LAYOUT':layout,'TEXT_SIZE':3,'DATE_FORMAT':1,
         'SCREEN_SPLIT':True,'LOWER_BACKGROUND_COLOR':0x002255,'LOWER_TEXT_COLOR':0xffffff}
    save(test);activity(state+'-24-light',seq);seq+=30
    shot('layout-'+str(layout)+'-'+state)
 pair_results=[]
 if args.pairs:
  pair_dir=out/'pairs'
  pair_dir.mkdir()
  seq=25000
  for case,split,night,upper,lower in (
      ('solid',False,False,0xffffff,0xffffff),
      ('split-day',True,False,0xffffaa,0x000055),
      ('split-night',True,True,0x000000,0x550055)):
   for layout in (0,1,2):
    profile=2 if layout!=2 else 3
    settings={**normal,'CLOCK_FORMAT':24,'DATE_FORMAT':int(case!='solid'),
        'READING_LAYOUT':layout,'SCREEN_SPLIT':split,'TEXT_SIZE':profile,'APPEARANCE_MODE':2,
        'MANUAL_APPEARANCE':int(night),'BACKGROUND_COLOR':0xffffaa if split else 0xffffff,
        'LOWER_BACKGROUND_COLOR':0x000055,'LOWER_TEXT_COLOR':0xffffff,'TEXT_COLOR':0,
        'ACCENT_COLOR':0x0055aa if split else 0x55aaff,'NIGHT_BACKGROUND_COLOR':0,
        'NIGHT_TEXT_COLOR':0xffffff,'NIGHT_LOWER_BACKGROUND_COLOR':0x550055,
        'NIGHT_LOWER_TEXT_COLOR':0xffffff,'NIGHT_ACCENT_COLOR':0xffaa00}
    save(settings)
    for pair in ('timer-media','media-timer'):
     view=activity(pair+'-light',seq,.55,'summary')
     assert wait(lambda:any(k=='ACTIVITY_PRESENTED' and len(values)==24 and
       int.from_bytes(bytes(values[8:12]),'little')==view and values[1:3]==[0,1]
       for k,values in replies),4), (case,layout,pair,'expected both activities presented')
     seq+=100
     name=f'{case}-{layout}-{pair}'
     image=shot('pair-'+name)
     image.save(pair_dir/(name+'.png'))
     expected=lambda c:((c>>16)&255,(c>>8)&255,c&255)
     assert image.getpixel((w//2,18 if args.platform=='gabbro' else 5))==expected(upper),name
     assert image.getpixel((w//2,h-(12 if args.platform=='gabbro' else 3)))==expected(lower),name
     pair_results.append({'case':case,'layout':layout,'order':pair,'dateFormat':settings['DATE_FORMAT'],
        'bothActivitiesPresented':True,'palettesVerified':True})
 spacing_results=[]
 if args.spacing:
  spacing_dir=out/'spacing'
  spacing_dir.mkdir()
  seq=29500
  for case,split,rule in (('solid',False,(85,85,85)),('split',True,(170,170,170))):
   settings={**normal,'CLOCK_FORMAT':24,'READING_LAYOUT':0,'TEXT_SIZE':2,
       'SCREEN_SPLIT':split,'BACKGROUND_COLOR':0xffffff,'TEXT_COLOR':0,
       'LOWER_BACKGROUND_COLOR':0x000055,'LOWER_TEXT_COLOR':0xffffff}
   save(settings)
   for scene,expected in (('timer-alone',[0,255]),('timer-media',[0,1])):
    view=activity(scene+'-light',seq,.55,'summary');seq+=100
    assert wait(lambda:any(k=='ACTIVITY_PRESENTED' and len(values)==24 and
        int.from_bytes(bytes(values[8:12]),'little')==view and values[1:3]==expected
        for k,values in replies),4), (case,scene,'visible roles')
    name=f'{case}-{scene}'
    image=shot('spacing-'+name)
    image.save(spacing_dir/(name+'.png'))
    x0,x1=w//5,4*w//5
    def rails(start,end,share):
     return [y for y in range(start,end) if sum(image.getpixel((x,y))==rule for x in range(x0,x1)) >= (x1-x0)*share]
    top=rails(*( (68,86) if args.platform=='gabbro' else (47,64)),.60)
    lower=rails(*( (100,132) if args.platform=='gabbro' else (78,110)),.92)
    assert top and len(lower)==1,(name,top,lower)
    background=(0,0,85) if split else (255,255,255)
    assert all(image.getpixel((x,y))==background for y in range(lower[0]+1,lower[0]+4)
               for x in range(x0,x1)), (name,'lower rail touches activity ink',lower)
    spacing_results.append({'case':case,'scene':scene,'topRail':top,'bottomRail':lower,'clearRowsBelow':3})
 page_results=[]
 if args.reading_pages:
  test={**initial,'SHOW_HOURLY_RAIN':False,'SHAKE_READINGS':True,'READING_LAYOUT':0,
        'TEXT_SIZE':2,'SCREEN_SPLIT':False,'APPEARANCE_MODE':2,'MANUAL_APPEARANCE':0,
        'BACKGROUND_COLOR':0xffffff,'TEXT_COLOR':0,'ACCENT_COLOR':0x0055aa}
  save(test);activity('idle-24-light',35000);set_time();quiet(.6)
  first_page=shot('page-one')
  color=(0,85,170);mid=w//2
  def accent_span(image):
   for y in range(50,h-40):
    xs=tuple(x-mid for x in range(mid-11,mid+12) if image.getpixel((x,y))==color)
    if xs and xs[-1]-xs[0]>=6:return list(xs)
   raise AssertionError('No accent marker in reading rail')
  page_results.append(accent_span(first_page))
  control(QemuTap(axis=QemuTap.Axis.X,direction=1));quiet(2.1)
  second_page=shot('page-two')
  page_results.append(accent_span(second_page))
  assert not equal(first_page,second_page),'shake did not switch readings'
  control(QemuTap(axis=QemuTap.Axis.X,direction=1));quiet(.75)
  assert equal(first_page,shot('page-one-return')),'second shake did not return to first pair'
  if args.reading_pages=='candidate':
   assert page_results==[list(range(-7,0)),list(range(1,8))],page_results
  else:
   assert page_results==[list(range(-10,11))]*2,page_results
  save({**test,'SHAKE_READINGS':False})
 rain_label_cases=[]
 if args.rain_labels:
  save({**normal,'TEXT_SIZE':3,'DATE_FORMAT':0,'SHOW_STATUS':False,
        'SCREEN_SPLIT':True,'LOWER_BACKGROUND_COLOR':0x002255,'LOWER_TEXT_COLOR':0xffffff})
  activity('idle-24-light',37500);set_time();quiet(.4)
  current=shot('rain-current')
  n=len(rain_packets())
  request({'type':'weatherControl','variant':'future'})
  assert wait(lambda:len(rain_packets())>n,5),'future sample did not reach watch'
  quiet(.5);future=shot('rain-future')
  y=200 if args.platform=='gabbro' else 185
  assert equal(current.crop((0,0,w,y)),future.crop((0,0,w,y))),'rain reading altered the upper layout'
  assert not equal(current,future),'future sample did not change the rain strip'
  n=len(rain_packets())
  request({'type':'weatherControl','variant':'valid'})
  assert wait(lambda:len(rain_packets())>n,5),'current sample did not return'
  quiet(.4)
  assert equal(current,shot('rain-current-restored'))
  rain_label_cases=['current', 'future with 70%', 'current restored']
 # Keep genuine motion enabled for a second, separate pass through the OS
 # overlay and activity entry/exit. Serial samples can miss short frames.
 save({**normal,'ANIMATIONS':True})
 activity('idle-24-light',40000,.6)
 motion_idle=shot('motion-idle')
 activity('music-24-light',40100,.015)
 first=shot('motion-entry-first')
 quiet(.6);motion_active=shot('motion-active')
 assert not equal(motion_idle,motion_active)
 control(QemuTimelinePeek(enabled=True));quiet(.55)
 assert not equal(motion_active,shot('motion-peek'))
 control(QemuTimelinePeek(enabled=False));quiet(.55)
 assert equal(motion_active,shot('motion-return'))
 activity('idle-24-light',40200,.55)
 assert equal(motion_idle,shot('motion-exit'))
 generic_results=[]
 if args.release_activities:
  save({**normal,'SHOW_HOURLY_RAIN':False,'APPEARANCE_MODE':2,'MANUAL_APPEARANCE':0,
        'SCREEN_SPLIT':True,'SHOW_DECORATIONS':True})
  seq=46000
  for scene,expected in (('workout-timer',[0,1]),('navigation-media',[0,1]),
      ('recording-delivery',[0,1]),('download-recording',[0,1]),('message-timer',[0,1]),
      ('paused-long-label',[0,1]),
      ('paused-long-clock',[0,255] if args.platform=='gabbro' else [0,1]),
      ('secondary-unfit-value',[0,255])):
   set_time()
   view=activity(scene+'-light',seq,.55,'summary');seq+=100
   assert wait(lambda:any(k=='ACTIVITY_PRESENTED' and len(values)==24 and
       int.from_bytes(bytes(values[8:12]),'little')==view and values[1:3]==expected
       for k,values in replies),5),(scene,'visible navigation indices')
   shot('generic-'+scene)
   generic_results.append({'scene':scene,'presentedIndices':expected})
 if args.release_gallery:
  gallery=out/'store-gallery'
  gallery.mkdir()
  seq=52000
  studio={**normal,'SHOW_HOURLY_RAIN':False,'SHOW_DECORATIONS':True,
          'APPEARANCE_MODE':2,'MANUAL_APPEARANCE':0,'SHOW_STATUS':False}
  juniper={**studio,'BACKGROUND_COLOR':0,'TEXT_COLOR':0xffffff,'ACCENT_COLOR':0xaaffaa,
           'LOWER_BACKGROUND_COLOR':0x005555,'LOWER_TEXT_COLOR':0xffffff,
           'USE_DECORATION_COLOR':True,'DECORATION_COLOR':0x55aaaa,'SCREEN_SPLIT':True}
  ember={**studio,'BACKGROUND_COLOR':0x555555,'TEXT_COLOR':0xffffff,'ACCENT_COLOR':0xffaa55,
         'LOWER_BACKGROUND_COLOR':0,'LOWER_TEXT_COLOR':0xffffff,
         'USE_DECORATION_COLOR':True,'DECORATION_COLOR':0xaaaa55,'SCREEN_SPLIT':True}
  slate={**studio,'BACKGROUND_COLOR':0xffffff,'TEXT_COLOR':0,'ACCENT_COLOR':0x0055aa,
         'LOWER_BACKGROUND_COLOR':0xaaaaaa,'LOWER_TEXT_COLOR':0,
         'USE_DECORATION_COLOR':True,'DECORATION_COLOR':0x000055,'SCREEN_SPLIT':True}
  shots=[
    ('01-juniper-four',{**juniper,'READING_LAYOUT':2},'idle-24-light','fixtures',False),
    ('02-classic-slate-timer',{**slate,'FONT_WATCHFACE':1,'FONT_CLOCK':3},
       'paused-timer-media-light','summary',False),
    ('03-modern-ember-music',{**ember,'FONT_WATCHFACE':1,'FONT_CLOCK':4},
       'media-paused-timer-light','summary',False),
    ('04-slate-rows',{**slate,'READING_LAYOUT':1,'DATE_FORMAT':1},
       'idle-24-light','fixtures',False),
    ('05-dynamic-peek',studio,'idle-24-light','fixtures',True),
  ]
  gallery_files=[]
  for name,settings,fixture,mode,peek in shots:
   save(settings)
   set_time()
   activity(fixture,seq,.45,mode);seq+=100
   if peek:control(QemuTimelinePeek(enabled=True));quiet(.55)
   image=shot('store-'+name)
   image.save(gallery/(name+'.png'))
   gallery_files.append(name+'.png')
   if peek:control(QemuTimelinePeek(enabled=False));quiet(.5)
  (gallery/'sha256.txt').write_text(''.join(hashlib.sha256((gallery/name).read_bytes()).hexdigest()+'  '+name+'\n' for name in gallery_files))
 report={'platform':args.platform,'sha256':hashlib.sha256(args.pbw.read_bytes()).hexdigest(),
   'matrix':args.matrix,'blackCorners':black_corners,'roles':[1,3,0,0,0],'defaultRestoredExactly':True,'nativePersistedOnRestart':True,
   'sameContentIdleAndMusic':True,'rainAndPeekPreserved':True,'zeroFontTransfers':True,
   'animatedEndpointsRestored':True,'entryIntermediateObserved':not equal(first,motion_idle) and not equal(first,motion_active),
   'pairCases':pair_results,'genericActivityCases':generic_results,'spacingCases':spacing_results,'readingPageAccentPixels':page_results,'rainLabelCases':rain_label_cases}
 (out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print('PASS',report,flush=True)
finally:
 (out/'transport.json').write_text(json.dumps(notes,indent=2)+'\n')
 closed=True;phone.terminate()
 try:phone.wait(timeout=3)
 except subprocess.TimeoutExpired:phone.kill();phone.wait()
 for token in handlers:service.unregister_handler(token)
 try:service.shutdown()
 finally:
  for key in ('pypkjs_pid','qemu_pid'):
   pid=getattr(p.transport,key,None)
   if pid:
    try:os.kill(pid,signal.SIGTERM)
    except ProcessLookupError:pass
