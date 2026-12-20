#!/usr/bin/env python3
"""Sim FENCE FIX5: model cermin interpose Fence::unflatten
delta orig-missing (vendor parse tanpa orig, forward
-38; resolve libui NOLOAD -> RTLD_NEXT) + assert
source/ELF/diff-vs-fix4/hash + sim fix4 124 (+fix3 164). Model fd ownership eksplisit: fd array =
token pemilik tunggal; steal memindah token ke this[1]
tanpa dup/close; dtor vendor model close tepat 1x."""
import difflib, hashlib, pathlib, re, struct, subprocess, sys
HERE = pathlib.Path(__file__).parent
LOGS = HERE.parent
N = 0
def ck(cond, msg):
    global N; N += 1
    if not cond: print("FAIL", msg); sys.exit(1)

class Token:
    """Satu fd, satu pemilik: 'array' -> 'fence' -> 'closed'."""
    def __init__(self, fd): self.fd = fd; self.owner = "array"
    def __repr__(self): return f"Token({self.fd},{self.owner})"

class Shim:
    # libui: dlopen NOLOAD+dlsym ok | next: libui gagal,
    # RTLD_NEXT ok | libui_self_next: handle=shim, next ok
    # missing: keduanya NULL | self: keduanya shim
    def __init__(self, orig="libui"):
        self.orig_kind = orig
        self.orig_state = 0         # 0 untried, 1 resolved
        self.orig_fn = None
        self.orig_src = 0           # 0 none 1 libui 2 next
        self.orig_logs = 0
        self.vendor_logs = 0
        self.forward_logs = 0
        self.forward_calls = []
        self.dup_calls = 0
        self.close_calls = []
    def resolve(self):
        if not self.orig_state:
            self.orig_state = 1
            self.orig_logs += 1        # provenance sekali
            if self.orig_kind == "libui":
                self.orig_fn, self.orig_src = "orig_fn", 1
            elif self.orig_kind in ("next", "libui_self_next"):
                self.orig_fn, self.orig_src = "orig_fn", 2
            else:                      # missing | self
                self.orig_fn, self.orig_src = None, 0
        return self.orig_fn

def fence_unflatten(sh, this, st):
    """st: dict buf(list word), buf_off, size, fds(list Token),
    fds_off, fd_count. Cermin persis blok C fix5:
    diskriminator+vendor SEBELUM cek orig."""
    fn = sh.resolve()
    vendor = (this is not None and this[1] == -1
              and (this[0] & 0xffffffff) <= 0x10000)
    if vendor:
        if st["size"] < 4:
            ret = -12                   # tanpa advance
        else:
            num_fds = st["buf"][st["buf_off"] // 4] & 0xffffffff
            st["buf_off"] += 4          # advance SEBELUM validasi
            st["size"] -= 4
            if num_fds > 1:
                ret = -22
            elif st["fd_count"] < num_fds:
                ret = -12
            else:
                if num_fds == 1:        # STEAL, nol dup/close
                    tok = st["fds"][st["fds_off"]]
                    this[1] = tok
                    tok.owner = "fence"
                    st["fds_off"] += 1
                    st["fd_count"] -= 1
                ret = 0
        if sh.vendor_logs < 16: sh.vendor_logs += 1
        return ret
    if fn is None:                      # forward fail-closed -38
        if sh.forward_logs < 16: sh.forward_logs += 1
        return -38
    # forward orig: argumen utuh, snapshot di orig
    sh.forward_calls.append((this, st["buf_off"], st["size"],
                             st["fds_off"], st["fd_count"],
                             list(this) if this is not None else None))
    if sh.forward_logs < 16: sh.forward_logs += 1
    return -12345                       # sentinel ret orig

def dtor_vendor(sh, this):
    """Dtor sp vendor: close fd+4 tepat sekali bila != -1."""
    if this[1] != -1:
        tok = this[1]
        sh.close_calls.append(tok)
        tok.owner = "closed"
        this[1] = -1

def state(words, size=None, fds=(), fd_count=None):
    return dict(buf=list(words), buf_off=0,
                size=len(words) * 4 if size is None else size,
                fds=list(fds), fds_off=0,
                fd_count=len(fds) if fd_count is None else fd_count)

# ---- positif numFds0 (tuple F2: fence NULL)
sh = Shim(); this = [1, -1]; st = state([0] + [0xaa] * 7, fd_count=0)
ck(fence_unflatten(sh, this, st) == 0, "F2 numFds0 ret0")
ck(this == [1, -1], "F2 fd tetap -1, count utuh")
ck(st["buf_off"] == 4 and st["size"] == 28, "F2 advance buf/size 4")
ck(st["fds_off"] == 0 and st["fd_count"] == 0, "F2 fdCount utuh")
ck(sh.vendor_logs == 1 and sh.forward_logs == 0 and sh.orig_logs == 1,
   "F2 log vendor1 forward0 orig1")
# numFds0 dengan fd array berisi: tidak dikonsumsi
sh = Shim(); toks = [Token(41), Token(42)]
this = [1, -1]; st = state([0], fds=toks)
ck(fence_unflatten(sh, this, st) == 0 and st["fds_off"] == 0
   and st["fd_count"] == 2 and all(t.owner == "array" for t in toks),
   "numFds0 fd array utuh")
# ---- positif numFds1 STEAL + ownership
sh = Shim(); tok = Token(57); this = [1, -1]
st = state([1, 0xbb], fds=[tok])
ck(fence_unflatten(sh, this, st) == 0, "numFds1 ret0")
ck(this[0] == 1 and this[1] is tok and tok.owner == "fence",
   "steal token ke this[1], count utuh")
ck(st["buf_off"] == 4 and st["size"] == 4, "numFds1 advance 4")
ck(st["fds_off"] == 1 and st["fd_count"] == 0, "konsumsi fds/fdCount 1")
ck(sh.dup_calls == 0 and sh.close_calls == [], "nol dup/close saat steal")
dtor_vendor(sh, this)
ck(sh.close_calls == [tok] and tok.owner == "closed" and this[1] == -1,
   "dtor close tepat 1x")
dtor_vendor(sh, this)
ck(len(sh.close_calls) == 1, "dtor kedua nol close (satu pemilik)")
# steal hanya token pertama, sisa array utuh
sh = Shim(); t1, t2 = Token(60), Token(61); this = [1, -1]
st = state([1], fds=[t1, t2])
ck(fence_unflatten(sh, this, st) == 0 and this[1] is t1
   and t2.owner == "array" and st["fd_count"] == 1, "steal token[0] saja")
# diskriminator vendor [0,-1]/[3,-1]/boundary 0x10000 parse
for cnt in (0, 3, 0x10000):
    sh = Shim(); this = [cnt, -1]; st = state([0], fd_count=0)
    ck(fence_unflatten(sh, this, st) == 0 and this == [cnt, -1]
       and not sh.forward_calls, f"vendor [{cnt},-1] parse")
# ---- negatif vendor: error exact + advance exact
for sz in (0, 1, 3):
    sh = Shim(); this = [1, -1]; st = state([], size=sz, fd_count=0)
    ck(fence_unflatten(sh, this, st) == -12, f"size{sz} -> -12")
    ck(st["buf_off"] == 0 and st["size"] == sz and this == [1, -1],
       f"size{sz} tanpa advance/ubah this")
for num in (2, 3, 0xffffffff):
    sh = Shim(); tok = Token(70); this = [1, -1]
    st = state([num, 0xcc], fds=[tok])
    ck(fence_unflatten(sh, this, st) == -22, f"numFds{num:#x} -> -22")
    ck(st["buf_off"] == 4 and st["size"] == 4,
       f"numFds{num:#x} advance sebelum -22")
    ck(this == [1, -1] and tok.owner == "array"
       and st["fds_off"] == 0 and st["fd_count"] == 1,
       f"numFds{num:#x} fd tidak dikonsumsi")
# numFds2 + fdCount0: -22 duluan (urutan replika)
sh = Shim(); this = [1, -1]; st = state([2], fd_count=0)
ck(fence_unflatten(sh, this, st) == -22, "numFds2/fdCount0 -> -22 urutan")
# fdCount0 + numFds1 -> -12 sesudah advance, this utuh
sh = Shim(); this = [1, -1]; st = state([1, 0xdd], fd_count=0)
ck(fence_unflatten(sh, this, st) == -12, "fdCount0 numFds1 -> -12")
ck(st["buf_off"] == 4 and st["size"] == 4 and this == [1, -1]
   and st["fds_off"] == 0 and st["fd_count"] == 0,
   "fdCount -12 advance, nol konsumsi")
# ---- forward utuh: donor, boundary atas, fd!=-1, NULL
for this, tag in [([0xf1234000, 1, -1], "donor [vptr,1,-1]"),
                  ([0xf1234000, -1, -1], "donor count-1 vptr besar"),
                  ([0x10001, -1], "count 0x10001 di atas batas"),
                  ([1, 42], "vendor fd!=-1 reuse"),
                  ([0, 7], "vendor [0,fd]"),
                  (None, "this NULL")]:
    sh = Shim(); tok = Token(80)
    st = state([1, 0xee], fds=[tok])
    before = (st["buf_off"], st["size"], st["fds_off"], st["fd_count"],
              list(this) if this is not None else None)
    ret = fence_unflatten(sh, this, st)
    ck(ret == -12345, f"forward {tag} ret orig utuh")
    ck(len(sh.forward_calls) == 1
       and sh.forward_calls[0][1:] == before,
       f"forward {tag} argumen utuh di orig")
    ck((st["buf_off"], st["size"], st["fds_off"], st["fd_count"])
       == before[:4] and tok.owner == "array",
       f"forward {tag} shim nol mutasi")
    ck(sh.forward_logs == 1 and sh.vendor_logs == 0,
       f"forward {tag} cap forward saja")
# ---- cap terpisah: forward ramai tidak habiskan bukti vendor
sh = Shim()
for _ in range(20):
    fence_unflatten(sh, [0xf1234000, 1, -1], state([0], fd_count=0))
ck(sh.forward_logs == 16 and sh.vendor_logs == 0, "cap forward 16")
this = [1, -1]
ck(fence_unflatten(sh, this, state([0], fd_count=0)) == 0
   and sh.vendor_logs == 1, "vendor tetap log sesudah forward cap habis")
for _ in range(20):
    fence_unflatten(sh, [1, -1], state([0], fd_count=0))
ck(sh.vendor_logs == 16 and sh.forward_logs == 16, "cap vendor 16 terpisah")
ck(sh.orig_logs == 1, "dladdr orig sekali walau 41 panggilan")
# parse jalan di luar cap log (panggilan ke-21 vendor tetap steal)
tok = Token(90); this = [1, -1]; st = state([1], fds=[tok])
ck(fence_unflatten(sh, this, st) == 0 and this[1] is tok
   and sh.vendor_logs == 16, "steal jalan luar cap log")
# ---- resolve source: libui / fallback next / self-guard
for kind, src_want in [("libui", 1), ("next", 2),
                       ("libui_self_next", 2),
                       ("missing", 0), ("self", 0)]:
    sh = Shim(orig=kind)
    fence_unflatten(sh, [1, -1], state([0], fd_count=0))
    ck(sh.orig_src == src_want and sh.orig_logs == 1,
       f"resolve {kind} src={src_want} log sekali")
    fence_unflatten(sh, [1, -1], state([0], fd_count=0))
    ck(sh.orig_logs == 1, f"resolve {kind} cache, provenance sekali")
# forward jalan via fallback RTLD_NEXT (libui gagal/self)
for kind in ("next", "libui_self_next"):
    sh = Shim(orig=kind); this = [0xf1234000, 1, -1]
    st = state([1], fds=[Token(81)])
    ck(fence_unflatten(sh, this, st) == -12345
       and len(sh.forward_calls) == 1,
       f"forward via fallback {kind}")
# ---- ORIG-MISSING (raw F2 fix4): vendor ret0, forward -38
for kind in ("missing", "self"):
    # vendor numFds0 tuple F2 persis: ret0 bukan -38
    sh = Shim(orig=kind); this = [1, -1]
    st = state([0] + [0xaa] * 7, fd_count=0)
    ck(fence_unflatten(sh, this, st) == 0,
       f"orig {kind} vendor F2 numFds0 ret0")
    ck(this == [1, -1] and st["buf_off"] == 4 and st["size"] == 28
       and st["fd_count"] == 0 and not sh.forward_calls,
       f"orig {kind} vendor advance4 fd-1 nol forward")
    ck(sh.vendor_logs == 1 and sh.forward_logs == 0,
       f"orig {kind} vendor log cap vendor saja")
    # vendor numFds1 STEAL tanpa orig + ownership dtor 1x
    tok = Token(57); this = [1, -1]; st = state([1, 0xbb], fds=[tok])
    ck(fence_unflatten(sh, this, st) == 0 and this[1] is tok
       and tok.owner == "fence" and st["fds_off"] == 1
       and st["fd_count"] == 0 and sh.dup_calls == 0
       and sh.close_calls == [],
       f"orig {kind} vendor numFds1 steal ret0")
    dtor_vendor(sh, this)
    ck(sh.close_calls == [tok] and tok.owner == "closed",
       f"orig {kind} dtor close tepat 1x")
    # vendor negatif exact tanpa orig
    this = [1, -1]; st = state([], size=3, fd_count=0)
    ck(fence_unflatten(sh, this, st) == -12 and st["buf_off"] == 0,
       f"orig {kind} vendor size3 -12 tanpa advance")
    this = [1, -1]; st = state([2], fd_count=0)
    ck(fence_unflatten(sh, this, st) == -22 and st["buf_off"] == 4,
       f"orig {kind} vendor numFds2 -22 sesudah advance")
    this = [1, -1]; st = state([1], fd_count=0)
    ck(fence_unflatten(sh, this, st) == -12 and st["buf_off"] == 4,
       f"orig {kind} vendor fdCount0 -12 sesudah advance")
    # non-vendor: forward fail-closed -38, nol sentuh
    for this in ([0xf1234000, 1, -1], [1, 42], [0x10001, -1], None):
        tok = Token(99); st = state([1], fds=[tok])
        snap = list(this) if this is not None else None
        ck(fence_unflatten(sh, this, st) == -38,
           f"orig {kind} forward this={snap} -> -38")
        ck(this == snap and st["buf_off"] == 0 and st["size"] == 4
           and st["fds_off"] == 0 and st["fd_count"] == 1
           and tok.owner == "array" and not sh.forward_calls,
           f"orig {kind} forward nol mutasi/forward")
    ck(sh.orig_logs == 1, f"orig {kind} provenance log sekali")
# cap: banjir forward -38 tidak habiskan cap vendor
sh = Shim(orig="missing")
for _ in range(20):
    ck(fence_unflatten(sh, [0xf1234000, 1, -1],
                       state([0], fd_count=0)) == -38,
       "orig missing forward banjir -38")
ck(sh.forward_logs == 16 and sh.vendor_logs == 0,
   "cap forward fail-closed 16")
this = [1, -1]
ck(fence_unflatten(sh, this, state([0], fd_count=0)) == 0
   and sh.vendor_logs == 1,
   "vendor ret0+log sesudah cap forward habis")

# ---- source asserts
src = (HERE / "libgbs_fence_fix5.c").read_text()
fix4_src = (LOGS / "bq_fence_fix4_20261219/libgbs_fence_fix4.c").read_text()
blk = src[src.index("FENCE FIX5: Fence::unflatten interpose"):]
for pat, msg in [
 (r'__asm__\("_ZN7android5Fence9unflattenERPKvRjRPKiS4_"\)', "export mangled"),
 (r'visibility\("default"\)', "default visibility"),
 (r"vendor = self && \(\(const int \*\)self\)\[1\] == -1 &&\s*\n\s*\(unsigned\)\(\(const int \*\)self\)\[0\] <= 0x10000u;",
  "diskriminator exact QA s3"),
 (r"\(\(int \*\)self\)\[1\] = \(\*fds\)\[0\]; /\* STEAL \*/", "steal this[1]"),
 (r'dlopen\("libui\.so", RTLD_NOW \| RTLD_NOLOAD\)',
  "dlopen libui NOLOAD"),
 (r"dlsym\(\s*\n\s*libui_handle,", "dlsym handle libui"),
 (r"dlsym\(\s*\n\s*RTLD_NEXT,", "fallback RTLD_NEXT"),
 (r"src=%s handle=%p path=%s", "log provenance src/handle/path"),
 (r"libui_handle.*rtld_next|\"libui_handle\" : \"rtld_next\"",
  "log src libui_handle/rtld_next"),
 (r"err_libui=%s err_next=%s", "log err dua tahap"),
 (r"vendor_parse=1 forward_fail_closed=1", "log orig-missing mode"),
 (r"orig_missing=%d", "log vendor orig_missing"),
 (r"dladdr\(\(const void \*\)fn, &info\)", "dladdr orig"),
 (r"g_fence_vendor_logs", "cap vendor"),
 (r"g_fence_forward_logs", "cap forward terpisah"),
 (r"ret = fn\(self, buffer, size, fds, fd_count\);", "forward argumen utuh"),
 (r"caller_off=%#x", "log caller_off"),
 (r"numFds=%u", "log numFds"),
 (r"ownership=steal", "log ownership steal"),
 (r"FENCE\.orig dladdr=%d src=%s handle=%p path=%s", "log dladdr src/path"),
 (r"orig_missing=1 fail_closed=1", "log forward fail-closed -38"),
 (r"cow=1 parcel_writes=0", "fix3 COW utuh"),
]:
    ck(re.search(pat, src), msg)
ck(blk.index('dlopen("libui.so"') < blk.index("libui_handle,")
   < blk.index("RTLD_NEXT,"), "urutan resolve libui->handle->next")
ck(blk.index("vendor = self &&") < blk.index("if (vendor) {")
   < blk.index("if (!fn) {", blk.index("if (vendor) {"))
   < blk.index("ret = fn(self, buffer, size, fds, fd_count);"),
   "urutan diskriminator<vendor<!fn<forward")
ck(blk.count("orig==shim") == 2, "guard orig==shim dua jalur")
ck(not re.search(r"\b(dup|close|dup2|fcntl)\s*\(", src),
   "NOL dup/close/fcntl di seluruh source")
seq_pat = ["*size < 4u", "ret = -12",
           "num_fds = *(const unsigned *)*buffer",
           "*buffer = (const char *)*buffer + 4", "*size -= 4u",
           "num_fds > 1u", "ret = -22", "*fd_count < num_fds",
           "ret = -12", "((int *)self)[1] = (*fds)[0]"]
pos, order_ok = 0, True
for pat in seq_pat:                     # kemunculan berurutan
    i = blk.find(pat, pos)
    if i < 0: order_ok = False; break
    pos = i + len(pat)
ck(order_ok, "urutan replika size<-12<numFds<advance<-22<fdCount<-12<steal")
ck(blk.count("ret = -12") == 2 and blk.count("ret = -22") == 1
   and blk.count("return -38") == 1, "kode error -12x2 -22x1 -38x1")
ck("((int *)self)[0] =" not in blk and "((int *)self)[0]=" not in blk,
   "nol tulis count this[0]")
# diff vs fix4: perubahan HANYA header (baris<45) + blok
# Fence (baris>=1669); badan fix3/COW byte-identik
a, b = fix4_src.splitlines(), src.splitlines()
bad = []
for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(
        None, a, b, autojunk=False).get_opcodes():
    if tag != "equal" and not (i2 <= 45 or i1 >= 1668):
        bad.append((tag, i1, i2))
ck(not bad, f"diff fix4 di luar header/blok-fence: {bad}")
# header stub dlfcn: RTLD_NEXT + dladdr/Dl_info
dlh = (HERE / "dlfcn.h").read_text()
ck("#define RTLD_NEXT ((void*)-1)" in dlh and "dladdr" in dlh
   and "Dl_info" in dlh and "#define RTLD_NOLOAD 4" in dlh
   and "#define RTLD_NOW 2" in dlh, "stub dlfcn NEXT/NOW/NOLOAD/dladdr")

# ---- ELF asserts
so = (HERE / "libgbs_fence_fix5.so").read_bytes()
ck(so[:4] == b"\x7fELF" and so[4] == 1 and so[5] == 1, "ELF32 LSB")
ck(struct.unpack("<H", so[18:20])[0] == 40, "e_machine ARM")
ck(struct.unpack("<H", so[16:18])[0] == 3, "ET_DYN")
for s in [b"FENCE.unflatten vendor=1", b"FENCE.unflatten vendor=0",
          b"FENCE.orig dladdr=", b"ownership=steal", b"caller_off=",
          b"numFds=", b"cow=1 parcel_writes=0", b"clone_disabled",
          b"libui.so", b"src=", b"libui_handle", b"rtld_next",
          b"err_libui=", b"err_next=", b"vendor_parse=1",
          b"orig_missing=",
          b"_ZN7android5Fence9unflattenERPKvRjRPKiS4_"]:
    ck(s in so, f"string {s}")
for s in [b"tw_clone_enabled", b"__cfi_check"]:
    ck(s not in so, f"absen {s}")
re_bin = LOGS / "android-ndk-r27d/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
dyn = subprocess.run([str(re_bin), "-d", "--dyn-syms",
                      str(HERE / "libgbs_fence_fix5.so")],
                     capture_output=True, text=True).stdout
ck("(NEEDED)" not in dyn, "nol DT_NEEDED")
undef = sorted(re.findall(r"UND (\S+)", dyn))
ck(undef == ["__android_log_print", "dladdr", "dlerror", "dlopen", "dlsym"],
   f"undef exact log/dlopen/dlsym/dlerror/dladdr: {undef}")
ck(re.search(r"GLOBAL DEFAULT\s+\d+ _ZN7android5Fence9unflatten", dyn),
   "export Fence unflatten DEFAULT")
exports = re.findall(r"FUNC\s+GLOBAL DEFAULT\s+\d+ (\S+)", dyn)
ck(len(exports) == 17, f"ekspor 17 (16 fix3 + Fence): {len(exports)}")
# ---- hash basis/rollback
def sha(p): return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
ck(sha(LOGS / "bq_fence_fix4_20261219/libgbs_fence_fix4.c")
   .startswith("3ee4358b"), "basis fix4 source exact")
ck(sha(LOGS / "bq_fence_fix4_20261219/libgbs_fence_fix4.so")
   .startswith("676f9848"), "basis fix4 so exact")
ck(sha(HERE / "rollback_probe_v3_4d84a135.so").startswith("4d84a135"),
   "rollback probe v3 exact")
ck(sha(LOGS / "bq_rect_fix3_20261219/rollback_rect87ce.so")
   .startswith("87ce9628"), "stage0 rollback exact tersedia")
ck((HERE / "build1.log").read_bytes() == b""
   and (HERE / "build2.log").read_bytes() == b"", "warning0 build1+2")
# ---- sim fix4 124 (+fix3 164) tetap OK
r = subprocess.run([sys.executable,
                    str(LOGS / "bq_fence_fix4_20261219/sim_bq_fence_fix4.py")],
                   capture_output=True, text=True)
ck(r.returncode == 0 and "SIM_BQ_FENCE_FIX4 OK checks=124" in r.stdout,
   f"sim fix4 124: {r.stdout.strip()} {r.stderr.strip()}")
print(f"SIM_BQ_FENCE_FIX5 OK checks={N} (+fix4 124 +fix3 164)")
