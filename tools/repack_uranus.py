#!/usr/bin/env python3
"""Repack MagicOS donor image in-place via debugfs:
debloat aman + vendor LOS21 -> system/vendor + stub rc + prop + missing libs.
Preserves donor SELinux labels; vendor labels/uid/gid/mode copied from LOS21 image.
"""
import os, re, shutil, subprocess, sys
ROOT=os.path.expanduser('~/workspace/custom_rom/magicos8_zeroflte')
DONOR_IMG=f'{ROOT}/donor/system.img'
LOS_IMG=f'{ROOT}/base/uranus/x/vendor.img'
VENDOR_SRC=f'{ROOT}/base/uranus/extracted'
OUT=f'{ROOT}/out2'
os.makedirs(OUT,exist_ok=True)
IMG=f'{OUT}/system.img'
WORK=f'{OUT}/work'; os.makedirs(WORK,exist_ok=True)

def run(cmd,**kw):
    r=subprocess.run(cmd,capture_output=True,text=True,**kw)
    return r

# --- collect vendor metadata from LOS image ---
paths=[]
for dp,dirs,files in os.walk(VENDOR_SRC):
    for d in dirs:
        p=os.path.join(dp,d); paths.append(os.path.relpath(p,VENDOR_SRC))
    for f in files:
        p=os.path.join(dp,f); paths.append(os.path.relpath(p,VENDOR_SRC))
paths=sorted(set(paths))
print(f'vendor entries: {len(paths)}',flush=True)
cmdfile=f'{WORK}/stat.cmd'
with open(cmdfile,'w') as fh:
    for p in paths: fh.write(f'stat /{p}\n')
r=run(['debugfs','-f',cmdfile,LOS_IMG])
blocks=re.split(r'debugfs: stat ',r.stdout)[1:]
meta={}
for p,b in zip(paths,blocks):
    m=re.search(r'Type: (\S+)\s+Mode:\s+([0-7]+)',b)
    u=re.search(r'User:\s+(\d+)\s+Group:\s+(\d+)',b)
    lab=re.search(r'security\.selinux \(\d+\) = "([^"\\]+)',b)
    cap=re.search(r'security\.capability \((\d+)\)',b)
    if not m: print('NO META',p); continue
    meta[p]=dict(type=m.group(1),mode=int(m.group(2),8),uid=int(u.group(1)),gid=int(u.group(2)),
                 label=lab.group(1) if lab else 'u:object_r:vendor_file:s0',cap=bool(cap))
print(f'meta ok: {len(meta)}',flush=True)

# capability xattr values via ea_get -f
capfiles=[p for p,v in meta.items() if v['cap']]
print('capability files:',capfiles)
for p in capfiles:
    dest=f'{WORK}/cap_{p.replace("/","_")}.bin'
    run(['debugfs','-R',f'ea_get -f {dest} /{p} security.capability',LOS_IMG])
    meta[p]['capfile']=dest

# label files
labels=sorted(set(v['label'] for v in meta.values()))
labfile={}
for lab in labels:
    fn=f'{WORK}/label_{re.sub(r"[^A-Za-z0-9]","_",lab)}.bin'
    open(fn,'wb').write(lab.encode()+b'\0'); labfile[lab]=fn

# --- copy donor image ---
if not os.path.exists(IMG) or os.path.getsize(IMG)!=os.path.getsize(DONOR_IMG):
    print('copy donor image...',flush=True); shutil.copyfile(DONOR_IMG,IMG)

cmds=[]
# --- deletions: debloat list ---
debloat=[]
for line in open(f'{ROOT}/audit/debloat-safe-list.txt'):
    line=line.strip()
    if line and not line.startswith('#'): debloat.append(line)
# map debloat path to extracted source to enumerate files
def extracted_for(path):
    if path.startswith('system/'): return f'{ROOT}/audit/extracted/system/'+path[len('system/'):]
    if path.startswith('product_h/'): return f'{ROOT}/audit/extracted/product_h/'+path[len('product_h/'):]
    return None
del_files=[]; del_dirs=[]
for path in debloat:
    src=extracted_for(path)
    if src is None or not os.path.lexists(src):
        print('debloat missing in extracted:',path); continue
    if os.path.isdir(src) and not os.path.islink(src):
        for dp,dirs,files in os.walk(src):
            for f in files: del_files.append('/'+path+'/'+os.path.relpath(os.path.join(dp,f),src))
            for d in dirs:
                full=os.path.join(dp,d)
                if os.path.islink(full): del_files.append('/'+path+'/'+os.path.relpath(full,src))
                else: del_dirs.append('/'+path+'/'+os.path.relpath(full,src))
        del_dirs.append('/'+path)
    else:
        del_files.append('/'+path)
print(f'delete files={len(del_files)} dirs={len(del_dirs)}',flush=True)
for f in del_files: cmds.append(f'rm {f}')
for d in sorted(del_dirs,key=lambda x:-x.count('/')): cmds.append(f'rmdir {d}')

# stub rc files with missing binaries (manufacture/dlupserver disabled anyway; keep common but edit)
# remove manufacture rc entirely (factory only), credstore is apex-provided keep.
cmds.append('rm /system/etc/init/init.honor.os.manufacture.rc')

# --- vendor addition ---
cmds.append('rm /system/vendor')  # donor symlink -> /vendor
cmds.append('mkdir /system/vendor')
# dirs first by depth
for p in sorted(meta,key=lambda x:(x.count('/'),x)):
    v=meta[p]; dest=f'/system/vendor/{p}'; src=os.path.join(VENDOR_SRC,p)
    if v['type']=='directory':
        cmds.append(f'mkdir {dest}')
    elif v['type']=='symlink':
        cmds.append(f'symlink {dest} {os.readlink(src)}')
    elif v['type']=='regular':
        cmds.append(f'write {src} {dest}')
    else:
        print('skip type',v['type'],p); continue
    # mode with type bits
    typebits={'directory':0o040000,'regular':0o100000,'symlink':0o120000}[v['type']]
    cmds.append(f'sif {dest} mode 0{typebits|v['mode']:o}')
    cmds.append(f'sif {dest} uid {v["uid"]}')
    cmds.append(f'sif {dest} gid {v["gid"]}')
    cmds.append(f'ea_set -f {labfile[v["label"]]} {dest} security.selinux')
    if v.get('capfile'):
        cmds.append(f'ea_set -f {v["capfile"]} {dest} security.capability')
# vendor dir itself
cmds += ['sif /system/vendor mode 040755','sif /system/vendor uid 0','sif /system/vendor gid 2000',
         f'ea_set -f {labfile.get("u:object_r:vendor_file:s0", list(labfile.values())[0])} /system/vendor security.selinux']
# /vendor symlink replace empty dir
cmds.append('rmdir /vendor')
cmds.append('symlink /vendor /system/vendor')

# --- edited files: build.prop + honor common rc (stub storage_info/hwemerffu) ---
def replace_file(img_path, local_path, mode=0o100644, uid=0, gid=0, label=b'u:object_r:system_file:s0'):
    lf=f'{WORK}/label_{re.sub(r"[^A-Za-z0-9]","_",label.decode())}.bin'
    open(lf,'wb').write(label+b'\0')
    cmds.append(f'rm {img_path}')
    cmds.append(f'write {local_path} {img_path}')
    cmds.append(f'sif {img_path} mode 0{mode:o}'); cmds.append(f'sif {img_path} uid {uid}'); cmds.append(f'sif {img_path} gid {gid}')
    cmds.append(f'ea_set -f {lf} {img_path} security.selinux')

prop=open(f'{ROOT}/audit/extracted/system/build.prop').read()
prop=prop.replace('ro.product.system.device=magic','ro.product.system.device=zeroflte')
prop=prop.replace('ro.product.system.model=magic','ro.product.system.model=SM-G920F')
prop=prop.replace('ro.product.system.brand=Honor','ro.product.system.brand=samsung')
prop=prop.replace('ro.product.system.manufacturer=unknown','ro.product.system.manufacturer=samsung')
if 'ro.magicos.zeroflte' not in prop:
    prop+='\n# MagicOS 8 port zeroflte bring-up\nro.magicos.zeroflte=1\nro.debuggable=1\npersist.sys.usb.config=adb,mtp\nro.adb.secure=0\n'
open(f'{WORK}/build.prop','w').write(prop)
replace_file('/system/build.prop',f'{WORK}/build.prop')

rc=open(f'{ROOT}/audit/extracted/system/etc/init/init.honor.os.common.rc').read()
# comment out storage_info/hwemerffu services + starts
rc=re.sub(r'^service (storage_info|hwemerffu)\b.*?(?=^\S|\Z)','',rc,flags=re.M|re.S)
rc=re.sub(r'^\s*start (storage_info|hwemerffu)\s*$','',rc,flags=re.M)
open(f'{WORK}/init.honor.os.common.rc','w').write(rc)
replace_file('/system/etc/init/init.honor.os.common.rc',f'{WORK}/init.honor.os.common.rc')


# --- MagicOS-side proven patches (TEST2 Uranus base) ---
syslab2=f'{WORK}/label_system_lib_file.bin'; open(syslab2,'wb').write(b'u:object_r:system_lib_file:s0\0')
# APEX libs into system/lib+lib64 only if absent in donor (cp -n equivalent: check via debugfs ls)
existing=set()
for libdir in ['lib','lib64']:
    r=run(['debugfs','-R',f'ls /system/{libdir}',DONOR_IMG])
    for t in r.stdout.replace('(',' ').split():
        if t.endswith('.so'): existing.add((libdir,t))
added=0
for libdir in ['lib','lib64']:
    srcdir=f'{ROOT}/out2/apxlibs/{libdir}'
    for name in sorted(os.listdir(srcdir)):
        if (libdir,name) in existing: continue
        src=os.path.join(srcdir,name); dest=f'/system/{libdir}/{name}'
        cmds.append(f'write {src} {dest}')
        cmds.append(f'sif {dest} mode 0100644'); cmds.append(f'sif {dest} uid 0'); cmds.append(f'sif {dest} gid 0')
        cmds.append(f'ea_set -f {syslab2} {dest} security.selinux')
        added+=1
print(f'apex libs added: {added}',flush=True)
# efs/cpefs mount points
for d in ['/efs','/cpefs']:
    cmds.append(f'mkdir {d}')
    cmds.append(f'sif {d} mode 040755'); cmds.append(f'sif {d} uid 0'); cmds.append(f'sif {d} gid 0')
# getSPL panic guard
cmds.append('sif /system/bin/getSPL mode 0100000')
# product vndk version -> vendor sdk 31
debugfs_dump = run(['debugfs','-R',f'dump /product/etc/build.prop {WORK}/product_build.prop',DONOR_IMG])
pp=open(f'{WORK}/product_build.prop').read().replace('ro.product.vndk.version=34','ro.product.vndk.version=31')
open(f'{WORK}/product_build.prop','w').write(pp)
replace_file('/product/etc/build.prop',f'{WORK}/product_build.prop')
# rw-system.sh: bootguard + gold logcat at head
run(['debugfs','-R',f'dump /system/bin/rw-system.sh {WORK}/rw-system.sh.orig',DONOR_IMG])
orig=open(f'{WORK}/rw-system.sh.orig').read()
guard = """#!/system/bin/sh
# MagicOS zeroflte bootguard+log (TEST2)
(
  exec >>/cache/magicos_guard.log 2>&1
  n=$(cat /cache/magicos_boot_attempts 2>/dev/null || echo 0)
  n=$((n+1)); echo $n > /cache/magicos_boot_attempts
  if [ "$n" -ge 3 ]; then echo 0 > /cache/magicos_boot_attempts; setprop sys.powerctl reboot,recovery; fi
  logcat -b main,system,crash -f /data/boot_lc_main.txt -r 8192 -n 4 &
  i=0
  while [ $i -lt 24 ]; do
    sleep 5; i=$((i+1))
    if [ "$(getprop sys.boot_completed)" = "1" ]; then echo 0 > /cache/magicos_boot_attempts; exit 0; fi
  done
  setprop sys.powerctl reboot,recovery
) &
"""
body = orig.split('\n',1)[1] if orig.startswith('#!') else orig
open(f'{WORK}/rw-system.sh','w').write(guard+body)
replace_file('/system/bin/rw-system.sh',f'{WORK}/rw-system.sh',mode=0o100755)

cmdpath=f'{WORK}/repack.cmd'
open(cmdpath,'w').write('\n'.join(cmds)+'\n')
print(f'debugfs commands: {len(cmds)}',flush=True)
r=run(['debugfs','-w','-f',cmdpath,IMG])
open(f'{WORK}/repack.log','w').write(r.stdout+r.stderr)
errs=[l for l in (r.stdout+r.stderr).splitlines() if 'error' in l.lower() or 'not found' in l.lower() or 'failed' in l.lower()]
print('debugfs errors sample:',errs[:20],'total',len(errs))
print('done')
