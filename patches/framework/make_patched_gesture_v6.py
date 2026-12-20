import zipfile,struct,hashlib,zlib
# v6: restore monitorGestureInput verbatim from healthy jar 07702f68
# (services_current_0450.jar) into v5. Original registers spy window via
# createSpyWindowGestureMonitor -> GestureMonitorSpyWindow in mInputMonitors,
# channel created by native createInputChannel and registered with dispatcher.
# v5 dummy disposed peer end, never registered.
healthy='services_current_0450.jar'; src='services_gesture_v5.jar'; dst='services_gesture_v6.jar'
def find_code(dex):
 def u32(o):return struct.unpack_from('<I',dex,o)[0]
 def u16(o):return struct.unpack_from('<H',dex,o)[0]
 def uleb(o):
  r=s=0
  while True:
   b=dex[o];o+=1;r|=(b&127)<<s;s+=7
   if not b&128:return r,o
 ss,so=u32(56),u32(60);strings=[]
 for i in range(ss):
  o=u32(so+i*4);ln,o=uleb(o);e=dex.index(b'\0',o);strings.append(dex[o:e].decode('utf8','replace'))
 ts,to=u32(64),u32(68);types=[strings[u32(to+i*4)] for i in range(ts)]
 ms,mo=u32(88),u32(92);methods=[]
 for i in range(ms):
  o=mo+i*8;methods.append((types[u16(o)],strings[u32(o+4)]))
 cs,co=u32(96),u32(100)
 for ci in range(cs):
  o=co+ci*32;cls=types[u32(o)];cdo=u32(o+24)
  if not cdo or cls!='Lcom/android/server/input/InputManagerService;':continue
  p=cdo;sf,p=uleb(p);inf,p=uleb(p);dm,p=uleb(p);vm,p=uleb(p)
  for count in (sf,inf):
   for _ in range(count):
    d,p=uleb(p);acc,p=uleb(p)
  for count in (dm,vm):
   idx=0
   for _ in range(count):
    d,p=uleb(p);idx+=d;acc,p=uleb(p);code,p=uleb(p)
    if methods[idx][1]=='monitorGestureInput' and code:
     return code
 raise SystemExit('method not found')
hdex=zipfile.ZipFile(healthy).read('classes2.dex')
hcode=find_code(hdex)
hisz=struct.unpack_from('<I',hdex,hcode+12)[0]
assert hisz==170,hisz
# code item total: header16 + insns + padding + tries*8 + handlers
htries=struct.unpack_from('<H',hdex,hcode+6)[0]
assert htries==2
total=16+hisz*2+(2 if hisz%2 else 0)+htries*8
# handler list: parse to get length
p=hcode+total
def uleb_at(dex,o):
 r=s=0
 while True:
  b=dex[o];o+=1;r|=(b&127)<<s;s+=7
  if not b&128:return r,o
size,p2=uleb_at(hdex,p)
for _ in range(size):
 sz,p2=uleb_at(hdex,p2)
 if sz>0x7fffffff: sz-=1<<32
 for _ in range(abs(sz)):
  _,p2=uleb_at(hdex,p2);_,p2=uleb_at(hdex,p2)
 _,p2=uleb_at(hdex,p2)
total=p2-hcode
print('healthy code item bytes',total)
blob=hdex[hcode:hcode+total]
zin=zipfile.ZipFile(src);entries=[];patched=[]
for info in zin.infolist():
 data=zin.read(info.filename)
 if info.filename=='classes2.dex':
  dex=bytearray(data);code=find_code(bytes(dex))
  isz=struct.unpack_from('<I',dex,code+12)[0]
  assert isz==170
  dex[code:code+total]=blob
  patched.append(code)
  dex[12:32]=hashlib.sha1(bytes(dex[32:])).digest()
  struct.pack_into('<I',dex,8,zlib.adler32(bytes(dex[12:]))&0xffffffff)
  data=bytes(dex)
 entries.append((info,data))
assert len(patched)==1
with open(dst,'wb') as f:
 central=[]
 for info,data in entries:
  name=info.filename.encode();offset=f.tell()
  crc=zlib.crc32(data)&0xffffffff;method=info.compress_type
  if method==8:
   comp=zlib.compressobj(9,zlib.DEFLATED,-15);cdata=comp.compress(data)+comp.flush()
  else:cdata=data
  extra=b''
  if method==0:
   pad=(-(offset+30+len(name)+4))%4
   extra=struct.pack('<HH',0xd935,pad)+b'\0'*pad
  y,mo,d,h,mi,s=info.date_time
  dostime=(h<<11)|(mi<<5)|(s//2);dosdate=((y-1980)<<9)|(mo<<5)|d
  f.write(struct.pack('<IHHHHHIIIHH',0x04034b50,20,0,method,dostime,dosdate,crc,len(cdata),len(data),len(name),len(extra)))
  f.write(name);f.write(extra);f.write(cdata)
  central.append((info,name,offset,crc,len(cdata),len(data),method,dostime,dosdate))
 cd_start=f.tell()
 for info,name,offset,crc,csize,usize,method,dostime,dosdate in central:
  f.write(struct.pack('<IHHHHHHIIIHHHHHII',0x02014b50,20,20,0,method,dostime,dosdate,crc,csize,usize,len(name),0,0,0,0,info.external_attr,offset))
  f.write(name)
 cd_size=f.tell()-cd_start
 f.write(struct.pack('<IHHHHIIH',0x06054b50,0,0,len(central),len(central),cd_size,cd_start,0))
print('V6_OK',patched)
