import zipfile, struct, hashlib, sys, zlib
src, dst = sys.argv[1], sys.argv[2]
zin = zipfile.ZipFile(src)
out_entries = []
patched = 0
for info in zin.infolist():
    data = zin.read(info.filename)
    if info.filename.endswith('.dex') and b'reportPmsPrepareUserDataFailed' in data:
        dex = bytearray(data)
        def u32(o): return struct.unpack_from('<I', dex, o)[0]
        def u16(o): return struct.unpack_from('<H', dex, o)[0]
        def uleb(o):
            r = 0; s = 0
            while True:
                b = dex[o]; o += 1; r |= (b & 0x7f) << s; s += 7
                if not b & 0x80: return r, o
        ss, so = u32(56), u32(60); strings = []
        for i in range(ss):
            o = u32(so + i*4); ln, o = uleb(o); end = dex.index(b'\0', o)
            strings.append(dex[o:end].decode('utf-8', 'replace'))
        ts, to = u32(64), u32(68); types = [strings[u32(to + i*4)] for i in range(ts)]
        ps, po = u32(72), u32(76); protos = [types[u32(po + i*12 + 4)] for i in range(ps)]
        ms, mo = u32(88), u32(92); methods = []
        for i in range(ms):
            o = mo + i*8
            methods.append((types[u16(o)], strings[u32(o+4)], protos[u16(o+2)]))
        cs, co = u32(96), u32(100)
        for ci in range(cs):
            o = co + ci*32; cls = types[u32(o)]; cdo = u32(o+24)
            if not cdo: continue
            p = cdo; sf, p = uleb(p); inf, p = uleb(p); dm, p = uleb(p); vm, p = uleb(p)
            for count in (sf, inf):
                idx = 0
                for _ in range(count):
                    d, p = uleb(p); idx += d; acc, p = uleb(p)
            for count in (dm, vm):
                idx = 0
                for _ in range(count):
                    d, p = uleb(p); idx += d; acc, p = uleb(p); code, p = uleb(p)
                    if code and cls == 'Lcom/android/server/pm/HwPackageManagerServiceUtils;' and methods[idx][1] == 'reportPmsPrepareUserDataFailed':
                        print('found', info.filename, cls, methods[idx], 'code@', code, 'insns', u32(code+12))
                        assert methods[idx][2] == 'V'
                        # goto/32 +71 -> return-void at insn 71; replaces 3-unit
                        # invoke-virtual exactly, alignment/try table intact
                        insns=[struct.unpack_from('<H',dex,code+16+i*2)[0] for i in range(struct.unpack_from('<I',dex,code+12)[0])]
                        assert insns[71]==0x000e and insns[0]==0x106e, insns[:3]
                        struct.pack_into('<H', dex, code+16, 0x002a)
                        struct.pack_into('<H', dex, code+18, 71)
                        struct.pack_into('<H', dex, code+20, 0)
                        patched += 1
        dex[12:32] = hashlib.sha1(bytes(dex[32:])).digest()
        struct.pack_into('<I', dex, 8, zlib.adler32(bytes(dex[12:])) & 0xffffffff)
        data = bytes(dex)
    out_entries.append((info, data))
assert patched == 1, patched
zout = zipfile.ZipFile(dst, 'w')
for info, data in out_entries:
    zi = zipfile.ZipInfo(info.filename, date_time=info.date_time)
    zi.compress_type = info.compress_type
    zi.external_attr = info.external_attr
    zout.writestr(zi, data)
zout.close()
print('PATCHED_PMS_OK', dst)
