#!/usr/bin/env python3
"""Sim strip final FT libgbs_bqfix (basis FT
c082e0da terbukti slope fd berhenti di HP; delta
HANYA logging instrumentasi dicabut: counter
seq/cap, baca w8, caller_off, 2 call site log di
queue+FenceTime ctor; FenceTime replika vendor
inc count[0], COW rect, STEAL unflatten, BQP
clone+identity, queue snapshot+restore guard
1..16 dipertahankan persis): seluruh sim strip
utuh sebagai regresi (301 checks: COW rect+dims,
Fence STEAL/resolve, BQP clone identity/configure
failstop, error-log cap16, source/ELF/rebuild-cmp/
hash basis + sim fix5 195 + QA 174) DITAMBAH
model fd-table queue (restore guard 1..16, TW
cleanup dec saja, close [N] tepat 1x release
terakhir, wrong-close detector, nol log steady)
+ model FenceTime ctor + assert logging
instrumentasi absen source/ELF + hash basis FT/
instr/2a/strip/kandidat1 tidak berubah."""
import hashlib, pathlib, re, struct, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).parent
LOGS = HERE.parent
N = 0
def ck(cond, msg):
    global N; N += 1
    if not cond: print("FAIL", msg); sys.exit(1)

# ================= model error log (cap global 16) =================
class ErrLog:
    def __init__(self): self.n = 0; self.printed = 0
    def elog(self):
        self.n += 1
        if self.n <= 16: self.printed += 1

# ================= model Fence =================
class Token:
    def __init__(self, fd): self.fd = fd; self.owner = "array"

class Shim:
    # libui | next | libui_self_next | missing | self
    def __init__(self, orig="libui"):
        self.orig_kind = orig
        self.orig_state = 0
        self.orig_fn = None
        self.err = ErrLog()
        self.forward_calls = []
        self.close_calls = []
    def resolve(self):
        if not self.orig_state:
            self.orig_state = 1
            if self.orig_kind in ("libui", "next", "libui_self_next"):
                self.orig_fn = "orig_fn"
            else:
                self.orig_fn = None
                self.err.elog()  # first && !fn, sekali
        return self.orig_fn

def fence_unflatten(sh, this, st):
    fn = sh.resolve()
    vendor = (this is not None and this[1] == -1
              and (this[0] & 0xffffffff) <= 0x10000)
    if vendor:
        if st["size"] < 4:
            ret = -12
        else:
            num_fds = st["buf"][st["buf_off"] // 4] & 0xffffffff
            st["buf_off"] += 4
            st["size"] -= 4
            if num_fds > 1:
                ret = -22
            elif st["fd_count"] < num_fds:
                ret = -12
            else:
                if num_fds == 1:  # STEAL nol dup/close
                    tok = st["fds"][st["fds_off"]]
                    this[1] = tok; tok.owner = "fence"
                    st["fds_off"] += 1; st["fd_count"] -= 1
                ret = 0
        return ret  # sukses/gagal vendor: nol log
    if fn is None:
        sh.err.elog()  # cap global 16
        return -38
    sh.forward_calls.append((st["buf_off"], st["size"],
                             st["fds_off"], st["fd_count"],
                             list(this) if this is not None else None))
    return -12345  # ret orig utuh, nol log

def dtor_vendor(sh, this):
    if this[1] != -1:
        tok = this[1]; sh.close_calls.append(tok)
        tok.owner = "closed"; this[1] = -1

def state(words, size=None, fds=(), fd_count=None):
    return dict(buf=list(words), buf_off=0,
                size=len(words) * 4 if size is None else size,
                fds=list(fds), fds_off=0,
                fd_count=len(fds) if fd_count is None else fd_count)

# F2 tuple + STEAL + ownership, nol log sukses
sh = Shim(); this = [1, -1]; st = state([0] + [0xaa] * 7, fd_count=0)
ck(fence_unflatten(sh, this, st) == 0 and this == [1, -1]
   and st["buf_off"] == 4 and st["size"] == 28
   and sh.err.printed == 0, "F2 numFds0 ret0 nol-log")
sh = Shim(); tok = Token(57); this = [1, -1]
st = state([1, 0xbb], fds=[tok])
ck(fence_unflatten(sh, this, st) == 0 and this[1] is tok
   and tok.owner == "fence" and st["fds_off"] == 1
   and st["fd_count"] == 0 and sh.close_calls == []
   and sh.err.printed == 0, "numFds1 STEAL nol dup/close/log")
dtor_vendor(sh, this)
ck(sh.close_calls == [tok] and tok.owner == "closed", "dtor close 1x")
dtor_vendor(sh, this)
ck(len(sh.close_calls) == 1, "dtor kedua nol close")
for cnt in (0, 3, 0x10000):
    sh = Shim(); this = [cnt, -1]
    ck(fence_unflatten(sh, this, state([0], fd_count=0)) == 0
       and not sh.forward_calls, f"vendor [{cnt},-1] parse")
# negatif exact + advance exact + nol log
for sz in (0, 1, 3):
    sh = Shim(); this = [1, -1]; st = state([], size=sz, fd_count=0)
    ck(fence_unflatten(sh, this, st) == -12 and st["buf_off"] == 0
       and this == [1, -1] and sh.err.printed == 0, f"size{sz} -12")
for num in (2, 3, 0xffffffff):
    sh = Shim(); tok = Token(70); this = [1, -1]
    st = state([num, 0xcc], fds=[tok])
    ck(fence_unflatten(sh, this, st) == -22 and st["buf_off"] == 4
       and this == [1, -1] and tok.owner == "array"
       and sh.err.printed == 0, f"numFds{num:#x} -22 advance")
sh = Shim(); this = [1, -1]; st = state([1], fd_count=0)
ck(fence_unflatten(sh, this, st) == -12 and st["buf_off"] == 4
   and this == [1, -1], "fdCount0 numFds1 -12 advance")
# forward utuh nol log
for this, tag in [([0xf1234000, 1, -1], "donor"),
                  ([0x10001, -1], "di atas batas"),
                  ([1, 42], "fd!=-1"), (None, "NULL")]:
    sh = Shim(); tok = Token(80); st = state([1], fds=[tok])
    before = (st["buf_off"], st["size"], st["fds_off"], st["fd_count"],
              list(this) if this is not None else None)
    ck(fence_unflatten(sh, this, st) == -12345
       and sh.forward_calls == [before] and tok.owner == "array"
       and sh.err.printed == 0, f"forward {tag} utuh nol-log")
# resolve fallback + cache
for kind in ("next", "libui_self_next"):
    sh = Shim(orig=kind)
    ck(fence_unflatten(sh, [0xf1234000, 1, -1], state([0], fd_count=0))
       == -12345 and sh.err.printed == 0, f"forward fallback {kind}")
# orig-missing: vendor ret0/steal/negatif, forward -38, err cap
for kind in ("missing", "self"):
    sh = Shim(orig=kind); this = [1, -1]
    st = state([0] + [0xaa] * 7, fd_count=0)
    ck(fence_unflatten(sh, this, st) == 0 and st["buf_off"] == 4
       and not sh.forward_calls and sh.err.printed == 1,
       f"orig {kind} vendor F2 ret0 err-sekali")
    tok = Token(57); this = [1, -1]; st = state([1], fds=[tok])
    ck(fence_unflatten(sh, this, st) == 0 and this[1] is tok
       and sh.err.printed == 1, f"orig {kind} steal ret0")
    dtor_vendor(sh, this)
    ck(sh.close_calls == [tok], f"orig {kind} dtor 1x")
    for this in ([0xf1234000, 1, -1], [1, 42], [0x10001, -1], None):
        tok = Token(99); st = state([1], fds=[tok])
        snap = list(this) if this is not None else None
        ck(fence_unflatten(sh, this, st) == -38 and this == snap
           and st["buf_off"] == 0 and tok.owner == "array"
           and not sh.forward_calls, f"orig {kind} forward -38 utuh")
    ck(sh.err.printed == 5, f"orig {kind} err 1+4 forward")
# banjir error: cap global 16, vendor tetap jalan sesudahnya
sh = Shim(orig="missing")
for _ in range(30):
    ck(fence_unflatten(sh, [0xf1234000, 1, -1],
                       state([0], fd_count=0)) == -38, "banjir -38")
ck(sh.err.printed == 16, "err cap global 16")
tok = Token(90); this = [1, -1]; st = state([1], fds=[tok])
ck(fence_unflatten(sh, this, st) == 0 and this[1] is tok
   and sh.err.printed == 16, "vendor steal sesudah err cap habis")
# 100 frame unik: nol leak model (dtor tiap frame 1x)
sh = Shim(); toks = []
for i in range(100):
    tok = Token(1000 + i); toks.append(tok)
    this = [1, -1]
    ck(fence_unflatten(sh, this, state([1], fds=[tok])) == 0,
       f"frame{i} steal")
    dtor_vendor(sh, this)
ck(len(sh.close_calls) == 100
   and all(t.owner == "closed" for t in toks)
   and sh.err.printed == 0, "100 frame close 100 nol leak/log")

# ================= model dims + COW =================
class Dims:
    def __init__(self):
        self.packed = 0; self.owner = None; self.gen = 0
        self.state = 0; self.c_packed = 0
        self.c_owner = None; self.c_gen = 0
    def capture(self, owner, gen, w, h):
        if not owner or not gen: return
        if not (16 <= w <= 8192 and 16 <= h <= 8192): return
        packed = (w << 16) | h
        if self.state == 0:
            self.packed, self.owner, self.gen, self.state = \
                packed, owner, gen, 1
        elif self.state == 1 and owner == self.owner and gen == self.gen:
            self.packed = packed
        elif self.state == 1 and packed == self.packed:
            pass
        elif self.state == 1:
            self.c_packed, self.c_owner, self.c_gen = packed, owner, gen
            self.state = 2
    def disconnect(self, owner, gen):
        if self.state != 0 and (
                (owner == self.owner and gen == self.gen) or
                (self.state == 2 and owner == self.c_owner
                 and gen == self.c_gen)):
            self.__init__()

def convert(dims, caller_off, in_bq, hidl):
    """hidl: list 22 word + rect list, atau None.
    Return (orig_in_is_copy, copy_qbi, copy_rect)."""
    if caller_off != 0x27813 or not in_bq: return (False, None, None)
    if hidl is None: return (False, None, None)
    words, rect = hidl
    if words[18] != 1: return (False, None, None)       # +72 size
    if (words[19] & 0xff) != 1: return (False, None, None)  # +76 owns
    if words[16] == 0 or words[16] & 3: return (False, None, None)
    if rect != [0, 0, -1, -1]: return (False, None, None)
    packed, dstate = dims.packed, dims.state
    fw, fh = packed >> 16, packed & 0xffff
    if dstate == 1 and 16 <= fw <= 8192 and 16 <= fh <= 8192:
        copy_qbi = list(words)
        copy_rect = [0, 0, fw, fh]
        copy_qbi[16] = "copy_rect_ptr"
        return (True, copy_qbi, copy_rect)
    return (False, None, None)

def hidl_ok():
    w = [0x1000 + i for i in range(22)]
    w[16] = 0x2000; w[18] = 1; w[19] = 1
    return (w, [0, 0, -1, -1])

d = Dims(); d.capture("A", 1, 1920, 1080)
ck(d.state == 1 and d.packed == (1920 << 16 | 1080), "capture dims")
h = hidl_ok(); snap = (list(h[0]), list(h[1]))
is_copy, cq, cr = convert(d, 0x27813, True, h)
ck(is_copy and cr == [0, 0, 1920, 1080] and cq[16] == "copy_rect_ptr"
   and cq[:16] == snap[0][:16] and cq[17:] == snap[0][17:],
   "COW copy rect W,H kata lain identik")
ck((h[0], h[1]) == snap, "COW nol tulis parcel")
for off, inbq, tag in [(0x27814, True, "caller_off beda"),
                       (0x27813, False, "caller luar bqhelper")]:
    ck(convert(d, off, inbq, hidl_ok())[0] is False, f"predicate {tag}")
ck(convert(d, 0x27813, True, None)[0] is False, "predicate hidl NULL")
for idx, val, tag in [(18, 0, "size0"), (18, 2, "size2"),
                      (19, 0, "owns0"), (19, 0x101, "owns byte1+pad"),
                      (16, 0, "dmg NULL"), (16, 0x2002, "dmg unaligned")]:
    h = hidl_ok(); h[0][idx] = val
    want = tag == "owns byte1+pad"  # owns_byte exact 1 lolos
    ck(convert(d, 0x27813, True, h)[0] is want, f"predicate {tag}")
for rect in ([0, 0, 1920, 1080], [1, 0, -1, -1], [0, 0, -1, 0]):
    h = hidl_ok(); h = (h[0], rect)
    ck(convert(d, 0x27813, True, h)[0] is False, f"rect {rect} bukan sentinel")
# dims unknown/conflict fail-closed; refresh; same-dims; disconnect
d = Dims()
ck(convert(d, 0x27813, True, hidl_ok())[0] is False, "dims unknown fail-closed")
d.capture("A", 1, 1280, 720); d.capture("A", 1, 1920, 1080)
ck(d.packed == (1920 << 16 | 1080) and d.state == 1, "refresh owner sama")
d.capture("B", 2, 1920, 1080)
ck(d.state == 1 and d.owner == "A", "owner beda dims sama no conflict")
d.capture("B", 2, 640, 480)
ck(d.state == 2 and convert(d, 0x27813, True, hidl_ok())[0] is False,
   "conflict latch fail-closed")
d.capture("A", 1, 1920, 1080)
ck(d.state == 2, "conflict latched capture lain nol ubah")
d.disconnect("C", 3); ck(d.state == 2, "disconnect pihak lain nol clear")
d.disconnect("B", 2); ck(d.state == 0, "disconnect conflict party clear")
d.capture("B", 2, 640, 480)
ck(d.state == 1 and convert(d, 0x27813, True, hidl_ok())[2]
   == [0, 0, 640, 480], "capture ulang sesudah clear")
d.disconnect("B", 99); ck(d.state == 1, "disconnect gen beda nol clear")
d.disconnect("B", 2); ck(d.state == 0, "disconnect owner clear")
for w, h in [(15, 720), (8193, 720), (1280, 15), (1280, 8193), (0, 0)]:
    d = Dims(); d.capture("A", 1, w, h)
    ck(d.state == 0, f"dims insane {w}x{h} nol capture")
for w, h in [(16, 16), (8192, 8192)]:
    d = Dims(); d.capture("A", 1, w, h)
    ck(d.state == 1, f"dims boundary {w}x{h} capture")
d = Dims(); d.capture(None, 1, 1920, 1080); d.capture("A", 0, 1920, 1080)
ck(d.state == 0, "capture owner/gen kosong nol")

# ================= model obj table + configure =================
class ObjTab:
    def __init__(self):
        self.objs = {}   # self -> [kind, gen, reset_done]
        self.gen = 0; self.identity_fail = False
        self.patch_ok = False; self.reset_ok = False
    def _clear(self, s, kind):
        self.gen += 1
        if not self.gen: self.gen += 1
        self.objs[s] = [kind, self.gen, False]
        return self.objs[s]
    def obj_for(self, s, kind):
        if s not in self.objs and len(self.objs) >= 24:
            self.identity_fail = True; return [0, 0, False]
        if s not in self.objs or self.objs[s][0] != kind:
            return self._clear(s, kind)
        return self.objs[s]
    def obj_reset(self, s, kind):
        if s not in self.objs and len(self.objs) >= 24:
            self.identity_fail = True; return 0
        o = self._clear(s, kind); o[2] = True; return o[1]
    def reset_entry_ok(self, s, expect):
        o = self.objs.get(s)
        return bool(o and o[0] == 2 and o[2] and o[1]
                    and (not expect or o[1] == expect))
    def patch_bqp(self, s, from_ctor, ctor_gen, vptr_is_clone):
        if (not s or not self.reset_entry_ok(
                s, ctor_gen if from_ctor else 0)
                or (not from_ctor and not vptr_is_clone)):
            self.identity_fail = True; return False
        self.patch_ok = self.reset_ok = True; return True
    def configure(self):
        if self.identity_fail or not self.patch_ok or not self.reset_ok:
            return -38
        return 0

t = ObjTab()
ck(t.configure() == -38, "configure sebelum patch -38")
g = t.obj_reset("A", 2)
ck(g == 1 and t.patch_bqp("A", True, g, False)
   and t.configure() == 0, "ctor reset+patch configure ok")
ck(t.patch_bqp("A", False, 0, True), "susulan clone+reset ok")
t2 = ObjTab(); t2.obj_for("A", 2)  # lazy, reset_done=0
ck(not t2.patch_bqp("A", False, 0, True) and t2.configure() == -38,
   "lazy entry susulan failstop")
t3 = ObjTab(); g = t3.obj_reset("A", 2); t3.patch_bqp("A", True, g, False)
ck(not t3.patch_bqp("A", False, 0, False),
   "susulan vptr orig (reuse) failstop")
g2 = t3.obj_reset("A", 2)
ck(g2 > g and t3.reset_entry_ok("A", g2)
   and not t3.reset_entry_ok("A", g), "reuse alamat gen baru")
t4 = ObjTab()
for i in range(24): t4.obj_reset(f"O{i}", 2)
ck(t4.obj_reset("O24", 2) == 0 and t4.identity_fail
   and len(t4.objs) == 24 and "O0" in t4.objs,
   "tabel 24 penuh overflow nol alias/displace")
ck(t4.obj_for("O25", 2) == [0, 0, False], "obj_for penuh overflow gen0")
ck(t4.obj_for("O0", 2)[1] != 0, "entry hidup tetap sesudah penuh")

# ================= source asserts =================
src = (HERE / "libgbs_bqfix.c").read_text()
for pat, msg in [
 (r'#define ELOG\(\.\.\.\)', "ELOG macro"),
 (r'__sync_add_and_fetch\(&g_err_logs, 1\) <= 16', "err cap16"),
 (r'"GbsBqFix"', "tag GbsBqFix"),
 (r'caller_off != 0x27813u \|\| !caller_in_bqhelper', "predicate caller exact"),
 (r'W\(hidl_in, 72\) != 1', "predicate size"),
 (r'\(W\(hidl_in, 76\) & 0xffu\) != 1', "predicate owns"),
 (r'WI\(dmg,8\) != -1 \|\| WI\(dmg,12\) != -1', "predicate rect sentinel"),
 (r'for \(wi = 0; wi < 22; wi\+\+\)', "copy 22 kata"),
 (r'copy_qbi\[16\] = \(unsigned\)copy_rect;', "copy dmgPtr stack"),
 (r'copy_rect\[2\] = \(int\)fw; copy_rect\[3\] = \(int\)fh;', "rect W,H"),
 (r'w = W\(gb, 40\); h = W\(gb, 44\);', "capture gb+40/+44"),
 (r'if \(!ret\) capture_dims\(self, o->gen, gb\);', "capture ret0 saja"),
 (r'dims_disconnect_clear\(self, o->gen\);', "disconnect clear dims"),
 (r'vendor = self && \(\(const int \*\)self\)\[1\] == -1 &&\s*\n\s*\(unsigned\)\(\(const int \*\)self\)\[0\] <= 0x10000u;',
  "diskriminator exact"),
 (r'\(\(int \*\)self\)\[1\] = \(\*fds\)\[0\]; /\* STEAL \*/', "STEAL"),
 (r'dlopen\("libui\.so", RTLD_NOW \| RTLD_NOLOAD\)', "resolve libui NOLOAD"),
 (r'dlsym\(\s*\n\s*RTLD_NEXT,', "fallback RTLD_NEXT"),
 (r'ret = fn\(self, buffer, size, fds, fd_count\);', "forward utuh"),
 (r'make_clone\(OFF_BQP_VPTR, 2, 43, 43, hdr_expect, map, 8,', "clone BQP 43/8"),
 (r'\{6,\s+\(void \*\)w_bqp_request,\s+0x32709u, "request"\}', "slot request"),
 (r'\{17, \(void \*\)w_bqp_disconnect, 0x35f1du, "disconnect"\}', "slot disconnect"),
 (r'gen = obj_reset\(self, 2\);\s*\n\s*patch_bqp\(self, 1, gen\);',
  "ctor reset sebelum patch"),
 (r'if \(tw\) patch_bqp\(\(void \*\)W\(tw, 4\), 0, 0\);', "getHGBP susulan"),
 (r'if \(sp_base\) patch_bqp\(\(void \*\)W\(sp_base, 0\), 0, 0\);',
  "B2H ctor susulan"),
 (r'g_identity_fail \|\| g_identity_fail_fwd \|\| !g_bqp_patch_ok',
  "configure failstop"),
]:
    ck(re.search(pat, src), msg)
ck(src[src.index("---------- Fence::unflatten"):src.index("---------- FenceTime ctor")].count("orig==shim") == 2,
   "guard orig==shim x2 di blok fence")
ck(src.count("FAILSTOP identity_invalid") == 2, "failstop configure x2")
# urutan fence: resolve < diskriminator < vendor < !fn < forward
blk = src[src.index("Fence::unflatten interpose"):]
ck(blk.index('dlopen("libui.so"') < blk.index("RTLD_NEXT,")
   < blk.index("vendor = self &&") < blk.index("if (vendor) {")
   < blk.index("if (!fn) {", blk.index("if (vendor) {"))
   < blk.index("ret = fn(self, buffer, size, fds, fd_count);"),
   "urutan resolve/diskriminator/vendor/forward")
seq = ["*size < 4u", "ret = -12",
       "num_fds = *(const unsigned *)*buffer",
       "*buffer = (const char *)*buffer + 4", "*size -= 4u",
       "num_fds > 1u", "ret = -22", "*fd_count < num_fds",
       "ret = -12", "((int *)self)[1] = (*fds)[0]"]
pos, ok = 0, True
for p in seq:
    i = blk.find(p, pos)
    if i < 0: ok = False; break
    pos = i + len(p)
ck(ok, "urutan replika VNDK31")
ck(blk.count("ret = -12") == 2 and blk.count("ret = -22") == 1
   and blk.count("return -38") == 1, "error fence -12x2 -22 -38")
# nol logging info/deep, nol nama lama, dead absent
for pat, msg in [
 (r'\bBLOG\b', "nol BLOG"), (r'\bBLOGE\b', "nol BLOGE"),
 (r'\bALOGI\b', "nol ALOGI"), (r'GbsProbe', "nol tag lama"),
 (r'\bBqId\b', "nol BqId"), (r'(?i)\bprobe\b', "nol kata probe"),
 (r'(?i)diagcam', "nol DiagCam"), (r'\bdladdr\b', "nol dladdr"),
 (r'next_seq|g_seq', "nol seq"), (r'log_gb|log_gui|log_hidl', "nol deep log fn"),
 (r'w_tw_|tw_clone|OFF_TW', "nol TW wrapper/clone"),
 (r'w_b2h_|b2h_clone|OFF_B2H', "nol B2H wrapper/clone"),
 (r'wrapAs|getMinUndequeued', "nol wrapAs/getMin"),
 (r'GraphicBufferSource(5start|4stop|7release|22signal|18onInput|20onInput|10setSuspend|16onFrame)',
  "nol GBS passthrough"),
 (r'cap_queue|cap_dequeue|cap_request|cap_other', "nol cap log"),
 (r'\b(dup|close|dup2|fcntl)\s*\(', "nol dup/close/fcntl"),
 (r'RECT_TW_CLONE|clone_disabled', "nol varian clone mati"),
]:
    ck(not re.search(pat, src), msg)
exports_src = re.findall(r'__asm__\("(_Z[^"]+)"\)', src)
ck(len(exports_src) == 8 and len(set(exports_src)) == 8
   and "_ZN7android9FenceTimeC1ERKNS_2spINS_5FenceEEE" in exports_src,
   f"ekspor source exact 8 +FenceTime ctor: {exports_src}")
ck(len(re.findall(r'\bELOG\(', src)) >= 20, "ELOG call sites error-only")
dlh = (HERE / "dlfcn.h").read_text()
ck("#define RTLD_NOLOAD 4" in dlh and "dladdr" not in dlh,
   "stub dlfcn NOLOAD nol dladdr")
logh = (HERE / "android/log.h").read_text()
ck("ANDROID_LOG_ERROR 6" in logh and "ANDROID_LOG_INFO" not in logh,
   "stub log error-only")

# ================= ELF asserts =================
so_path = HERE / "libgbs_bqfix.so"
so = so_path.read_bytes()
ck(so[:4] == b"\x7fELF" and so[4] == 1 and so[5] == 1, "ELF32 LSB")
ck(struct.unpack("<H", so[18:20])[0] == 40, "ARM")
ck(struct.unpack("<H", so[16:18])[0] == 3, "ET_DYN")
for s in [b"GbsBqFix", b"libui.so", b"FAILSTOP",
          b"/vendor/lib/libstagefright_bufferqueue_helper_vendor.so",
          b"fence orig missing", b"obj_no_ctor",
          b"fencetime forward orig missing", b"fencetime orig missing"]:
    ck(s in so, f"string ada {s}")
for s in [b"GbsProbe", b"BqId", b"probe", b"Probe", b"DiagCam",
          b"diagcam", b"cow=1", b"FENCE.unflatten", b"FENCE.orig",
          b"clone_disabled", b"tw_clone_enabled",
          b"__cfi_check", b"dladdr", b"numFds=",
          b"onFrameAvailable", b"onInputBufferAdded"]:
    ck(s not in so, f"string absen {s}")
re_bin = LOGS / "android-ndk-r27d/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf"
dyn = subprocess.run([str(re_bin), "-d", "--dyn-syms", str(so_path)],
                     capture_output=True, text=True).stdout
ck("(NEEDED)" not in dyn, "nol DT_NEEDED")
undef = sorted(re.findall(r"UND (\S+)", dyn))
ck(undef == ["__android_log_print", "dlerror", "dlopen", "dlsym"],
   f"undef exact 4: {undef}")
exp = re.findall(r"([0-9a-f]{8})\s+\d+ FUNC\s+GLOBAL DEFAULT\s+\d+ (\S+)", dyn)
ck(len(exp) == 8, f"ekspor ELF exact 8: {exp}")
ck(sorted(n for _, n in exp) == sorted(exports_src),
   "ekspor ELF == source asm")
ck(all(int(v, 16) & 1 for v, _ in exp), "semua ekspor Thumb LSB=1")

# ================= rebuild cmp + hash basis =================
def sha(p): return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()
ck(sha(LOGS / "bq_fence_fix5_20261219/libgbs_fence_fix5.c")
   == "7ea089fc27fd9c74e71f862afb28b9c611b35d6e1267779c084fec8b62c0d0e6",
   "basis fix5 source exact")
ck(sha(LOGS / "bq_fence_fix5_20261219/libgbs_fence_fix5.so")
   == "d16492d040079be12c5954521fdb42bc883dd31a7848a7c81dccd405df98213e",
   "basis fix5 so exact")
ck((HERE / "build1.log").read_bytes() == b""
   and (HERE / "build2.log").read_bytes() == b"", "warning0 build1+2")
clang = LOGS / "android-ndk-r27d/toolchains/llvm/prebuilt/linux-x86_64/bin/clang"
with tempfile.TemporaryDirectory() as td:
    out = pathlib.Path(td) / "rebuild.so"
    r = subprocess.run([str(clang), "--target=armv7a-linux-androideabi",
                        "-mthumb", "-mfpu=neon", "-mfloat-abi=softfp",
                        "-O2", "-nostdlib", "-fno-builtin", "-fPIC",
                        "-shared", "-I.", "-Wall", "-Wextra",
                        "-o", str(out), "libgbs_bqfix.c"],
                       cwd=HERE, capture_output=True, text=True)
    ck(r.returncode == 0 and r.stderr == "", f"rebuild warning0 {r.stderr}")
    ck(out.read_bytes() == so, "rebuild cmp exact")
# sim basis tetap OK (artefak fix5 tidak disentuh)
for script, want in [
        ("bq_fence_fix5_20261219/sim_bq_fence_fix5.py",
         "SIM_BQ_FENCE_FIX5 OK checks=195"),
        ("bq_fence_fix5_qa_20261219/sim_bq_fence_fix5_qa.py",
         "SIM_BQ_FENCE_FIX5_QA OK checks=174")]:
    r = subprocess.run([sys.executable, str(LOGS / script)],
                       capture_output=True, text=True)
    ck(r.returncode == 0 and want in r.stdout,
       f"sim basis {script}: {r.stdout.strip()} {r.stderr.strip()}")
# ================= regresi strip utuh = 301 =================
N_REG = N
ck(N_REG == 301, f"regresi strip checks={N_REG} != 301")

# ================= model fd-table queue (research2 §4) =================
# Cermin persis kandidat2a: fence vendor [count,fd] di
# QBI+44, snapshot sebelum orig, restore sesudah orig
# bila count akhir 1..16 dan mutasi +1..+16. Orig: copy
# sp vendor inc count[0] (count_after), FenceTime donor
# inc words[1] (= field fd vendor) net k_retained; copy
# lokal inc lalu dec sebelum return. TW cleanup dec
# count saja (old>1 nol close); release vendor
# slot/item/lastQueued dec berurutan, close [N] 1x
# hanya di release terakhir count 1->0.
class FdTable:
    def __init__(self, base=100, reuse=True):
        self.base = base; self.reuse = reuse
        self.open = {}          # fd -> token pemilik sah
        self.next_fd = base
        self.close_log = []     # nomor yang ditutup, urut
        self.ebadf = []         # tutup nomor tak terbuka
        self.wrong_close = []   # tutup fd milik token lain
    def alloc(self, token):
        if self.reuse:
            fd = self.base
            while fd in self.open: fd += 1
        else:
            fd = self.next_fd; self.next_fd += 1
        self.open[fd] = token
        return fd
    def close(self, fd, expected=None):
        self.close_log.append(fd)
        if fd not in self.open:
            self.ebadf.append(fd)
        elif expected is not None and self.open[fd] is not expected:
            self.wrong_close.append(fd)
            del self.open[fd]
        else:
            del self.open[fd]

def tw_cleanup(tab, fence, token=None):
    """Release vendor (TW cleanup / slot / item /
    lastQueued, bentuk sama): dec count; old==1 ->
    tutup fence[1] kecuali -1, free objek. TW jalan
    pertama sesudah wrapper; old>1 nol close."""
    old = fence[0] & 0xffffffff
    fence[0] = (old - 1) & 0xffffffff
    if old == 1:
        if fence[1] != -1:
            tab.close(fence[1], expected=token)
        return True
    return False

release_vendor = tw_cleanup

def drain_releases(tab, fence, token=None):
    """Release sisa sesudah TW sampai count 0; return
    jumlah release. Close hanya boleh di langkah
    terakhir (di-assert pemanggil via close_log)."""
    steps = 0
    while (fence[0] & 0xffffffff) > 0:
        before = list(tab.close_log)
        freed = release_vendor(tab, fence, token)
        steps += 1
        assert freed == ((fence[0] & 0xffffffff) == 0)
        if not freed:
            assert tab.close_log == before  # dec saja
    return steps

def make_orig(k_retained=0, k_local=0, ret=0, count_after=None,
              fd_delta=None, calls=None):
    def orig_fn(fence):
        if calls is not None: calls.append(fence)
        if fence is not None:
            fence[1] += k_retained + k_local  # donor copy inc
            fence[1] -= k_local               # copy lokal lepas
            if fd_delta is not None: fence[1] += fd_delta
            if count_after is not None: fence[0] = count_after
        return ret
    return orig_fn

def w_bqp_queue_model(err, qbi, orig_fn, instr=None):
    """Transkripsi w_bqp_queue strip final: snapshot
    vendor [count,fd] QBI+44 (count 1..0x10000,
    fd>=0), orig, restore guard count akhir 1..16
    delta +1..+16. Nol counter/log/w8. instr arg
    dipertahankan kompatibilitas pemanggil, diabaikan
    (harus tetap kosong: nol baris log steady)."""
    fence = qbi[11] if qbi is not None else None
    fd_before = -1
    if orig_fn is None:
        err.elog()  # BQP.queue orig NULL return -38
        return -38
    if (fence is not None and 1 <= (fence[0] & 0xffffffff) <= 0x10000
            and fence[1] >= 0):
        fd_before = fence[1]
    ret = orig_fn(fence)
    if fd_before >= 0 and fence is not None:
        fd_after = fence[1]
        if (1 <= (fence[0] & 0xffffffff) <= 16
                and fd_after > fd_before
                and fd_after - fd_before <= 16):
            fence[1] = fd_before
    return ret

class Instr:
    """Pengganti kosong: strip final nol logging
    instrumentasi, semua counter harus tetap 0."""
    def __init__(self):
        self.q = 0
        self.norm_seen = self.norm_log = 0
        self.rej_seen = self.rej_log = 0
        self.anom_seen = self.anom_log = 0
        self.lines = []
    @property
    def printed(self):
        return len(self.lines)

def run_queue(tab, err, fence, orig_fn, token=None, qbi="auto",
              instr=None):
    if qbi == "auto":
        qbi = [0] * 11 + [fence]
    ret = w_bqp_queue_model(err, qbi, orig_fn, instr)
    freed = tw_cleanup(tab, fence, token) if fence is not None else False
    return ret, freed

# kasus 1a (inti research2): count akhir 1,2,3,4,
# FenceTime k=1. Restore jalan di semua count; TW
# dec saja bila count>1 (nol close), release sisa
# slot/item/lastQueued dec berurutan, close [N] 1x
# tepat di release terakhir, nol EBADF/wrong/ELOG.
for cnt in (1, 2, 3, 4):
    tab = FdTable(); err = ErrLog(); tok = Token(0)
    n = tab.alloc(tok); fence = [1, n]
    ret, freed = run_queue(tab, err, fence,
                           make_orig(1, ret=0, count_after=cnt), tok)
    tw_closed = list(tab.close_log)
    steps = drain_releases(tab, fence, tok)
    ck(ret == 0 and fence == [0, n] and steps == cnt - 1
       and tw_closed == ([n] if cnt == 1 else [])
       and freed == (cnt == 1) and tab.close_log == [n]
       and tab.ebadf == [] and tab.wrong_close == []
       and tab.open == {} and err.printed == 0,
       f"fd count_akhir={cnt} k=1 restore TW-dec close-terakhir [N]")
# kasus 1b: k=0,2,16 (+copy lokal) count akhir 4:
# restore (k>0) / no-op (k=0), close [N] di terakhir
for k, k_local in [(0, 0), (2, 3), (16, 0)]:
    tab = FdTable(); err = ErrLog(); tok = Token(0)
    n = tab.alloc(tok); fence = [1, n]
    ret, freed = run_queue(tab, err, fence,
                           make_orig(k, k_local, ret=0,
                                     count_after=4), tok)
    steps = drain_releases(tab, fence, tok)
    ck(ret == 0 and not freed and steps == 3
       and fence == [0, n] and tab.close_log == [n]
       and tab.ebadf == [] and tab.wrong_close == []
       and tab.open == {} and err.printed == 0,
       f"fd k={k} lokal={k_local} count4 tutup [N] nol EBADF/ELOG")
# kasus 1c: batas guard count 16 restore, 17/0 tidak
for cnt, restored in [(16, True), (17, False), (0, False)]:
    tab = FdTable(); err = ErrLog(); tok = Token(0); ins = Instr()
    n = tab.alloc(tok); fence = [1, n]
    ret = w_bqp_queue_model(err, [0] * 11 + [fence],
                            make_orig(1, ret=0, count_after=cnt), ins)
    ck(ret == 0 and fence == [cnt, n if restored else n + 1]
       and err.printed == 0 and ins.printed == 0
       and tab.close_log == [] and tab.open == {n: tok},
       f"fd guard count_akhir={cnt} restored={restored}")
# kasus 2: k=17 count4 tidak restore, ELOG1, close
# terakhir N+17 EBADF, N bocor (fail-visible)
tab = FdTable(); err = ErrLog(); tok = Token(0); ins = Instr()
n = tab.alloc(tok); fence = [1, n]
ret, freed = run_queue(tab, err, fence,
                       make_orig(17, count_after=4), tok, instr=ins)
steps = drain_releases(tab, fence, tok)
ck(ret == 0 and not freed and steps == 3
   and fence == [0, n + 17] and tab.close_log == [n + 17]
   and tab.ebadf == [n + 17] and tab.wrong_close == []
   and tab.open == {n: tok} and err.printed == 0
   and ins.printed == 0,
   "fd k=17 count4 no-restore nol-log EBADF N bocor")
# kasus 3: fd_after < fd_before count4 tidak restore
tab = FdTable(); err = ErrLog(); tok = Token(0); ins = Instr()
n = tab.alloc(tok); fence = [1, n]
ret, freed = run_queue(tab, err, fence,
                       make_orig(0, fd_delta=-1, count_after=4), tok,
                       instr=ins)
steps = drain_releases(tab, fence, tok)
ck(not freed and steps == 3 and fence == [0, n - 1]
   and tab.close_log == [n - 1]
   and tab.ebadf == [n - 1] and tab.open == {n: tok}
   and err.printed == 0 and ins.printed == 0,
   "fd dec count4 no-restore nol-log")
# kasus 4a: count awal 0 / 0x10001 snapshot ditolak
for cnt in (0, 0x10001):
    tab = FdTable(); err = ErrLog(); tok = Token(0); ins = Instr()
    n = tab.alloc(tok); fence = [cnt, n]
    ret, freed = run_queue(tab, err, fence, make_orig(2), tok,
                           instr=ins)
    ck(fence[1] == n + 2 and not freed and tab.close_log == []
       and err.printed == 0 and tab.open == {n: tok}
       and ins.printed == 0,
       f"fd count awal {cnt:#x} snapshot ditolak nol-log")
# kasus 4b: donor [vptr,count,fd] snapshot ditolak,
# donor count inc sah, fd donor utuh, nol ELOG/tutup shim
tab = FdTable(); err = ErrLog(); tok = Token(0); ins = Instr()
n = tab.alloc(tok); fence = [0xf1234000, 1, n]
ret = w_bqp_queue_model(err, [0] * 11 + [fence], make_orig(2), ins)
ck(ret == 0 and fence == [0xf1234000, 3, n]
   and tab.close_log == [] and err.printed == 0
   and tab.open == {n: tok} and ins.printed == 0,
   "fd donor snapshot ditolak fd donor utuh nol-log")
# kasus 4c: count berubah 1->2 sesudah orig + mutasi
# k=2: SEKARANG restore (guard lama ==1 gagal di sini,
# akar FAIL gate A), TW dec 2->1 nol close, release
# terakhir tutup [N], nol ELOG
tab = FdTable(); err = ErrLog(); tok = Token(0)
n = tab.alloc(tok); fence = [1, n]
ret, freed = run_queue(tab, err, fence,
                       make_orig(2, count_after=2), tok)
ck(fence == [1, n] and not freed and tab.close_log == []
   and err.printed == 0 and tab.open == {n: tok},
   "fd count akhir 2 restore TW-dec nol close nol ELOG")
steps = drain_releases(tab, fence, tok)
ck(steps == 1 and fence == [0, n] and tab.close_log == [n]
   and tab.ebadf == [] and tab.open == {},
   "fd count akhir 2 close terakhir [N]")
# kasus 4d: count 0x10000 snapshot diterima; count akhir
# tetap 0x10000 (>16) -> no-restore ELOG1; akhir 4/1
# -> restore, close [N] di release terakhir
tab = FdTable(); err = ErrLog(); tok = Token(0); ins = Instr()
n = tab.alloc(tok); fence = [0x10000, n]
ret = w_bqp_queue_model(err, [0] * 11 + [fence], make_orig(2), ins)
ck(fence == [0x10000, n + 2] and tab.close_log == []
   and err.printed == 0 and ins.printed == 0,
   "fd count 0x10000 akhir sama no-restore nol-log")
for cnt in (4, 1):
    tab = FdTable(); err = ErrLog(); tok = Token(0)
    n = tab.alloc(tok); fence = [0x10000, n]
    ret, freed = run_queue(tab, err, fence,
                           make_orig(2, count_after=cnt), tok)
    steps = drain_releases(tab, fence, tok)
    ck(steps == cnt - 1 and fence == [0, n]
       and tab.close_log == [n] and tab.open == {}
       and err.printed == 0,
       f"fd count 0x10000 akhir {cnt} restore tutup [N]")
# kasus 5: fd=-1 / in NULL / fence NULL passthrough utuh
tab = FdTable(); err = ErrLog(); fence = [1, -1]; ins = Instr()
ret, freed = run_queue(tab, err, fence, make_orig(0, ret=0),
                       instr=ins)
ck(ret == 0 and freed and fence == [0, -1]
   and tab.close_log == [] and err.printed == 0
   and ins.printed == 0,
   "fd fd=-1 nol tutup nol-log numFds0")
for qbi, tag, rj in [(None, "in NULL", 1),
                     ([0] * 11 + [None], "fence NULL", 2)]:
    tab = FdTable(); err = ErrLog(); calls = []; ins = Instr()
    ret = w_bqp_queue_model(err, qbi,
                            make_orig(2, ret=-7, calls=calls), ins)
    ck(ret == -7 and len(calls) == 1 and tab.close_log == []
       and err.printed == 0 and ins.printed == 0,
       f"fd {tag} passthrough ret utuh nol-log")
# kasus 6: orig NULL -38 field utuh TW tutup [N];
# orig error -22/-12 k>=1 restore tetap jalan ret utuh
tab = FdTable(); err = ErrLog(); tok = Token(0)
n = tab.alloc(tok); fence = [1, n]
ret, freed = run_queue(tab, err, fence, None, tok)
ck(ret == -38 and freed and tab.close_log == [n]
   and tab.open == {} and err.printed == 1,
   "fd orig NULL -38 TW tutup [N] ELOG orig saja")
for eret, k in [(-22, 2), (-12, 1)]:
    tab = FdTable(); err = ErrLog(); tok = Token(0)
    n = tab.alloc(tok); fence = [1, n]
    ret, freed = run_queue(tab, err, fence,
                           make_orig(k, ret=eret, count_after=4), tok)
    steps = drain_releases(tab, fence, tok)
    ck(ret == eret and not freed and steps == 3
       and fence == [0, n] and tab.close_log == [n]
       and tab.ebadf == [] and tab.open == {}
       and err.printed == 0,
       f"fd orig ret{eret} k={k} count4 restore ret utuh")
# kasus 7a: 450 frame count1->4 k=1 nomor naik, slope 0
tab = FdTable(reuse=False); err = ErrLog(); ins = Instr()
base_toks = [Token(i) for i in range(7)]
for t in base_toks: tab.alloc(t)
open0 = len(tab.open); alloced = []
for i in range(450):
    tok = Token(1000 + i); n = tab.alloc(tok); alloced.append(n)
    fence = [1, n]
    ret, freed = run_queue(tab, err, fence,
                           make_orig(1, count_after=4), tok, instr=ins)
    assert ret == 0 and not freed and tab.close_log == alloced[:-1]
    assert drain_releases(tab, fence, tok) == 3
ck(len(tab.close_log) == 450 and len(set(tab.close_log)) == 450
   and tab.close_log == alloced
   and all(b > a for a, b in zip(alloced, alloced[1:]))
   and len(tab.open) == open0 and tab.ebadf == []
   and tab.wrong_close == [] and err.printed == 0
   and ins.printed == 0,
   "fd 450 frame count4 k=1 slope0 nol-log")
# kasus 7b: 1000 frame count 1..4 bergantian k=1 + reuse
tab = FdTable(reuse=True); err = ErrLog(); ins = Instr()
for t in [Token(i) for i in range(7)]: tab.alloc(t)
open0 = len(tab.open); alloced = []
for i in range(1000):
    tok = Token(2000 + i); n = tab.alloc(tok); alloced.append(n)
    fence = [1, n]; cnt = 1 + i % 4
    ret, freed = run_queue(tab, err, fence,
                           make_orig(1, count_after=cnt), tok, instr=ins)
    assert ret == 0 and freed == (cnt == 1)
    assert drain_releases(tab, fence, tok) == cnt - 1
ck(len(tab.close_log) == 1000 and tab.close_log == alloced
   and len(set(alloced)) == 1  # nomor sama dipakai ulang
   and len(tab.open) == open0 and tab.ebadf == []
   and tab.wrong_close == [] and err.printed == 0
   and ins.printed == 0,
   "fd 1000 frame count1-4 reuse slope0 nol-log")
# kasus 8: banjir mutasi luar pola 300x + donor
# 300x: nol log/ELOG, no-restore konsisten;
# restore normal sesudahnya tetap jalan
tab = FdTable(); err = ErrLog(); ins = Instr()
for i in range(300):
    tok = Token(3000 + i); n = tab.alloc(tok); fence = [1, n]
    run_queue(tab, err, fence, make_orig(17, count_after=4), tok,
              instr=ins)
    drain_releases(tab, fence, tok)
ck(err.printed == 0 and ins.printed == 0
   and len(tab.ebadf) == 300,
   "fd banjir k=17 x300 nol-log EBADF konsisten")
for i in range(300):
    fence = [0xf1234000, 1, 500 + i]
    w_bqp_queue_model(err, [0] * 11 + [fence], make_orig(2), ins)
ck(ins.printed == 0 and err.printed == 0,
   "fd banjir donor x300 snapshot ditolak nol-log")
tok = Token(4000); n = tab.alloc(tok); fence = [1, n]
ret, freed = run_queue(tab, err, fence,
                       make_orig(1, count_after=4), tok, instr=ins)
drain_releases(tab, fence, tok)
ck(ret == 0 and not freed and tab.close_log[-1] == n
   and n not in tab.open and err.printed == 0
   and ins.printed == 0,
   "fd restore count4 normal sesudah banjir nol-log")
# kasus 10: source assert kandidat (urutan + guard)
qblk = src[src.index("static int w_bqp_queue"):]
qblk = qblk[:qblk.index("static int w_bqp_dequeue")]
ck("void *fence = in ? (void *)W(in, 44) : (void *)0;" in qblk,
   "src W(in,44)")
ck(qblk.index("fd_before = WI(fence, 4);")
   < qblk.index("ret = fn(self, slot, in, out);")
   < qblk.index("((int *)fence)[1] = fd_before;"),
   "src urutan snapshot<orig<restore")
ck("W(fence, 0) >= 1u && W(fence, 0) <= 0x10000u &&" in qblk
   and "WI(fence, 4) >= 0" in qblk,
   "src guard snapshot count1..0x10000 fd>=0 setara FT")
ck("W(fence, 0) >= 1u && W(fence, 0) <= 16u &&" in qblk
   and "fd_after > fd_before && fd_after - fd_before <= 16" in qblk
   and "W(fence, 0) == 1u" not in qblk,
   "src guard restore count 1..16, guard lama ==1 absen")
ck("INSTR" not in src and "g_instr" not in src
   and "fence fd mutate" not in qblk,
   "src logging instrumentasi absen total")
ck("g_ft_seq" not in src and "g_ft_log" not in src
   and "seq < 4" not in src and "seen ==" not in src
   and "__sync_fetch_and_add" not in src,
   "src counter seq/cap instrumentasi absen")
ck("W(fence, 8)" not in qblk and "WI(fence, 8)" not in qblk
   and "rej" not in qblk and "fdF" not in qblk
   and "restore = -1" not in qblk,
   "src baca w8/rej/fdF/flag instrumentasi absen")
ck(src.count("FenceTimeC1") == 4 and "FenceTimeD1" not in src
   and src.count("__android_log_print") == 1,
   "src interpose FenceTime ctor saja, log hanya ELOG macro")
ck(not re.search(r"\b(dup|close|dup2|fcntl)\s*\(", src),
   "src nol close/dup/fcntl kandidat")
cblk = src[src.index("static int w_bqp_cancel"):]
ck("return fn(self, slot, fence);" in cblk[:400],
   "src cancel leg passthrough tidak digabung")
# kasus 11: ELF string baru + rc/strip basis tidak berubah
ck(b"INSTR" not in so and b"seq=%d" not in so
   and b"caller_off" not in so
   and b"fence fd mutate" not in so,
   "ELF string instrumentasi absen total")
ck(sha(LOGS / "strip_bqfix_fd2_20261220/libgbs_bqfix.c")
   == "b1e4c9ecc24c79401905569fffe5bec18c54fc1d137efc92deec1c376e39bd03",
   "source kandidat2a basis tidak diubah b1e4c9ec")
ck(sha(LOGS / "strip_bqfix_fd2_20261220/libgbs_bqfix.so")
   == "0e46b9bd695981f2ad81e7239bd38b7438c5d5d2ee93567cc634a5710768138c",
   "so kandidat2a basis tidak diubah 0e46b9bd")
ck(sha(HERE / "zz_s6_omx_bqfix.rc")
   == "fdc02934e558d28c102b7c04174e58c8f2454cc5dfa6feb9ae2abeb4ff100e1d",
   "rc tidak berubah fdc02934")
ck(sha(LOGS / "strip_bqfix_20261220/libgbs_bqfix.c")
   == "9360959640dc3b8dde78185ae5addfa5a530af8c86206343f7f51a9659f2b3af",
   "source strip basis tidak diubah 93609596")
ck(sha(LOGS / "strip_bqfix_20261220/libgbs_bqfix.so")
   == "b7bd0fbc666ea807be1ca8df578301ac3334ddb9c9d9aef099a1620ad2c7ea07",
   "so strip basis tidak diubah b7bd0fbc")
ck(sha(LOGS / "strip_bqfix_fd_20261220/libgbs_bqfix.c")
   == "9ff442237326254cb40db35339badcae8b6d41790bb509341095a029d8714580",
   "source kandidat1 basis tidak diubah 9ff44223")
ck(sha(LOGS / "strip_bqfix_fd_20261220/libgbs_bqfix.so")
   == "3d9112eb2959a3297c4e50eb74cfbfff45aba75840adf8e7299f57a6cd807caa",
   "so kandidat1 basis tidak diubah 3d9112eb")

# ================= model FenceTime ctor interpose (FT) =================
# Transkripsi id_fencetime_ctor: vendor [count,fd] ->
# state fd==-1?1:0, mFence=fence, signal state1?-1:MAX,
# inc count[0]; donor [vptr,count,fd] -> forward orig
# donor (state [fence+8], inc [fence+4]); NULL replika.
def ft_ctor(words, orig=True):
    # words None=NULL fence; list dimutasi; return dict FT
    if words is None:
        return {"state":1,"mFence":None,"sig":-1,"vendor":1}
    c0, fd0 = words[0], words[1]
    vendor = 1 <= c0 <= 0x10000 and fd0 >= -1
    if vendor:
        state = 1 if fd0 == -1 else 0
        words[0] += 1
        return {"state":state,"mFence":words,
                "sig":-1 if state==1 else 0x7fffffffffffffff,
                "vendor":1}
    if not orig:
        return {"state":1,"mFence":None,"sig":-1,"vendor":0}
    state = 1 if words[2] == -1 else 0
    words[1] += 1  # donor inc [fence+4]=count donor
    return {"state":state,"mFence":words,
            "sig":-1 if state==1 else 0x7fffffffffffffff,
            "vendor":0}
w=[1,100]; ft=ft_ctor(w)
ck(w==[2,100] and ft["state"]==0 and ft["sig"]==0x7fffffffffffffff,
   "FT vendor fd100 inc count1->2 fd utuh state0 sigMAX")
w=[3,-1]; ft=ft_ctor(w)
ck(w==[4,-1] and ft["state"]==1 and ft["sig"]==-1,
   "FT vendor fd-1 numFds0 inc count state1 sig-1")
ft=ft_ctor(None)
ck(ft=={"state":1,"mFence":None,"sig":-1,"vendor":1},
   "FT fence NULL replika state1")
w=[0xf16b0000,2,100]; ft=ft_ctor(w)
ck(w==[0xf16b0000,3,100] and ft["vendor"]==0 and ft["state"]==0,
   "FT donor vptr forward inc count donor fd utuh")
w=[0xf16b0000,2,-1]; ft=ft_ctor(w)
ck(w[1]==3 and ft["state"]==1, "FT donor fd-1 forward state1")
w=[0xf16b0000,2,100]; ft=ft_ctor(w,orig=False)
ck(w==[0xf16b0000,2,100] and ft["mFence"] is None and ft["state"]==1,
   "FT donor orig missing fail-closed invalid utuh")
# 450 frame vendor: FT inc count, release vendor dec
# berurutan close [N] tepat 1x, slope0 nol EBADF
closed=[]; leaked=0
for i in range(450):
    fd=1000+i; w=[1,fd]; ft_ctor(w)  # count2
    w[0]-=1  # TW cleanup dec
    w[0]-=1  # release terakhir (slot/item/FT gabungan net)
    if w[0]==0: closed.append(w[1])
    else: leaked+=1
ck(closed==list(range(1000,1450)) and leaked==0,
   "FT 450 frame close N tepat 1x slope0")
# source asserts FT exact
ftblk=src[src.index("id_fencetime_ctor(void *self"):]
ck("c0 >= 1u && c0 <= 0x10000u && fd0 >= -1" in ftblk
   and "__sync_add_and_fetch((int *)fence, 1)" in ftblk
   and "((void **)self)[2] = fence" in ftblk
   and "0x7fffffff" in ftblk,
   "src FT diskriminator vendor inc count mFence signal")
ck("INSTR" not in ftblk and "g_ft_log" not in ftblk
   and "g_ft_seq" not in ftblk
   and "__builtin_return_address" not in ftblk
   and "W(fence, 8)" not in ftblk,
   "src FT log/caller_off/w8 instrumentasi absen")
ck(ftblk.count("orig==shim") == 2
   and 'dlopen("libui.so", RTLD_NOW | RTLD_NOLOAD)' in ftblk
   and "RTLD_NEXT" in ftblk,
   "src FT resolve orig libui NOLOAD+RTLD_NEXT guard shim x2")
ck(b"INSTR" not in so and b"FenceTimeC1" in so,
   "ELF nol INSTR, ekspor FenceTime tetap")
ck(sha(LOGS / "strip_bqfix_instr_20261220/libgbs_bqfix.c")
   == "d3efe32fdf8d9a935fabb50f750979533cede64ec4896eba6d0b5cbb4e07c6f9",
   "source instr basis tidak diubah d3efe32f")
ck(sha(LOGS / "strip_bqfix_instr_20261220/libgbs_bqfix.so")
   == "443435a3dc61ac8a6e1fdf47c15e2b62f9dfb63f5f224486cdfc9faa44fca0d2",
   "so instr basis tidak diubah 443435a3")
ck(sha(LOGS / "strip_bqfix_ft_20261220/libgbs_bqfix.c")
   == "5deb84537abd5d4947d1e440a0aaa2615cc487f631c23b3ba8eaa406cfd52900",
   "source FT basis tidak diubah 5deb8453")
ck(sha(LOGS / "strip_bqfix_ft_20261220/libgbs_bqfix.so")
   == "c082e0da1b5bcf16ced6ca96258a35612e52f76b6257f94fa28c4d4cec236740",
   "so FT basis tidak diubah c082e0da")
print(f"SIM_FT_STRIP OK checks={N} "
      f"(regresi_strip={N_REG} +final={N - N_REG} +fix5 195 +QA 174)")
