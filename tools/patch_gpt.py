#!/usr/bin/env python3
import struct, zlib
SS=4096
new={15:(45824,2345823),16:(2345824,2397023),17:(2397024,2408543),18:(2408544,7809023)}
def patch_entries(entries):
    e=bytearray(entries)
    for idx,(first,last) in new.items():
        off=(idx-1)*128
        struct.pack_into('<QQ',e,off+32,first,last)
        name=e[off+56:off+128].decode('utf-16le').rstrip('\0')
        print(idx,name,first,last,(last-first+1)*SS)
    return bytes(e)
def patch_header(hdr, entries):
    h=bytearray(hdr[:92])
    struct.pack_into('<I',h,16,0)  # crc zero
    struct.pack_into('<I',h,88,zlib.crc32(entries)&0xffffffff)
    struct.pack_into('<I',h,16,zlib.crc32(bytes(h))&0xffffffff)
    return bytes(h)+hdr[92:]

prim=open('/tmp/gpt-sda.bin','rb').read()
entries=patch_entries(prim[2*SS:2*SS+128*128])
header=patch_header(prim[SS:2*SS],entries)
out=bytearray(prim[:6*SS])
out[SS:2*SS]=header
out[2*SS:2*SS+len(entries)]=entries
open('/tmp/gpt-primary-new.bin','wb').write(out)
print('primary written',len(out))

tail=open('/tmp/gpt-tail.bin','rb').read(); base=7809000
b_entries_off=(7810043-base)*SS
b_header_off=(7810047-base)*SS
b_entries=patch_entries(tail[b_entries_off:b_entries_off+128*128])
b_header=patch_header(tail[b_header_off:b_header_off+SS],b_entries)
open('/tmp/gpt-backup-entries-new.bin','wb').write(b_entries)
open('/tmp/gpt-backup-header-new.bin','wb').write(b_header)
print('backup written')
# verify crc
for name,h,e in [('primary',header,entries),('backup',b_header,b_entries)]:
    hcrc,=struct.unpack_from('<I',h,16); ecrc,=struct.unpack_from('<I',h,88)
    hh=bytearray(h[:92]); struct.pack_into('<I',hh,16,0)
    print(name,'header_crc_ok',hcrc==(zlib.crc32(bytes(hh))&0xffffffff),'entries_crc_ok',ecrc==(zlib.crc32(e)&0xffffffff))
