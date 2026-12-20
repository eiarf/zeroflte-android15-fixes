#!/usr/bin/env python3
"""Static audit donor MysticGSI zip: struktur, image type, isi system image bila ext4.
Jalan di VM Linux. Tidak mengubah donor."""
import os, struct, sys, zipfile, collections
ZIP=os.path.expanduser("~/workspace/custom_rom/magicos8_zeroflte/donor/Magicos-ADT-AN00-14-eng.root.20240913.165115-AB-20250106-MysticGSI.zip")
z=zipfile.ZipFile(ZIP)
print("zip entries:")
for i in z.infolist():
    print(f"  {i.filename}  {i.file_size} bytes  compressed {i.compress_size}  method {i.compress_type}")
    with z.open(i) as f: head=f.read(4096)
    print("   head:",head[:64])
    # ext4 magic at 1080, erofs magic at 1024, sparse magic 0xed26ff3a
    if len(head)>1082 and head[1080:1082]==b'\x53\xef': print("   TYPE ext4")
    if len(head)>1028 and head[1024:1028]==b'\xe2\xe1\xf5\xe0': print("   TYPE erofs")
    if head[:4]==bytes.fromhex('3aff26ed'): print("   TYPE android sparse")
