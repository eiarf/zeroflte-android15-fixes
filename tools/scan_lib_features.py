import subprocess, glob, collections, os
files=glob.glob('audit/extracted/system/lib64/*.so')+glob.glob('audit/extracted/product_h/lib64/*.so')
feat=collections.Counter(); examples={}
for f in files:
    try: out=subprocess.run(['readelf','-n',f],capture_output=True,text=True,timeout=10).stdout
    except Exception: continue
    for line in out.splitlines():
        if 'AArch64 feature:' in line:
            v=line.split('AArch64 feature:')[1].strip()
            feat[v]+=1; examples.setdefault(v,os.path.basename(f))
print('files',len(files))
for k,c in feat.most_common(): print(c,k,'ex',examples[k])
