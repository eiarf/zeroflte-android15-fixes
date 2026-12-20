/* libgbs_bqfix: fix video encoder-surface untuk
 * vendor.media.omx (32-bit) via LD_PRELOAD khusus omx.
 * Strip final kandidat FenceTime (source 5deb8453,
 * .so c082e0da, terbukti di HP 2026-12-20: video
 * rear 15dtk omxFd 8 -> 74 steady, settle 64/64,
 * slope per-frame berhenti; foto/Beauty/NIGHT PASS):
 * delta HANYA logging instrumentasi dicabut (counter
 * seq/cap, baca kata w8, caller_off, dua call site
 * log instrumentasi di queue + FenceTime ctor).
 * Seluruh mekanisme fungsional dipertahankan persis.
 * Hash baru wajib QA tertulis + gate HP bertahap
 * sebelum bake; bukti c082e0da tidak otomatis
 * pindah ke biner ini.
 *
 * Empat mekanisme fungsional:
 * 1. COW rect di conversion::convertTo: predicate exact
 *    caller_off==0x27813 di bqhelper, dmgSize1, owns1,
 *    rect 0,0,-1,-1 -> salinan stack 88B HIDL QBI,
 *    rect 0,0,W,H, nol tulis memori parcel (parcel
 *    hwbinder read-only). Dims W/H dari BQP.request
 *    (gb+40/+44, packed W<<16|H, owner/gen, conflict
 *    latch fail-closed, clear di disconnect owner/
 *    conflict party). Predicate gagal: hidl_in
 *    diteruskan utuh.
 * 2. Fence::unflatten: diskriminator vendor
 *    this[1]==-1 && this[0]<=0x10000 dievaluasi sebelum
 *    cek orig; vendor -> replika VNDK31 STEAL
 *    this[1]=fds[0] (nol dup/close oleh shim),
 *    negatif -12/-22 exact, jalan tanpa orig.
 *    Non-vendor -> forward orig hasil resolve sekali
 *    dlopen("libui.so", RTLD_NOW|RTLD_NOLOAD)+dlsym,
 *    fallback RTLD_NEXT, guard orig==shim dua jalur;
 *    tanpa orig fail-closed -38 argumen utuh.
 * 3. FenceTime ctor interpose (akar leak fd): PLT UND
 *    di bqhelper, diskriminator vendor count[0]
 *    1..0x10000 && fd[4]>=-1 (atau fence NULL) ->
 *    replika vendor: state dari fd, mFence this+8,
 *    signalTime this+16, inc atomik count[0] (BUKAN
 *    field fd[4] seperti donor libui yang menggeser
 *    N->N+1 dan membocorkan N 1 fd/queue). Donor
 *    [vptr,count,fd] -> forward orig donor utuh
 *    (resolve libui NOLOAD + RTLD_NEXT, guard
 *    orig==shim); tanpa orig konstruksi invalid
 *    fail-visible. Dtor emplace vendor sudah benar
 *    (dec count, close fd di release terakhir),
 *    nol interpose dtor.
 * 4. BQP vtable clone + identity failstop: clone
 *    fail-closed (header/slot/Thumb exact vs bqhelper
 *    705087fa; vendor lib berubah = predicate/clone
 *    wajib revalidasi), obj_reset di BQP ctor,
 *    patch_bqp susulan dari getHGBP/B2H ctor wajib
 *    reset-entry + vptr clone, GBS.configure{,64}
 *    return -38 bila patch/reset/identity gagal.
 *    Slot clone request capture dims, disconnect clear
 *    dims; queue snapshot+restore fd (guard count
 *    akhir 1..16, delta +1..+16) dipertahankan
 *    persis: no-op bila mekanisme 3 jalan (fd tidak
 *    lagi termutasi), penyelamat bila clone queue
 *    terlewati tapi ctor donor tetap inc fd;
 *    dequeue/setMax/query/connect/cancel passthrough.
 *
 * Logging: error-only saja, tag GbsBqFix, cap global
 * 16 (failstop/orig-missing/clone-patch fail),
 * steady-state nol I/O. Ekspor exact 8: BQP ctor,
 * B2H ctor, getHGBP, convertTo, configure,
 * configure64, Fence unflatten, FenceTime ctor.
 * Tanpa constructor init (crash liblog argv0 terbukti
 * di iterasi awal shim ini).
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <android/log.h>
typedef unsigned long long uint64_t;
typedef long long int64_t;

/* Error-only log, cap global 16: failstop/orig-missing
 * tetap terdiagnosis di lapangan, steady-state nol I/O. */
static int g_err_logs;
#define ELOG(...) do { \
    if (__sync_add_and_fetch(&g_err_logs, 1) <= 16) \
        __android_log_print(ANDROID_LOG_ERROR, "GbsBqFix", \
                            __VA_ARGS__); \
} while (0)

static unsigned W(const void *p, unsigned off) {
    return p ? *(const unsigned *)((const char *)p + off) : 0;
}
static int WI(const void *p, unsigned off) { return (int)W(p, off); }

/* ---------- orig resolution (explicit bqhelper handle) */
static void *orig(const char *name) {
    static void *h;
    void *p;
    if (!h) h = dlopen("/vendor/lib/libstagefright_bufferqueue_helper_vendor.so", 2);
    p = h ? dlsym(h, name) : (void *)0;
    if (!p) ELOG("orig missing %s err=%s", name, dlerror());
    return p;
}
/* vendor lib layout constants (extracted lib sha256 705087fa) */
#define OFF_BQP_QUEUE   0x347a9u
#define OFF_BQP_SETMAX  0x32861u
#define OFF_BQP_VPTR    0x45698u /* _ZTV BQP 0x45690 + 8 */
static unsigned g_base; /* bqhelper load base, 0 = unknown/disabled */
static int g_layout_ok = -1;
static int g_identity_fail_fwd; /* mirrored into g_identity_fail at configure */
static unsigned base_addr(void) {
    void *q, *s;
    if (g_layout_ok >= 0) return g_base;
    q = orig("_ZN7android19BufferQueueProducer11queueBufferEiRKNS_22IGraphicBufferProducer16QueueBufferInputEPNS1_17QueueBufferOutputE");
    s = orig("_ZN7android19BufferQueueProducer25setMaxDequeuedBufferCountEi");
    if (q && s && (unsigned)q - (unsigned)s == OFF_BQP_QUEUE - OFF_BQP_SETMAX) {
        g_base = (unsigned)q - OFF_BQP_QUEUE;
        g_layout_ok = 1;
    } else {
        g_layout_ok = 0;
        g_identity_fail_fwd = 1;
        ELOG("layout MISMATCH q=%p s=%p identity FAIL failstop_armed=1", q, s);
    }
    return g_base;
}

/* ---------- per-object identity state
 * Keyed by self, no destructor hook: address reuse in one omx
 * session must not inherit state. obj_reset() after a
 * successful orig BQP ctor clears + re-generations the entry
 * and marks reset_done; obj_for() is lazy lookup for wrappers
 * and only creates/resets on first sight or kind mismatch
 * (reset_done stays 0, so a lazy entry never satisfies the
 * patch_bqp susulan check). Table full (24) is fail-stop:
 * live entries are never displaced or aliased, miss+full arms
 * g_identity_fail and returns g_obj_overflow (gen 0). */
struct obj {
    void *self;
    int kind; /* 2=BQP, 0=overflow/invalid */
    unsigned gen; /* monotonic, != 0 for a live entry */
    int reset_done; /* 1 only from obj_reset at BQP ctor */
};
static struct obj g_objs[24];
static struct obj g_obj_overflow;
static int g_obj_lock;
static unsigned g_obj_gen; /* only touched under g_obj_lock */
static int g_bqp_patch_ok;
static int g_bqp_reset_ok;
static int g_identity_fail;
static void obj_lock(void) {
    while (__sync_lock_test_and_set(&g_obj_lock, 1)) { }
}
static void obj_clear_locked(struct obj *o, void *self, int kind) {
    o->self = self;
    o->kind = kind;
    o->gen = ++g_obj_gen;
    if (!o->gen) o->gen = ++g_obj_gen; /* wrap: 0 = no entry */
    o->reset_done = 0;
}
/* Single static overflow object, re-armed on every miss+full
 * return: state invalid, gen 0, kind 0. */
static struct obj *obj_overflow_locked(void) {
    struct obj *o = &g_obj_overflow;
    o->self = (void *)0;
    o->kind = 0;
    o->gen = 0;
    o->reset_done = 0;
    return o;
}
static void obj_arm_overflow(void *self, int kind) {
    g_identity_fail = 1;
    g_identity_fail_fwd = 1;
    ELOG("obj_table_full self=%p kind=%d identity_invalid=1 "
         "overflow=1 gen=0 failstop_armed=1", self, kind);
}
/* Slot for self under lock: exact match, else first free,
 * else NULL (table full). Never aliases g_objs[0], never
 * displaces a live entry. */
static struct obj *obj_slot_locked(void *self, int *is_match) {
    int i, free_i = -1;
    *is_match = 0;
    for (i = 0; i < 24; i++) {
        if (g_objs[i].self == self) { *is_match = 1; return &g_objs[i]; }
        if (!g_objs[i].self && free_i < 0) free_i = i;
    }
    if (free_i >= 0) return &g_objs[free_i];
    return (struct obj *)0;
}
static struct obj *obj_for(void *self, int kind) {
    int is_match, overflow = 0;
    struct obj *r;
    obj_lock();
    r = obj_slot_locked(self, &is_match);
    if (!r) {
        r = obj_overflow_locked();
        overflow = 1;
    } else if (!is_match) {
        obj_clear_locked(r, self, kind);
    } else if (r->kind != kind) {
        /* Address reused as a different class without a ctor
         * reset: start clean. */
        obj_clear_locked(r, self, kind);
    }
    /* Same-kind match keeps its state untouched. */
    __sync_lock_release(&g_obj_lock);
    if (overflow) obj_arm_overflow(self, kind);
    return r;
}
/* BQP ctor, after orig succeeds and before patch_bqp:
 * unconditional reset/generation for self. Returns the new
 * gen, or 0 on table-full overflow (fail-stop armed,
 * overflow object, no live entry touched). */
static unsigned obj_reset(void *self, int kind) {
    int is_match, overflow = 0;
    struct obj *r;
    unsigned gen;
    obj_lock();
    r = obj_slot_locked(self, &is_match);
    if (!r) {
        r = obj_overflow_locked();
        overflow = 1;
    } else {
        obj_clear_locked(r, self, kind);
        r->reset_done = 1;
    }
    gen = r->gen;
    __sync_lock_release(&g_obj_lock);
    if (overflow) obj_arm_overflow(self, kind);
    return gen;
}
/* Reset-entry check for patch_bqp: a kind=2 entry stamped
 * reset_done by obj_reset, gen nonzero (and == expect_gen
 * when expect_gen != 0, the ctor path). Lazy obj_for entries
 * and overflow never satisfy this. */
static int obj_reset_entry_ok(void *self, unsigned expect_gen,
                              unsigned *gen_out) {
    int i, ok = 0;
    unsigned gen = 0;
    obj_lock();
    for (i = 0; i < 24; i++) {
        if (g_objs[i].self == self) {
            gen = g_objs[i].gen;
            ok = g_objs[i].kind == 2 && g_objs[i].reset_done &&
                 gen && (!expect_gen || gen == expect_gen);
            break;
        }
    }
    __sync_lock_release(&g_obj_lock);
    if (gen_out) *gen_out = gen;
    return ok;
}

/* Dims state: ONE packed word W<<16|H plus owner self/gen
 * and conflict latch, all guarded by g_obj_lock so convertTo
 * reads packed+state as one consistent snapshot (packed read
 * exactly once) and capture/disconnect transitions cannot
 * tear W/H. g_dims_state: 0=unknown, 1=valid, 2=conflict.
 * Capture: w_bqp_request ret==0 only, gb w+40/h+44,
 * 16<=W,H<=8192, owner gen nonzero; insane or ownerless
 * capture creates/refreshes nothing. Same owner/gen may
 * refresh dims. Different owner/gen with SAME dims: no
 * conflict, first owner kept. Different owner/gen with
 * DIFFERENT dims while valid: latch conflict (fail-closed,
 * no COW) until w_bqp_disconnect of owner or conflict party
 * clears valid+conflict. */
static unsigned g_dims_packed; /* W<<16|H, 0 = none */
static void *g_dims_owner;
static unsigned g_dims_owner_gen;
static int g_dims_state; /* 0 unknown 1 valid 2 conflict */
static unsigned g_dims_conflict_packed;
static void *g_dims_conflict_owner;
static unsigned g_dims_conflict_gen;
static int dims_sane_packed(unsigned packed) {
    unsigned w = packed >> 16, h = packed & 0xffffu;
    return w >= 16u && w <= 8192u && h >= 16u && h <= 8192u;
}
static void capture_dims(void *owner, unsigned owner_gen,
                         const void *gb) {
    unsigned w, h, packed;
    if (!gb || !owner || !owner_gen) return;
    w = W(gb, 40); h = W(gb, 44);
    if (w < 16u || w > 8192u || h < 16u || h > 8192u) return;
    packed = (w << 16) | h;
    obj_lock();
    if (g_dims_state == 0) {
        g_dims_packed = packed; g_dims_owner = owner;
        g_dims_owner_gen = owner_gen;
        g_dims_state = 1;
    } else if (g_dims_state == 1 &&
               owner == g_dims_owner && owner_gen == g_dims_owner_gen) {
        g_dims_packed = packed; /* refresh */
    } else if (g_dims_state == 1 && packed == g_dims_packed) {
        /* different owner, same dims: no conflict, keep owner */
    } else if (g_dims_state == 1) {
        g_dims_conflict_packed = packed;
        g_dims_conflict_owner = owner;
        g_dims_conflict_gen = owner_gen;
        g_dims_state = 2;
    }
    /* state==2: latched; further captures change nothing
     * until owner/conflict disconnect clears. */
    __sync_lock_release(&g_obj_lock);
}
/* Disconnect of dims owner or conflict party (exact self+gen)
 * clears valid+conflict; any other disconnect leaves state.
 * Runs every disconnect. */
static void dims_disconnect_clear(void *owner, unsigned owner_gen) {
    obj_lock();
    if (g_dims_state != 0 &&
        ((owner == g_dims_owner && owner_gen == g_dims_owner_gen) ||
         (g_dims_state == 2 && owner == g_dims_conflict_owner &&
          owner_gen == g_dims_conflict_gen))) {
        g_dims_packed = 0; g_dims_owner = (void *)0;
        g_dims_owner_gen = 0;
        g_dims_conflict_packed = 0;
        g_dims_conflict_owner = (void *)0;
        g_dims_conflict_gen = 0;
        g_dims_state = 0;
    }
    __sync_lock_release(&g_obj_lock);
}

/* ---------- vtable clone machinery */
struct slotmap { int word; void *wrapper; unsigned orig_off; const char *name; };
static int g_clone_lock;
static void clone_lock(void) {
    while (__sync_lock_test_and_set(&g_clone_lock, 1)) { }
}
static void clone_unlock(void) { __sync_lock_release(&g_clone_lock); }

/* Copy orig primary vtable (nwords from vptr- hdr words before
 * vptr), replace mapped slots. Returns clone vptr or NULL
 * (fail-closed, object left alone). hdr = words before vptr
 * included in clone (offset-to-top/RTTI). Fail-closed checks,
 * all must pass: buffer capacity, exact header words, every
 * primary slot non-null with Thumb LSB=1, every mapped slot
 * exact orig offset, every wrapper Thumb LSB=1 (an ARM
 * wrapper must never be forced into Thumb state via |1).
 * Wrapper stored as-is. */
static void *make_clone(unsigned vptr_off, int hdr, int nwords,
                        int expect_nwords, const unsigned *hdr_expect,
                        const struct slotmap *map, int nmap,
                        unsigned *clone_buf, int buf_words,
                        const char *what) {
    unsigned base = base_addr();
    const unsigned *src;
    int i;
    if (!base || !clone_buf || nwords > buf_words || hdr < 0 ||
        nwords <= hdr || nwords != expect_nwords) {
        ELOG("clone %s FAIL base=%#x words=%d expect_words=%d buf=%d hdr=%d left alone",
             what, base, nwords, expect_nwords, buf_words, hdr);
        return (void *)0;
    }
    src = (const unsigned *)(base + vptr_off - hdr * 4);
    for (i = 0; i < hdr; i++) {
        if (src[i] != hdr_expect[i]) {
            ELOG("clone %s hdr[%d]=%#x expect=%#x FAIL left alone",
                 what, i, src[i], hdr_expect[i]);
            return (void *)0;
        }
    }
    for (i = hdr; i < nwords; i++) {
        if (!src[i] || !(src[i] & 1u)) {
            ELOG("clone %s slot%d=%#x null/even FAIL left alone",
                 what, i - hdr, src[i]);
            return (void *)0;
        }
    }
    for (i = 0; i < nmap; i++) {
        unsigned cur;
        if (map[i].word < 0 || hdr + map[i].word >= nwords) {
            ELOG("clone %s slot %s word=%d out of clone FAIL left alone",
                 what, map[i].name, map[i].word);
            return (void *)0;
        }
        cur = src[hdr + map[i].word];
        if (cur != base + map[i].orig_off) {
            ELOG("clone %s slot %s word=%d cur=%#x expect=%#x FAIL",
                 what, map[i].name, map[i].word, cur, base + map[i].orig_off);
            return (void *)0;
        }
        if (!map[i].wrapper || !((unsigned)map[i].wrapper & 1u)) {
            ELOG("clone %s slot %s wrapper=%p not Thumb FAIL left alone",
                 what, map[i].name, map[i].wrapper);
            return (void *)0;
        }
    }
    for (i = 0; i < nwords; i++) clone_buf[i] = src[i];
    for (i = 0; i < nmap; i++)
        clone_buf[hdr + map[i].word] = (unsigned)map[i].wrapper;
    return clone_buf + hdr;
}
static void patch_obj(void *obj, unsigned expect_vptr_off, void *clone_vptr,
                      const char *what) {
    unsigned base = base_addr();
    unsigned cur;
    if (!obj || !clone_vptr || !base) return;
    cur = W(obj, 0);
    if (cur == (unsigned)clone_vptr) return; /* already patched */
    if (cur != base + expect_vptr_off) {
        ELOG("patch %s obj=%p vptr=%#x expect=%#x FAIL left alone",
             what, obj, cur, base + expect_vptr_off);
        return;
    }
    *(unsigned *)obj = (unsigned)clone_vptr;
}

/* ================= BQP wrappers (vtable clone) =================
 * request capture dims + disconnect clear dims fungsional;
 * slot lain passthrough orig argumen/ret utuh. obj_for di
 * tiap wrapper mempertahankan perilaku tabel identity
 * (entry/mismatch/overflow failstop) persis fix5. */
typedef int (*bqp_queue_fn)(void *, int, const void *, void *);
typedef int (*bqp_dequeue_fn)(void *, int *, void *, unsigned, unsigned,
                              int, uint64_t, unsigned *, void *);
typedef int (*bqp_request_fn)(void *, int, void *);
typedef int (*bqp_connect_fn)(void *, const void *, int, int, void *);
typedef int (*bqp_disconnect_fn)(void *, int, int);
typedef int (*bqp_query_fn)(void *, int, int *);
typedef int (*bqp_setmax_fn)(void *, int);
typedef int (*bqp_cancel_fn)(void *, int, const void *);

static int w_bqp_queue(void *self, int slot, const void *in, void *out) {
    static bqp_queue_fn fn;
    void *fence = in ? (void *)W(in, 44) : (void *)0;
    int fd_before = -1, ret;
    (void)obj_for(self, 2);
    if (!fn) fn = (bqp_queue_fn)orig("_ZN7android19BufferQueueProducer11queueBufferEiRKNS_22IGraphicBufferProducer16QueueBufferInputEPNS1_17QueueBufferOutputE");
    if (!fn) { ELOG("BQP.queue orig NULL return -38"); return -38; }
    /* Fence vendor [count,fd] di QBI+44. Snapshot N
     * hanya bila bentuk vendor masuk akal: count
     * 1..0x10000 (donor [vptr,...] tertolak di sini),
     * fd >= 0 (numFds0 fd=-1: tidak ada yang ditutup). */
    if (fence && W(fence, 0) >= 1u && W(fence, 0) <= 0x10000u &&
        WI(fence, 4) >= 0)
        fd_before = WI(fence, 4);
    ret = fn(self, slot, in, out);
    /* Restore fd ke N sesudah orig bila termutasi pola
     * +1..+16 dan count akhir 1..16, sebelum release
     * mana pun membaca field untuk close. Dengan
     * interpose FenceTime fd tidak termutasi (no-op);
     * mutasi di luar pola tidak disentuh. */
    if (fd_before >= 0 && fence) {
        int fd_after = WI(fence, 4);
        if (W(fence, 0) >= 1u && W(fence, 0) <= 16u &&
            fd_after > fd_before && fd_after - fd_before <= 16)
            ((int *)fence)[1] = fd_before;
    }
    return ret;
}
static int w_bqp_dequeue(void *self, int *slot, void *fence, unsigned w,
                         unsigned h, int fmt, uint64_t usage,
                         unsigned *flags, void *delta) {
    static bqp_dequeue_fn fn;
    (void)obj_for(self, 2);
    if (!fn) fn = (bqp_dequeue_fn)orig("_ZN7android19BufferQueueProducer13dequeueBufferEPiPNS_2spINS_5FenceEEEjjiyPyPNS_22FrameEventHistoryDeltaE");
    if (!fn) { ELOG("BQP.dequeue orig NULL return -38"); return -38; }
    return fn(self, slot, fence, w, h, fmt, usage, flags, delta);
}
static int w_bqp_request(void *self, int slot, void *sp_gb) {
    static bqp_request_fn fn;
    struct obj *o = obj_for(self, 2);
    int ret;
    const void *gb;
    if (!fn) fn = (bqp_request_fn)orig("_ZN7android19BufferQueueProducer13requestBufferEiPNS_2spINS_13GraphicBufferEEE");
    if (!fn) { ELOG("BQP.request orig NULL return -38"); return -38; }
    ret = fn(self, slot, sp_gb);
    gb = sp_gb ? (const void *)W(sp_gb, 0) : (void *)0;
    if (!ret) capture_dims(self, o->gen, gb);
    return ret;
}
static int w_bqp_connect(void *self, const void *listener, int api,
                         int controlled, void *out) {
    static bqp_connect_fn fn;
    (void)obj_for(self, 2);
    if (!fn) fn = (bqp_connect_fn)orig("_ZN7android19BufferQueueProducer7connectERKNS_2spINS_17IProducerListenerEEEibPNS_22IGraphicBufferProducer17QueueBufferOutputE");
    if (!fn) { ELOG("BQP.connect orig NULL return -38"); return -38; }
    return fn(self, listener, api, controlled, out);
}
static int w_bqp_disconnect(void *self, int api, int mode) {
    static bqp_disconnect_fn fn;
    struct obj *o = obj_for(self, 2);
    int ret;
    if (!fn) fn = (bqp_disconnect_fn)orig("_ZN7android19BufferQueueProducer10disconnectEiNS_22IGraphicBufferProducer14DisconnectModeE");
    if (!fn) { ELOG("BQP.disconnect orig NULL return -38"); return -38; }
    ret = fn(self, api, mode);
    dims_disconnect_clear(self, o->gen);
    return ret;
}
static int w_bqp_query(void *self, int what, int *value) {
    static bqp_query_fn fn;
    (void)obj_for(self, 2);
    if (!fn) fn = (bqp_query_fn)orig("_ZN7android19BufferQueueProducer5queryEiPi");
    if (!fn) { ELOG("BQP.query orig NULL return -38"); return -38; }
    return fn(self, what, value);
}
static int w_bqp_setmax(void *self, int arg) {
    static bqp_setmax_fn fn;
    (void)obj_for(self, 2);
    if (!fn) fn = (bqp_setmax_fn)orig("_ZN7android19BufferQueueProducer25setMaxDequeuedBufferCountEi");
    if (!fn) { ELOG("BQP.setmax orig NULL return -38"); return -38; }
    return fn(self, arg);
}
static int w_bqp_cancel(void *self, int slot, const void *fence) {
    static bqp_cancel_fn fn;
    (void)obj_for(self, 2);
    if (!fn) fn = (bqp_cancel_fn)orig("_ZN7android19BufferQueueProducer12cancelBufferEiRKNS_2spINS_5FenceEEE");
    if (!fn) { ELOG("BQP.cancel orig NULL return -38"); return -38; }
    return fn(self, slot, fence);
}

/* BQP vtable words from vptr: request6 setMax7 dequeue9 queue13
 * cancel14 query15 connect16 disconnect17 (reloc-proven) */
static unsigned g_bqp_clone[45];
static void *bqp_clone_vptr(void) {
    static void *v;
    static const struct slotmap map[] = {
        {6,  (void *)w_bqp_request,    0x32709u, "request"},
        {7,  (void *)w_bqp_setmax,     0x32861u, "setMax"},
        {9,  (void *)w_bqp_dequeue,    0x32f21u, "dequeue"},
        {13, (void *)w_bqp_queue,      0x347a9u, "queue"},
        {14, (void *)w_bqp_cancel,     0x3556du, "cancel"},
        {15, (void *)w_bqp_query,      0x35965u, "query"},
        {16, (void *)w_bqp_connect,    0x35b35u, "connect"},
        {17, (void *)w_bqp_disconnect, 0x35f1du, "disconnect"},
    };
    static const unsigned hdr_expect[2] = {0u, 0u}; /* offset,RTTI */
    clone_lock();
    if (!v) v = make_clone(OFF_BQP_VPTR, 2, 43, 43, hdr_expect, map, 8,
                           g_bqp_clone, 45, "BQP");
    clone_unlock();
    return v;
}
static void patch_bqp(void *obj, int from_ctor, unsigned ctor_gen) {
    void *clone = bqp_clone_vptr();
    unsigned cur = obj ? W(obj, 0) : 0;
    unsigned entry_gen = 0;
    int reset_ok = obj ? obj_reset_entry_ok(obj,
                                            from_ctor ? ctor_gen : 0,
                                            &entry_gen) : 0;
    /* Ctor path: reset just ran for this self/gen, patch now.
     * Susulan path (getHGBP_V1/B2H mBase, repeated live BQP):
     * never reset, but require the reset entry AND an
     * already-clone vptr as proof the ctor path patched this
     * object. No reset record, a lazy entry, or an orig vptr
     * at a reused address (ctor interpose missed) is
     * obj_no_ctor fail-stop: do not patch, do not set
     * patch_ok for this object, configure returns -38. */
    if (!obj || !clone || !reset_ok ||
        (!from_ctor && cur != (unsigned)clone)) {
        g_identity_fail = 1;
        ELOG("obj_no_ctor self=%p identity_invalid=1 from_ctor=%d "
             "ctor_gen=%u entry_gen=%u reset_entry=%d vptr=%#x "
             "clone=%p failstop_armed=1",
             obj, from_ctor, ctor_gen, entry_gen, reset_ok, cur,
             clone);
        return;
    }
    if (from_ctor) {
        patch_obj(obj, OFF_BQP_VPTR, clone, "BQP");
        if (W(obj, 0) == (unsigned)clone) {
            g_bqp_patch_ok = 1;
            g_bqp_reset_ok = 1;
        } else {
            g_identity_fail = 1;
            ELOG("BQP patch required FAIL failstop_armed=1");
        }
    } else {
        /* Already clone + reset entry proven above: no-op. */
        g_bqp_patch_ok = 1;
        g_bqp_reset_ok = 1;
    }
}

/* ================= PLT interpose: ctors / getter / conversion */
typedef void *(*ctor_bqp_fn)(void *, const void *, int);
void *id_bqp_ctor(void *self, const void *sp_core, int consumer_sf)
    __asm__("_ZN7android19BufferQueueProducerC1ERKNS_2spINS_15BufferQueueCoreEEEb");
void *id_bqp_ctor(void *self, const void *sp_core, int consumer_sf) {
    static ctor_bqp_fn fn;
    void *r;
    unsigned gen;
    if (!fn) fn = (ctor_bqp_fn)orig("_ZN7android19BufferQueueProducerC1ERKNS_2spINS_15BufferQueueCoreEEEb");
    if (!fn) {
        ELOG("BQP.ctor orig NULL failstop_armed=1 identity_invalid=1");
        g_identity_fail = 1;
        return self;
    }
    r = fn(self, sp_core, consumer_sf);
    if (!r) {
        ELOG("BQP.ctor orig returned NULL failstop_armed=1 "
             "identity_invalid=1 self=%p", self);
        g_identity_fail = 1;
        return r;
    }
    /* Reset/generation AFTER the orig ctor succeeds, BEFORE
     * patch_bqp/publication, so a reused address can never
     * expose the dead object's state to this object's
     * wrappers, and a failed orig ctor never resets or
     * displaces anything. */
    gen = obj_reset(self, 2);
    patch_bqp(self, 1, gen);
    return r;
}
typedef void *(*ctor_b2h_fn)(void *, const void *);
void *id_b2h_ctor(void *self, const void *sp_base)
    __asm__("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducerC1ERKNS_2spINS_22IGraphicBufferProducerEEE");
void *id_b2h_ctor(void *self, const void *sp_base) {
    static ctor_b2h_fn fn;
    void *r;
    if (!fn) fn = (ctor_b2h_fn)orig("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducerC1ERKNS_2spINS_22IGraphicBufferProducerEEE");
    if (!fn) { ELOG("B2H.ctor orig NULL return self"); return self; }
    r = fn(self, sp_base);
    /* B2H vptr sendiri tidak di-clone (CFI caller belum
     * terbukti); mBase BQP-nya yang di-patch susulan. */
    if (sp_base) patch_bqp((void *)W(sp_base, 0), 0, 0);
    return r;
}
typedef void *(*get_hgbp_fn)(void *, void *);
void *id_get_hgbp(void *sret, void *self)
    __asm__("_ZNK7android19GraphicBufferSource30getHGraphicBufferProducer_V1_0Ev");
void *id_get_hgbp(void *sret, void *self) {
    static get_hgbp_fn fn;
    void *r, *tw;
    if (!fn) fn = (get_hgbp_fn)orig("_ZNK7android19GraphicBufferSource30getHGraphicBufferProducer_V1_0Ev");
    if (!fn) {
        ELOG("GBS.getHGBP orig NULL failstop_armed=1");
        g_identity_fail = 1;
        if (sret) *(unsigned *)sret = 0;
        return sret;
    }
    r = fn(sret, self);
    tw = sret ? (void *)W(sret, 0) : (void *)0;
    /* TW vptr tidak di-clone (CFI caller BnHw belum
     * terbukti); mBase BQP-nya yang di-patch susulan. */
    if (tw) patch_bqp((void *)W(tw, 4), 0, 0);
    return r;
}
typedef int (*convert_qbi_fn)(void *, const void *);
int id_convert_qbi(void *gui_out, const void *hidl_in)
    __asm__("_ZN7android10conversion9convertToEPNS_22IGraphicBufferProducer16QueueBufferInputERKNS_8hardware8graphics11bufferqueue4V1_022IGraphicBufferProducer16QueueBufferInputE");
int id_convert_qbi(void *gui_out, const void *hidl_in) {
    static convert_qbi_fn fn;
    int ret;
    /* COW buffers: stack, writable, live exactly for the
     * orig call below. copy_qbi = 88B HIDL QBI (22 words);
     * copy_rect = full rect. */
    unsigned copy_qbi[22];
    int copy_rect[4];
    const void *orig_in = hidl_in;
    /* Caller predicate computed EVERY call. */
    unsigned caller = (unsigned)__builtin_return_address(0);
    unsigned base = base_addr();
    unsigned caller_off = base ? caller - base : 0;
    int caller_in_bqhelper =
        base && caller >= base && caller - base < 0x100000u;
    void *dmg = (void *)0;
    if (!fn) fn = (convert_qbi_fn)orig("_ZN7android10conversion9convertToEPNS_22IGraphicBufferProducer16QueueBufferInputERKNS_8hardware8graphics11bufferqueue4V1_022IGraphicBufferProducer16QueueBufferInputE");
    if (!fn) { ELOG("CONV.qbi orig NULL return 0"); return 0; }
    /* Predicate+copy (AND, every call). Order: caller ->
     * hidl ptr -> size -> owns -> dmg ptr -> rect -> dims.
     * Parcel rect dereferenced READ-ONLY only after size==1
     * and ptr aligned. Any failure: zero writes anywhere,
     * hidl_in forwarded unchanged. Success: stack copy
     * only, ZERO parcel writes (parcel hwbinder read-only;
     * in-place rect write SEGV_ACCERR terbukti). */
    if (caller_off != 0x27813u || !caller_in_bqhelper) {
        /* caller: forward unchanged */
    } else if (!hidl_in) {
        /* ptr: forward unchanged */
    } else if (W(hidl_in, 72) != 1) {
        /* size: forward unchanged */
    } else if ((W(hidl_in, 76) & 0xffu) != 1) {
        /* owns: forward unchanged */
    } else if (!(dmg = (void *)W(hidl_in, 64)) ||
               ((unsigned)dmg & 3u)) {
        /* ptr: forward unchanged */
    } else if (WI(dmg,0) != 0 || WI(dmg,4) != 0 ||
               WI(dmg,8) != -1 || WI(dmg,12) != -1) {
        /* rect bukan sentinel: forward unchanged */
    } else {
        /* dims snapshot: packed word read ONCE under lock,
         * W/H derived from that single word. */
        unsigned packed, fw, fh;
        int dstate;
        obj_lock();
        packed = g_dims_packed;
        dstate = g_dims_state;
        __sync_lock_release(&g_obj_lock);
        fw = packed >> 16; fh = packed & 0xffffu;
        if (dstate == 1 && dims_sane_packed(packed)) {
            int wi;
            for (wi = 0; wi < 22; wi++)
                copy_qbi[wi] = W(hidl_in, (unsigned)wi * 4u);
            copy_rect[0] = 0; copy_rect[1] = 0;
            copy_rect[2] = (int)fw; copy_rect[3] = (int)fh;
            copy_qbi[16] = (unsigned)copy_rect; /* +64 dmgPtr */
            orig_in = copy_qbi;
        }
        /* dims conflict/unknown: fail-closed, hidl_in utuh */
    }
    ret = fn(gui_out, orig_in);
    return ret;
}

/* ================= GBS configure failstop ================= */
typedef int (*configure_fn)(void *, const void *, int, int,
                            unsigned, unsigned, unsigned);
int gbs_configure(void *self, const void *comp, int dataspace, int bufcount,
                  unsigned w, unsigned h, unsigned usage)
    __asm__("_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjj");
int gbs_configure(void *self, const void *comp, int dataspace, int bufcount,
                  unsigned w, unsigned h, unsigned usage) {
    static configure_fn fn;
    if (!fn) fn = (configure_fn)orig(
        "_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjj");
    if (!fn) return -38;
    if (g_identity_fail || g_identity_fail_fwd || !g_bqp_patch_ok ||
        !g_bqp_reset_ok) {
        ELOG("FAILSTOP identity_invalid=bqp_patch_or_layout GBS.configure "
             "identity_fail=%d fwd=%d bqp_patch_ok=%d bqp_reset_ok=%d "
             "return -38 codec_not_started", g_identity_fail,
             g_identity_fail_fwd, g_bqp_patch_ok, g_bqp_reset_ok);
        return -38;
    }
    return fn(self, comp, dataspace, bufcount, w, h, usage);
}
typedef int (*configure64_fn)(void *, const void *, int, int,
                              unsigned, unsigned, uint64_t);
int gbs_configure64(void *self, const void *comp, int dataspace, int bufcount,
                    unsigned w, unsigned h, uint64_t usage)
    __asm__("_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjy");
int gbs_configure64(void *self, const void *comp, int dataspace, int bufcount,
                    unsigned w, unsigned h, uint64_t usage) {
    static configure64_fn fn;
    if (!fn) fn = (configure64_fn)orig(
        "_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjy");
    if (!fn) return -38;
    if (g_identity_fail || g_identity_fail_fwd || !g_bqp_patch_ok ||
        !g_bqp_reset_ok) {
        ELOG("FAILSTOP identity_invalid=bqp_patch_or_layout GBS.configure64 "
             "identity_fail=%d fwd=%d bqp_patch_ok=%d bqp_reset_ok=%d "
             "return -38 codec_not_started", g_identity_fail,
             g_identity_fail_fwd, g_bqp_patch_ok, g_bqp_reset_ok);
        return -38;
    }
    return fn(self, comp, dataspace, bufcount, w, h, usage);
}

/* ---------- Fence::unflatten interpose ----------
 * Signature AAPCS 32-bit: r0=this, r1=&buffer, r2=&size,
 * r3=&fds, stack=&fdCount. Vendor layout [count,fd]
 * fd=this[1]; donor layout [vptr,count,fd] fd=this[2]
 * (tidak dibaca di sini: forward utuh). */
typedef int (*fence_unflatten_fn)(void *, const void **, unsigned *,
                                  const int **, unsigned *);
__attribute__((visibility("default")))
int id_fence_unflatten(void *self, const void **buffer, unsigned *size,
                       const int **fds, unsigned *fd_count)
    __asm__("_ZN7android5Fence9unflattenERPKvRjRPKiS4_");
static fence_unflatten_fn g_fence_orig;
static int g_fence_orig_state; /* 0=untried 1=resolved (ok/gagal) */
static int g_fence_lock;
int id_fence_unflatten(void *self, const void **buffer, unsigned *size,
                       const int **fds, unsigned *fd_count) {
    fence_unflatten_fn fn;
    int first = 0, vendor, ret;
    unsigned num_fds = 0;
    /* Orig di-cache sekali. Spinlock hanya untuk resolve.
     * Urutan: dlopen libui.so NOLOAD (instance sudah
     * termuat saja, nol muat salinan baru) + dlsym(handle),
     * fallback dlsym(RTLD_NEXT). Orig hanya untuk forward;
     * vendor parse di bawah jalan tanpa orig. */
    while (__sync_lock_test_and_set(&g_fence_lock, 1)) { }
    if (!g_fence_orig_state) {
        void *libui_handle;
        g_fence_orig_state = 1;
        first = 1;
        fn = (fence_unflatten_fn)0;
        libui_handle = dlopen("libui.so", RTLD_NOW | RTLD_NOLOAD);
        if (libui_handle) {
            fn = (fence_unflatten_fn)dlsym(
                libui_handle,
                "_ZN7android5Fence9unflattenERPKvRjRPKiS4_");
            if (fn && ((unsigned)(void *)fn & ~1u) ==
                      ((unsigned)(void *)id_fence_unflatten & ~1u))
                fn = (fence_unflatten_fn)0; /* orig==shim */
        }
        if (!fn) {
            fn = (fence_unflatten_fn)dlsym(
                RTLD_NEXT, "_ZN7android5Fence9unflattenERPKvRjRPKiS4_");
            if (fn && ((unsigned)(void *)fn & ~1u) ==
                      ((unsigned)(void *)id_fence_unflatten & ~1u))
                fn = (fence_unflatten_fn)0; /* orig==shim */
        }
        g_fence_orig = fn;
    } else {
        fn = g_fence_orig;
    }
    __sync_lock_release(&g_fence_lock);
    if (first && !fn)
        ELOG("fence orig missing vendor_parse=1 "
             "forward_fail_closed=1");
    /* Diskriminator exact, SEBELUM cek orig: vendor parse
     * tidak butuh orig. Baca this[0]/this[1] saja sebelum
     * keputusan; forward argumen utuh. */
    vendor = self && ((const int *)self)[1] == -1 &&
             (unsigned)((const int *)self)[0] <= 0x10000u;
    if (vendor) {
        /* Replika VNDK31 exact, fd di this[1] STEAL. */
        if (*size < 4u) {
            ret = -12; /* NO_MEMORY, tanpa advance */
        } else {
            num_fds = *(const unsigned *)*buffer;
            *buffer = (const char *)*buffer + 4;
            *size -= 4u; /* advance sebelum validasi lanjut */
            if (num_fds > 1u) {
                ret = -22; /* BAD_VALUE */
            } else if (*fd_count < num_fds) {
                ret = -12; /* NO_MEMORY */
            } else {
                if (num_fds == 1u) {
                    ((int *)self)[1] = (*fds)[0]; /* STEAL */
                    *fds += 1;
                    *fd_count -= 1u;
                }
                ret = 0;
            }
        }
        return ret;
    }
    if (!fn) {
        /* Non-vendor tanpa orig: fail-closed -38,
         * argumen/this tidak disentuh. */
        ELOG("fence forward orig missing fail_closed=1 ret=-38");
        return -38;
    }
    ret = fn(self, buffer, size, fds, fd_count);
    return ret;
}

/* ---------- FenceTime ctor interpose ----------
 * Satu titik yang pasti dilewati bila BQP queue orig
 * jalan: PLT UND _ZN7android9FenceTimeC1ERKNS_2spINS_5FenceEEE
 * di bqhelper (caller queue 0x34874, BufferItem::unflatten
 * 0x2c272, ProducerFrameEventHistory::createFenceTime
 * 0x3c3e0; nol caller lain di bqhelper 705087fa).
 * Donor libui ctor 0x216a4: state dari [fence+8],
 * mFence this+8, inc atomik [fence+4]. Untuk fence
 * vendor [count,fd] itu inc field fd N->N+1 = akar
 * leak. Replika vendor: state dari fd [fence+4]
 * (fd==-1 atau fence NULL -> state1, selain itu
 * state0, formula donor exact), mFence this+8, inc
 * atomik count [fence+0], signalTime this+16 =
 * state1 ? -1 : INT64_MAX, kata this+4 (mutex) tidak
 * disentuh persis donor. Dtor emplace vendor di
 * bqhelper 0x2c43c sudah benar: dec [fence+0],
 * old==1 close [fence+4] fdsan + free, jadi ctor
 * saja cukup, nol interpose dtor.
 * Diskriminator vendor: fence non-NULL, count[0]
 * 1..0x10000, fd[4]>=-1. Donor [vptr,count,fd]
 * count terbaca vptr >0x10000 -> forward orig donor
 * utuh (resolve libui.so NOLOAD + RTLD_NEXT, guard
 * orig==shim, pola Fence unflatten). Fence NULL:
 * replika = donor persis, tanpa orig. Non-vendor
 * tanpa orig: konstruksi invalid state1/mFence
 * NULL/signal -1 + ELOG fail-visible, argumen utuh.
 * Logging instrumentasi kandidat FT dicabut di
 * strip final ini; perilaku konstruksi nol berubah. */
typedef void *(*fencetime_ctor_fn)(void *, const void *);
__attribute__((visibility("default")))
void *id_fencetime_ctor(void *self, const void *sp_fence)
    __asm__("_ZN7android9FenceTimeC1ERKNS_2spINS_5FenceEEE");
static fencetime_ctor_fn g_ft_orig;
static int g_ft_orig_state;
static int g_ft_lock;
void *id_fencetime_ctor(void *self, const void *sp_fence) {
    void *fence = sp_fence ? (void *)W(sp_fence, 0) : (void *)0;
    unsigned c0 = fence ? W(fence, 0) : 0;
    int fd0 = fence ? WI(fence, 4) : -1;
    int vendor = !fence || (c0 >= 1u && c0 <= 0x10000u && fd0 >= -1);
    if (vendor) {
        int state = (!fence || fd0 == -1) ? 1 : 0;
        if (self) {
            ((unsigned *)self)[0] = (unsigned)state;
            ((void **)self)[2] = fence; /* mFence +8 */
            ((int *)self)[4] = -1;      /* signal lo +16 */
            ((int *)self)[5] = state == 1 ? -1 : 0x7fffffff;
        }
        if (fence)
            __sync_add_and_fetch((int *)fence, 1); /* count[0] */
    } else {
        fencetime_ctor_fn fn;
        int first = 0;
        while (__sync_lock_test_and_set(&g_ft_lock, 1)) { }
        if (!g_ft_orig_state) {
            void *libui_handle;
            g_ft_orig_state = 1;
            first = 1;
            fn = (fencetime_ctor_fn)0;
            libui_handle = dlopen("libui.so", RTLD_NOW | RTLD_NOLOAD);
            if (libui_handle) {
                fn = (fencetime_ctor_fn)dlsym(
                    libui_handle,
                    "_ZN7android9FenceTimeC1ERKNS_2spINS_5FenceEEE");
                if (fn && ((unsigned)(void *)fn & ~1u) ==
                          ((unsigned)(void *)id_fencetime_ctor & ~1u))
                    fn = (fencetime_ctor_fn)0; /* orig==shim */
            }
            if (!fn) {
                fn = (fencetime_ctor_fn)dlsym(
                    RTLD_NEXT,
                    "_ZN7android9FenceTimeC1ERKNS_2spINS_5FenceEEE");
                if (fn && ((unsigned)(void *)fn & ~1u) ==
                          ((unsigned)(void *)id_fencetime_ctor & ~1u))
                    fn = (fencetime_ctor_fn)0; /* orig==shim */
            }
            g_ft_orig = fn;
        } else {
            fn = g_ft_orig;
        }
        __sync_lock_release(&g_ft_lock);
        if (first && !fn)
            ELOG("fencetime orig missing vendor_replica=1 "
                 "forward_fail_closed=1");
        if (fn) {
            fn(self, sp_fence);
        } else {
            ELOG("fencetime forward orig missing fail_closed=1");
            if (self) {
                ((unsigned *)self)[0] = 1;
                ((void **)self)[2] = (void *)0;
                ((int *)self)[4] = -1;
                ((int *)self)[5] = -1;
            }
        }
    }
    return self;
}
