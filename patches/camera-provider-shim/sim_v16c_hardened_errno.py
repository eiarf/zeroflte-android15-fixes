# Sim v16c hardened-errno vs hardened ea3bc08e: fix __errno bionic +
# model keputusan C hardened (tidak berubah) +
# assert marker source + perilaku lama yang wajib tidak berubah.
import pathlib
here = pathlib.Path(__file__).parent
src = (here / "libhonor_camera_tags.c").read_text()
v16c = (here.parent / "camera_honor_tag_shim_v16c/libhonor_camera_tags.c").read_text()
for m in ("0x03141592u", "nh[1] + nh[2] != 39", "nh[1] < 1 || nh[1] > 3",
          "fd < 3 || fd > 1048575", "reason=%d", "mask=%d",
          "g_v16_orig_cache[3]", "v16_fname_is_impl", "p[len] == 0",
          "__ATOMIC_RELEASE", "__ATOMIC_ACQUIRE",
          "__sync_bool_compare_and_swap(&g_v16_orig_cache[impl]",
          "fence-dup", "fence-badfd", "seen[nseen++] = acq",
          "copy dibangun utuh", "free(copy);"):
    assert m in src, m
for m in ("extern int *__errno(void);", "*__errno() == 4 /*EINTR*/",
          "r, *__errno(), e + 1"):
    assert m in src, m
for gone in ("g_v16_orig_free_buffer", "nh[1] > 8 || nh[2] < 0",
             "__errno_location"):
    assert gone not in src, gone
# urutan vF tetap: log -> vF -> stabilize; v14/v15 utuh
i = src.index("v3_log_request(request);")
assert src.index("vF_close_acquire(request);", i) < src.index("v6_stabilize(request);", i)
for m in ("v14_force_gain", "nh[36] = 0; nh[37] = 0; nh[38] = 0;"):
    assert m in src and m in v16c, m
# publish sesudah build: malloc/dup sebelum reserve, release sebelum slot
assert src.index("void *copy = malloc") < src.index("int idx = __sync_fetch_and_add(&g_v6_n, 1);")
assert src.index("__atomic_store_n(&g_v6_table[idx].copy") < src.index("*slot = copy;", src.index("__atomic_store_n(&g_v6_table[idx].copy"))

MAGIC = 0x03141592
def handle(fds=(206, 207), ints=37, magic=MAGIC, pads=None, ver=12):
    nh = [0] * 42
    nh[0], nh[1], nh[2] = ver, len(fds), ints
    for k, fd in enumerate(fds): nh[3 + k] = fd
    for k in range(3 + len(fds), 6): nh[k] = -1
    if pads:
        for k, v in pads.items(): nh[k] = v
    nh[6] = magic
    return nh
def validate(nh, align=0):  # persis v16_manual_validate
    if align & 3: return 1
    if nh[0] != 12: return 2
    if nh[1] < 1 or nh[1] > 3: return 3
    if nh[1] + nh[2] != 39: return 4
    if nh[6] != MAGIC: return 5
    for k in range(3 + nh[1], 6):
        if nh[k] != -1: return 6
    for k in range(nh[1]):
        fd = nh[3 + k]
        if fd != -1 and (fd < 3 or fd > 1048575): return 7
        if fd >= 0 and fd in nh[3:3 + k]: return 8
    return 0
vcases = [
    (handle(), 0), (handle((206,), 38), 0),          # preview 2+37, BLOB 1+38
    (handle((206, 207, 208), 36), 0), (handle((-1,), 38), 0),
    (handle((1048575,), 38), 0),
    (handle(), 1),                                   # align (align=1 di bawah)
    (handle(ver=11), 2), (handle((), 39), 3), (handle((1,2,3,4), 35), 3),
    (handle((206, 207), 36), 4), (handle((206,), 37), 4),
    (handle(magic=0), 5), (handle(magic=0x03141593), 5),
    (handle((206,), 38, pads={4: 207}), 6), (handle(pads={5: 0}), 6),
    (handle((0, 207)), 7), (handle((2, 207)), 7), (handle((-2, 207)), 7),
    (handle((1048576,), 38), 7), (handle((206, 206)), 8),
]
for n, (nh, want) in enumerate(vcases):
    got = validate(nh, align=1 if n == 5 else 0)
    assert got == want, (n, got, want)

# --- freeBuffer: mask parsial aman (pilih +10 -> +c -> +8), mask0 manual ---
def fb(handle_, is_copy, mask, orig, valid=True):
    if handle_ is None: return "null-return"
    if is_copy: return "copy-swallow"
    if mask == 0: return "manual" if valid else "invalid-swallow"
    if orig: return "passthrough-orig"
    return "manual" if valid else "invalid-swallow"
assert fb(None, False, 0, False) == "null-return"
assert fb("h", True, 7, True) == "copy-swallow"
for mask in (1, 2, 3, 4, 5, 6, 7):  # semua parsial: orig dipilih non-null
    assert fb("h", False, mask, True) == "passthrough-orig", mask
assert fb("h", False, 0, True) == "manual"
assert fb("h", False, 0, True, valid=False) == "invalid-swallow"
assert fb("h", False, 7, False) == "manual"
assert fb("h", False, 7, False, valid=False) == "invalid-swallow"

# --- cache per-impl + suffix exact + prolog + revalidasi base ---
def fname_impl(fname):
    for base, impl in (("camera.device@3.2-impl.so", 0),
                       ("camera.device@1.0-impl.so", 1)):
        p = fname.find(base)
        while p >= 0:
            if p + len(base) == len(fname) and (p == 0 or fname[p-1] == "/"):
                return impl
            p = fname.find(base, p + 1)
    return 2
assert fname_impl("/vendor/lib/camera.device@3.2-impl.so") == 0
assert fname_impl("camera.device@1.0-impl.so") == 1
assert fname_impl("/vendor/lib/camera.device@3.2-impl.so.bak") == 2
assert fname_impl("/xcamera.device@3.2-impl.so") == 2
assert fname_impl("/camera.device@3.2-impl.so/evil.so") == 2
cache = [None, None, None]
def resolve(impl, base, prolog=True, fallback=None):
    if impl in (0, 1):
        if not prolog: return None          # dikenal+prolog gagal: tanpa fallback
        cand = base + (0x28a35 if impl == 0 else 0x1e1a9)
        cache[impl] = cand                   # CAS idempoten / revalidasi
        return cand
    if cache[2]: return cache[2]
    if fallback and prolog:
        cache[2] = fallback; return fallback
    return None
a32 = resolve(0, 0x100000); a10 = resolve(1, 0x200000)
assert a32 == 0x128a35 and a10 == 0x21e1a9 and cache[0] != cache[1]
assert resolve(1, 0x200000) == a10           # impl kedua tidak ketimpa pertama
assert resolve(0, 0x300000) == 0x328a35      # reload: base baru, cache lama dibuang
assert resolve(0, 0x300000, prolog=False) is None
assert resolve(2, 0, fallback=0x400001) == 0x400001
assert resolve(2, 0, fallback=0x500001) == 0x400001  # fallback terisolasi slot2
cache[2] = None
assert resolve(2, 0, fallback=0x400001, prolog=False) is None

# --- vF dedupe/badfd: model persis urutan C ---
POLLIN, POLLHUP, POLLNVAL = 1, 16, 0x20
def vf(bufs):
    closed, timeout, err, dup, badfd, out, seen = [], 0, 0, 0, 0, [], []
    for acq, res in bufs:
        if acq < 0: out.append(acq); continue
        if acq in seen: out.append(-1); dup += 1; continue
        seen.append(acq)
        if acq < 3 or acq > 1048575: out.append(-1); err += 1; badfd += 1; continue
        r, rev = res
        if r > 0 and rev & POLLNVAL: out.append(-1); err += 1
        elif r > 0 and rev & 0x1b: closed.append(acq); out.append(-1)
        elif r == 0: timeout += 1; out.append(acq)
        else: err += 1; out.append(acq)
    return closed, timeout, err, dup, badfd, out
assert vf([(-1, None)]) == ([], 0, 0, 0, 0, [-1])
assert vf([(206, (1, POLLIN))]) == ([206], 0, 0, 0, 0, [-1])
assert vf([(206, (1, POLLIN)), (206, (1, POLLIN))]) == ([206], 0, 0, 1, 0, [-1, -1])
# dup sesudah timeout: field pertama tetap pemilik, dup -1 tanpa close
assert vf([(206, (0, 0)), (206, (1, POLLIN))]) == ([], 1, 0, 1, 0, [206, -1])
assert vf([(0, (1, POLLIN)), (2, (1, POLLIN)), (1048576, (1, POLLIN))]) == \
    ([], 0, 3, 0, 3, [-1, -1, -1])
assert vf([(207, (1, POLLNVAL))]) == ([], 0, 1, 0, 0, [-1])
assert vf([(208, (0, 0))]) == ([], 1, 0, 0, 0, [208])
c, t, e, d, b, o = vf([(200 + k, (1, POLLIN)) for k in range(172)])
assert len(c) == 172 and (t, e, d, b) == (0, 0, 0, 0)

# --- race v6 publish: copy tak terlihat HAL sebelum publish+slot ---
class V6:
    def __init__(self, cap=2): self.cap, self.table, self.slot = cap, [], None
    def build(self, copy_, dup_ok=True):
        if not dup_ok: return "dup-fail-freed"       # tidak publish, tidak escape
        if len(self.table) >= self.cap: return "cap-disposed"  # close dup+free
        self.table.append(copy_)                     # release publish
        self.slot = copy_                            # baru sesudah publish
        return "published"
    def is_copy(self, h): return h in self.table
v = V6()
assert not v.is_copy("copyA") and v.slot is None     # sedang dibangun: HAL belum pegang
assert v.build("copyA") == "published" and v.is_copy("copyA") and v.slot == "copyA"
assert v.build("copyB", dup_ok=False) == "dup-fail-freed" and not v.is_copy("copyB")
assert v.build("copyC") == "published"
assert v.build("copyD") == "cap-disposed" and not v.is_copy("copyD") and v.slot == "copyC"
# --- errno bionic: poll EINTR retry persis do/while C, err lain berhenti ---
def poll_retry(results):  # results: list (r, errno)
    calls = 0
    while True:
        r, e = results[calls]; calls += 1
        if not (r < 0 and e == 4):
            return r, e, calls
assert poll_retry([(1, 0)]) == (1, 0, 1)
assert poll_retry([(-1, 4), (1, 0)]) == (1, 0, 2)          # EINTR sekali retry
assert poll_retry([(-1, 4), (-1, 4), (0, 0)]) == (0, 0, 3)  # EINTR beruntun
assert poll_retry([(-1, 9)]) == (-1, 9, 1)                  # EBADF: fence-err, errno terlog
assert poll_retry([(-1, 4), (-1, 22)]) == (-1, 22, 2)
print(f"SIM_V16C_HARDENED_ERRNO_OK validate_cases={len(vcases)} mask_cases=7 "
      f"cache_cases=8 vf_cases=8 race_cases=5 errno_cases=5")
