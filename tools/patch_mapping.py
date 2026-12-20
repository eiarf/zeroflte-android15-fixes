#!/usr/bin/env python3
import re, subprocess, os
ROOT=os.path.expanduser('~/workspace/custom_rom/magicos8_zeroflte')
plat=open(f'{ROOT}/audit/extracted/system/etc/selinux/plat_sepolicy.cil').read()
sysext=open(f'{ROOT}/audit/extracted/system/system_ext/etc/selinux/system_ext_sepolicy.cil').read()
mapping=open(f'{ROOT}/base/los21/extracted/system_selinux/selinux/mapping/202404.cil').read()
vendor=open(f'{ROOT}/base/los21/extracted/vendor/etc/selinux/vendor_sepolicy.cil').read()
defined=set(re.findall(r'\(type ([A-Za-z0-9_]+)\)',plat+sysext))
defined|=set(re.findall(r'\(typeattribute ([A-Za-z0-9_]+)\)',plat+sysext))
# mapping entries
missing=[]
for alias,base in re.findall(r'\(typeattributeset ([A-Za-z0-9_]+_202404) \(([A-Za-z0-9_]+)\)\)',mapping):
    if base not in defined and base not in missing:
        missing.append(base)
print('missing base types in donor plat:',len(missing),missing[:50])
header=''.join(f'(type {t})\n' for t in missing)
open(f'{ROOT}/out/work/mapping_202404_patched.cil','w').write(header+mapping)
# also check vendor references to _202404 not in mapping
map_alias=set(re.findall(r'\(typeattribute ([A-Za-z0-9_]+_202404)\)',mapping))
vend_ref=set(re.findall(r'\b([A-Za-z0-9_]+_202404)\b',vendor))
print('vendor _202404 refs not in mapping:',sorted(vend_ref-map_alias)[:50],len(vend_ref-map_alias))
