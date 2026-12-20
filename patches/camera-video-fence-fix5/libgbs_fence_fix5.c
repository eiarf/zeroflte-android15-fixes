/* FENCE FIX5 candidate (offline 2026-12-19): fix4
 * (source 3ee4358b, .so 676f9848) + delta tunggal dari
 * raw F2 fix4 di HP: FENCE.orig dladdr=0 orig=NULL
 * fail_closed=1, hit vendor this=[1,-1]
 * caller_off=0x3e859 numFds0 ret-38, CONV ret0.
 * Sebab: dlsym(RTLD_NEXT) NULL di preload shim, dan
 * fix4 fail-closed SEBELUM diskriminator sehingga
 * vendor parse yang tidak butuh orig ikut -38.
 * Fix5: diskriminator vendor + replika VNDK31 STEAL
 * jalan TANPA orig (COW/diskriminator/replika fix4
 * tidak diubah); orig hanya untuk forward jalur
 * non-vendor + log provenance. Resolve orig sekali:
 * dlopen("libui.so", RTLD_NOW|RTLD_NOLOAD) lalu
 * dlsym(handle) -- NOLOAD: hanya instance libui yang
 * sudah termuat di proses, tidak memuat salinan baru
 * (mis. VNDK31) -- fallback dlsym(RTLD_NEXT); guard
 * orig==shim di kedua jalur. dladdr orig di-log
 * sekali: src=libui_handle/rtld_next/none + path/
 * base/sname/orig_off + err tiap tahap = bukti
 * provenance (gate: libui A14, bukan VNDK31).
 * Forward non-vendor tanpa orig tetap fail-closed
 * -38 argumen utuh; vendor parse tidak diblokir
 * (log vendor orig_missing=1). Log cap 16 vendor/
 * forward terpisah, TW clone OFF, rollback probe v3
 * 4d84a135 exact, tidak di-bake. Belum GO HP: QA
 * tertulis hash exact + gate sesi wajib.
 *
 * RECT FIX3 copy-on-write candidate (offline 2026-12-19).
 * Basis = stage0 logging 87ce9628 (source b4779d54) via
 * fix2 fd24e65b (source 21cc5c3b): predicate, packed dims
 * owner/conflict/disconnect state, capture and log caps are
 * UNCHANGED from fix2. ONE variable vs fix2: WHERE the
 * normalized rect lives. Fix2 HP proof of failure
 * (rect_fix2_diagcam_f2_720_logcat_utf8.txt 23:00:17.436):
 * caller_off=0x27813 in bqhelper, dmgPtr=0xe7dc3160,
 * dmgSize=1, owns_byte=1, rect0=0,0,-1,-1, then omx
 * pid4605 SIGSEGV SEGV_ACCERR pc libgbs_probe.so
 * convertTo+1994 (r6=lr=0xe7dc3160=dmgPtr, r2/r3=0x2d0
 * =720): the in-place rect+12 write hit read-only
 * /dev/hwbinder parcel memory. In-place mutation of the
 * parcel is therefore FORBIDDEN. Fix3: if the fix2 AND
 * predicate holds (caller_off==0x27813 &&
 * caller_in_bqhelper==1, hidl_in non-null, dmgSize(+72)==1,
 * owns_byte=(W(in,76)&0xff)==1, dmgPtr(+64) non-null
 * 4-aligned, rect EXACT 0,0,-1,-1, tracked dims valid+
 * unconflicted, orig non-null; every call, outside log
 * cap), copy the 88-byte HIDL QBI (22 words, +0..+84)
 * word-by-word to a stack buffer, build the full rect
 * 0,0,W,H in a stack int[4], point ONLY the copy's
 * dmgPtr word (+64) at that stack rect, and call
 * orig(gui_out, copy). Size/owns/scalar/fence/crop words
 * in the copy are byte-identical to the parcel (shallow
 * copy: fenceHandle pointer shared read-only, exactly as
 * orig would read it from the parcel). ZERO writes to
 * hidl_in/dmg parcel memory on every path: predicate
 * failure forwards hidl_in unchanged (stage0 behaviour);
 * success writes only stack copy_qbi/copy_rect. No
 * restore (nothing was mutated); ret-log re-reads parcel
 * rect (read-only) as parcel_rect_after evidence.
 * Dims = ONE packed word W<<16|H captured from
 * BQP.request GB w+40/h+44 on ret==0 only, range
 * 16..8192 both, owner self/gen + gb_seq, read ONCE in
 * CONV under g_obj_lock; conflict latch + disconnect
 * clear + fail-closed fallback identical fix2. Stack
 * copy lives exactly for the orig call (same lifetime
 * window fix2's mutated rect had). Log cap16 bounds log
 * lines only; predicate/copy/capture/clear run every
 * call. TW clone default OFF; rollback rect87ce + probe
 * v3 4d84a135 exact. Not baked. QA tertulis hash baru
 * wajib sebelum install apa pun; fd24e65b jangan
 * dipasang lagi (crash terbukti).
 *
 * RECT STAGE0 logging-only candidate (offline 2026-12-19, Agent B).
 * Basis RESET2 ced63791 (K1: CONV.qbi ret=0, BQP.queue absent,
 * app -22; audit AGENT_VIDEO_BQ_IDENTITY_RESET2_RESULT s6-8).
 * Delta vs RESET2 = CONV.qbi deep log ONLY (default build):
 * HIDL raw words +0..+84, dmgPtr/dmgSize(+72)/owns word(+76),
 * rect[0..min(size,4)-1] bounded deref (ptr non-null, 4-aligned,
 * size 1..4, else no deref), fenceHandle bounded native_handle
 * head, gui pre-image AND post-image, caller return offset in
 * bqhelper. Zero argument/return mutation, no fix/normalize.
 * BQP tuple/control, clone/CFI/cap/fail-stop identical RESET2.
 * TW clone: compile-time RECT_TW_CLONE only, default OFF
 * (Agent A CFI GO not in hand at build time); separate .so,
 * never the default candidate. Rollback = probe v3 4d84a135
 * exact, 644 root:root vendor_file (coordinator gate).
 *
 * BQ identity/ownership logging shim (offline 2026-12-19).
 * Target: vendor.media.omx (32-bit) via existing LD_PRELOAD
 * /vendor/lib/libgbs_probe.so in zz_s6_omx.rc. Replaces probe v3
 * (4d84a135) for ONE diagnostic run; rollback = restore v3 exact.
 * Puzzle 85/100: logging only, no fix, never bake.
 *
 * Why vtable clones, not plain symbol interpose: in the vendor
 * libstagefright_bufferqueue_helper_vendor.so (sha256 705087fa...)
 * B2H/TW -> BufferQueueProducer calls are virtual/direct internal
 * calls with NO R_ARM_JUMP_SLOT for queue/dequeue/request/connect/
 * setMax/query/disconnect, so LD_PRELOAD symbols alone never fire.
 * PLT-interposable entry points that DO exist and are used here:
 *   GBS configure/... (v3, caller libstagefright_omx_vendor)
 *   GBS getHGraphicBufferProducer_V1_0 (caller omx_vendor PLT)
 *   BufferQueueProducer C1, B2HGraphicBufferProducer C1 (PLT in
 *     bqhelper itself), conversion::convertTo/wrapAs (PLT),
 *     BufferQueueCore::getMinUndequeuedBufferCountLocked (PLT).
 * At those points, before the object is published, its vptr is
 * swapped to a cloned vtable (copy of the original, only the
 * logged method slots replaced). Patch is fail-closed: expected
 * vptr and every replaced slot must match the known vendor lib
 * layout exactly, else log BqId patch=FAIL and leave object alone.
 * Wrappers log scalars only, forward orig with identical args,
 * return orig result unchanged. No argument/return mutation.
 * No constructor (liblog argv0 crash proven in probe v2).
 *
 * Real producer path proven offline: app H2B V1 -> BnHw V1 ->
 * TWGraphicBufferProducer<V1> -> conversion::convertTo ->
 * BufferQueueProducer (vtable _ZTV+8). B2H V2 clone is included
 * for the V2 path if a producer ever uses it.
 *
 * FIX 2026-12-19 (run identity e0938970 invalid, omx SIGILL):
 * 1) TW vtable group starts 0x45dd0, header 3 words
 *    [vcall=8, offset-to-top=0, RTTI=0], address point (the vptr
 *    stored in the object) is 0x45ddc, NOT 0x45e08. 0x45e08 is
 *    slot 11 (D1) inside that same primary vtable, after
 *    isRemote + 10 IBase slots. Hence device vptr 0xf16bdddc vs
 *    old expect 0xf16bde08 = -0x2c = -11 words, patch correctly
 *    refused and TW was left alone. TW slots are therefore
 *    request13 setMax14 dequeue16 queue20 cancel21 query22
 *    connect23 disconnect24 (same numbering as B2H V2).
 * 2) BQP clone crash root: old .so was compiled ARM (no
 *    -mthumb, wrapper symbols even, $a mapping) but clone slots
 *    forced wrapper|1, so blx entered Thumb state decoding ARM
 *    code. First BQP virtual call (TW::query slot15, lr
 *    bqhelper+0x27c51) SIGILLed in shim literal pool
 *    (pc shim+0x6b86, tombstone w_bqp_connect+618, r3 =
 *    w_bqp_query|1) before any BQP log/connect/dequeue. Codec
 *    0xffffffe0 DEAD_OBJECT + lockCanvas IllegalArgument were
 *    secondary to omx death, not codec/lock state. Fix: build
 *    -mthumb (wrapper symbols odd), store wrapper address
 *    as-is (never force LSB), and make_clone fail-closed
 *    rejects any wrapper with LSB=0, any header mismatch, any
 *    null/even primary slot, and any clone exceeding its
 *    buffer. CFI note: TW::query CFI-checks mBase vptr exact
 *    and took __cfi_slowpath for the clone, which returned and
 *    proceeded to the slot call (lr proves it); clone vptrs
 *    therefore rely on that recover-mode slowpath at every
 *    CFI site. That proves BQP-clone CFI recover only inside
 *    bqhelper_vendor (same __cfi_slowpath). TW clone caller is
 *    BnHw in a system bufferqueue@1.0 lib not available offline,
 *    B2H caller likewise unproven: per QA gate, TW and B2H
 *    vptr clones are DISABLED in this build (AP/slot maps fixed
 *    and sim-verified, patch not attempted, log says so) until
 *    CFI proof exists. BQP clone + CONV PLT logging remain.
 * 3) Fail-stop before codec: if required BQP patch/layout
 *    fails, GBS.configure returns -38 without calling orig, so
 *    codec never starts/locks on a half-instrumented run.
 * RESET 2026-12-19 (temuan Agent A, PARALLEL_A_VTABLE item 9;
 * basis kandidat 832e7aed): per-object state was keyed by self
 * with no destructor invalidation, so a BQP address reused in
 * the same omx session inherited dq/req/cap/conn state from
 * the dead object and could fake an identity mismatch.
 * RESET2 2026-12-19 (QA NO-GO atas 41f2321a, syarat exact CFI
 * QA section 3): id_bqp_ctor calls obj_reset(self,2) AFTER the
 * orig ctor succeeds (fn non-NULL, orig returned non-NULL),
 * BEFORE patch_bqp/publication, and logs one exact line
 * obj_reset line (self/kind=2/gen/reused) plus
 * prev_gen/prev_kind/kind_mismatch fields; kind mismatch is
 * logged explicitly on both the obj_reset and obj_for paths.
 * patch_bqp susulan from getHGBP_V1/B2H ctor does NOT reset
 * (same live BQP, would erase dq/req mid-session) but must
 * find a kind=2 reset_done entry AND an already-clone vptr
 * (proof the ctor path patched this object); otherwise it
 * logs obj_no_ctor + identity_invalid=1, arms
 * g_identity_fail, does not patch and does not set patch_ok
 * for that object, so GBS.configure/configure64 return -38
 * before codec. A stale reset entry at a reused address with
 * an orig vptr (new object, ctor interpose missed) therefore
 * fail-stops instead of inheriting trust. Table full (24)
 * never aliases g_objs[0] and never displaces a live entry:
 * miss+full in obj_reset/obj_for logs obj_table_full, arms
 * g_identity_fail(+fwd), and returns the single static
 * overflow object with caps already exhausted, state -999,
 * gen 0, so no false state is printed. identity_layout=1
 * requires patch_ok AND reset_ok AND no identity fail.
 * Logging only; CFI gate unchanged (separate QA recheck on
 * the new hash, NO-GO install until that QA passes).
 * Positive control (TW clone disabled, see FIX note): producer
 * setBufferCount(4) must produce BQP.query + BQP.setMax
 * (-1 F2 / -12 c2) plus CORE.getMinUndequeued ret 5/16 and
 * CONV.qbi on queue. Absent control = run invalid. Executor
 * fail-stop gate: check BqId patch BQP + TW clone_disabled +
 * no FAILSTOP/FAIL lines after omx restart, BEFORE starting
 * DiagCam/codec; any FAIL = do not run codec, rollback.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <android/log.h>
typedef unsigned long long uint64_t;
typedef long long int64_t;

#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, "GbsProbe", __VA_ARGS__)
#define BLOG(...) __android_log_print(ANDROID_LOG_INFO, "BqId", __VA_ARGS__)
#define BLOGE(...) __android_log_print(ANDROID_LOG_ERROR, "BqId", __VA_ARGS__)

static unsigned g_seq;
static unsigned next_seq(void) { return __sync_fetch_and_add(&g_seq, 1) + 1; }
static unsigned W(const void *p, unsigned off) {
    return p ? *(const unsigned *)((const char *)p + off) : 0;
}
static int WI(const void *p, unsigned off) { return (int)W(p, off); }

/* ---------- orig resolution (explicit bqhelper handle, v3 pattern) */
static void *orig(const char *name) {
    static void *h;
    void *p;
    if (!h) h = dlopen("/vendor/lib/libstagefright_bufferqueue_helper_vendor.so", 2);
    p = h ? dlsym(h, name) : (void *)0;
    if (!p) BLOGE("orig missing %s err=%s", name, dlerror());
    return p;
}
/* vendor lib layout constants (extracted lib sha256 705087fa) */
#define OFF_BQP_QUEUE   0x347a9u
#define OFF_BQP_SETMAX  0x32861u
#define OFF_BQP_VPTR    0x45698u /* _ZTV BQP 0x45690 + 8 */
#define OFF_B2H_VPTR    0x45bdcu /* _ZTV B2H 0x45bd0 + 12 */
#define OFF_TW_VPTR     0x45ddcu /* group 0x45dd0 + 12; 0x45e08 = slot11 D1 */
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
        BLOGE("layout MISMATCH q=%p s=%p identity FAIL failstop_armed=1", q, s);
    }
    return g_base;
}

/* ---------- per-object counters / ownership state
 * Keyed by self, no destructor hook: address reuse in one omx
 * session must not inherit state (temuan A). obj_reset() after
 * a successful orig BQP ctor clears + re-generations the entry
 * and marks reset_done; obj_for() is lazy lookup for wrappers
 * and only creates/resets on first sight or kind mismatch
 * (reset_done stays 0, so a lazy entry never satisfies the
 * patch_bqp susulan check). Table full is fail-stop: live
 * entries are never displaced or aliased, miss+full arms
 * g_identity_fail and returns g_obj_overflow (caps exhausted,
 * state -999, gen 0). */
struct obj {
    void *self;
    int kind; /* 1=TW 2=BQP 3=B2H, 0=overflow/invalid */
    unsigned gen; /* monotonic, != 0 for a live entry */
    int reset_done; /* 1 only from obj_reset at BQP ctor */
    int n_queue, n_dequeue, n_request, n_other;
    int dq_slot, dq_ret, req_slot, req_ret, conn_api;
    unsigned req_gbid_lo, req_gen;
};
static struct obj g_objs[24];
static struct obj g_obj_overflow;
static int g_obj_lock;
static unsigned g_obj_gen; /* only touched under g_obj_lock */
static int g_obj_overflow_logs;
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
    o->n_queue = 0; o->n_dequeue = 0;
    o->n_request = 0; o->n_other = 0;
    o->dq_slot = -999; o->dq_ret = -999;
    o->req_slot = -999; o->req_ret = -999;
    o->conn_api = -999;
    o->req_gbid_lo = 0; o->req_gen = 0;
}
/* Single static overflow object, re-armed on every miss+full
 * return: caps already exhausted (wrapper log suppressed, so
 * no false state is printed), state -999, gen 0, kind 0. */
static struct obj *obj_overflow_locked(void) {
    struct obj *o = &g_obj_overflow;
    o->self = (void *)0;
    o->kind = 0;
    o->gen = 0;
    o->reset_done = 0;
    o->n_queue = 1000; o->n_dequeue = 1000;
    o->n_request = 1000; o->n_other = 1000;
    o->dq_slot = -999; o->dq_ret = -999;
    o->req_slot = -999; o->req_ret = -999;
    o->conn_api = -999;
    o->req_gbid_lo = 0; o->req_gen = 0;
    return o;
}
static void obj_arm_overflow(void *self, int kind) {
    int n = __sync_add_and_fetch(&g_obj_overflow_logs, 1);
    g_identity_fail = 1;
    g_identity_fail_fwd = 1;
    if (n <= 16)
        BLOGE("obj_table_full self=%p kind=%d identity_invalid=1 "
              "overflow=1 cap_exhausted=1 state=-999 gen=0 "
              "failstop_armed=1", self, kind);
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
    int is_match, mismatch = 0, overflow = 0, prev_kind = 0;
    unsigned prev_gen = 0, gen;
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
         * reset: start clean, log the mismatch explicitly. */
        mismatch = 1;
        prev_kind = r->kind;
        prev_gen = r->gen;
        obj_clear_locked(r, self, kind);
    }
    /* Same-kind match keeps its state untouched. */
    gen = r->gen;
    __sync_lock_release(&g_obj_lock);
    if (mismatch)
        BLOG("obj_kind_mismatch self=%p prev_kind=%d kind=%d "
             "prev_gen=%u gen=%u kind_mismatch=1 via=obj_for",
             self, prev_kind, kind, prev_gen, gen);
    if (overflow) obj_arm_overflow(self, kind);
    return r;
}
/* BQP ctor, after orig succeeds and before patch_bqp:
 * unconditional reset/generation for self. Logs the exact
 * obj_reset line (kind=2 literal; only caller is the BQP
 * ctor). Returns the new gen, or 0 on table-full overflow
 * (fail-stop armed, overflow object, no live entry touched). */
static unsigned obj_reset(void *self, int kind, unsigned *prev_gen,
                          int *reused, int *prev_kind) {
    int is_match, mismatch, overflow = 0;
    struct obj *r;
    unsigned gen;
    obj_lock();
    r = obj_slot_locked(self, &is_match);
    *reused = is_match;
    *prev_gen = is_match ? r->gen : 0;
    *prev_kind = is_match ? r->kind : 0;
    mismatch = is_match && *prev_kind != kind;
    if (!r) {
        r = obj_overflow_locked();
        overflow = 1;
    } else {
        obj_clear_locked(r, self, kind);
        r->reset_done = 1;
    }
    gen = r->gen;
    __sync_lock_release(&g_obj_lock);
    BLOG("obj_reset self=%p kind=2 gen=%u reused=%d prev_gen=%u "
         "prev_kind=%d kind_mismatch=%d overflow=%d",
         self, gen, *reused, *prev_gen, *prev_kind, mismatch,
         overflow);
    if (mismatch)
        BLOG("obj_kind_mismatch self=%p prev_kind=%d kind=%d "
             "prev_gen=%u gen=%u kind_mismatch=1 via=obj_reset",
             self, *prev_kind, kind, *prev_gen, gen);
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
static int cap_queue(struct obj *o) { return __sync_add_and_fetch(&o->n_queue, 1) <= 16; }
static int cap_dequeue(struct obj *o) { return __sync_add_and_fetch(&o->n_dequeue, 1) <= 16; }
static int cap_request(struct obj *o) { return __sync_add_and_fetch(&o->n_request, 1) <= 16; }
static int cap_other(struct obj *o) { return __sync_add_and_fetch(&o->n_other, 1) <= 32; }

/* RECT FIX3 dims state (identical fix2) (QA s3.4): ONE packed word W<<16|H
 * plus owner self/gen, gb_seq and conflict latch, all
 * guarded by g_obj_lock so CONV reads packed+seq+owner as
 * one consistent snapshot (packed read exactly once) and
 * capture/disconnect transitions cannot tear W/H.
 * g_dims_state: 0=unknown, 1=valid, 2=conflict. Capture:
 * w_bqp_request ret==0 only, gb w+40/h+44 (offsets log_gb
 * proves), 16<=W,H<=8192, owner gen nonzero; insane or
 * ownerless capture creates/refreshes nothing (stale state
 * stays valid only while its owner is undisconnected and
 * unconflicted). Same owner/gen may refresh dims. Different
 * owner/gen with SAME dims: no conflict, first owner kept.
 * Different owner/gen with DIFFERENT dims while valid:
 * latch conflict (fail-closed, no mutation) until
 * w_bqp_disconnect of owner or conflict party clears
 * valid+conflict. No connect-out_w fallback (QA s4
 * optional; absence is fail-closed dims_unknown). */
static unsigned g_dims_packed; /* W<<16|H, 0 = none */
static void *g_dims_owner;
static unsigned g_dims_owner_gen, g_dims_gb_seq;
static int g_dims_state; /* 0 unknown 1 valid 2 conflict */
static unsigned g_dims_conflict_packed;
static void *g_dims_conflict_owner;
static unsigned g_dims_conflict_gen;
static int dims_sane_packed(unsigned packed) {
    unsigned w = packed >> 16, h = packed & 0xffffu;
    return w >= 16u && w <= 8192u && h >= 16u && h <= 8192u;
}
static void capture_dims(unsigned seq, void *owner,
                         unsigned owner_gen, const void *gb) {
    unsigned w, h, packed;
    int conflict_new = 0;
    void *prev_owner = (void *)0;
    unsigned prev_gen = 0, prev_packed = 0;
    if (!gb || !owner || !owner_gen) return;
    w = W(gb, 40); h = W(gb, 44);
    if (w < 16u || w > 8192u || h < 16u || h > 8192u) return;
    packed = (w << 16) | h;
    obj_lock();
    if (g_dims_state == 0) {
        g_dims_packed = packed; g_dims_owner = owner;
        g_dims_owner_gen = owner_gen; g_dims_gb_seq = seq;
        g_dims_state = 1;
    } else if (g_dims_state == 1 &&
               owner == g_dims_owner && owner_gen == g_dims_owner_gen) {
        g_dims_packed = packed; g_dims_gb_seq = seq; /* refresh */
    } else if (g_dims_state == 1 && packed == g_dims_packed) {
        /* different owner, same dims: no conflict, keep owner */
    } else if (g_dims_state == 1) {
        prev_owner = g_dims_owner; prev_gen = g_dims_owner_gen;
        prev_packed = g_dims_packed;
        g_dims_conflict_packed = packed;
        g_dims_conflict_owner = owner;
        g_dims_conflict_gen = owner_gen;
        g_dims_state = 2;
        conflict_new = 1;
    }
    /* state==2: latched; further captures change nothing
     * until owner/conflict disconnect clears. */
    __sync_lock_release(&g_obj_lock);
    if (conflict_new)
        BLOG("seq=%u RECTFIX dims_conflict owner=%p gen=%u "
             "packed=%ux%u conflict_owner=%p conflict_gen=%u "
             "conflict_packed=%ux%u fail_closed=1", seq,
             prev_owner, prev_gen, prev_packed >> 16,
             prev_packed & 0xffffu, owner, owner_gen, w, h);
}
/* Disconnect of dims owner or conflict party (exact self+gen)
 * clears valid+conflict; any other disconnect leaves state.
 * Returns 1 if cleared. Runs every disconnect, outside caps. */
static int dims_disconnect_clear(void *owner, unsigned owner_gen) {
    int cleared = 0;
    obj_lock();
    if (g_dims_state != 0 &&
        ((owner == g_dims_owner && owner_gen == g_dims_owner_gen) ||
         (g_dims_state == 2 && owner == g_dims_conflict_owner &&
          owner_gen == g_dims_conflict_gen))) {
        g_dims_packed = 0; g_dims_owner = (void *)0;
        g_dims_owner_gen = 0; g_dims_gb_seq = 0;
        g_dims_conflict_packed = 0;
        g_dims_conflict_owner = (void *)0;
        g_dims_conflict_gen = 0;
        g_dims_state = 0;
        cleared = 1;
    }
    __sync_lock_release(&g_obj_lock);
    return cleared;
}

/* GraphicBuffer identity: offsets proven from vendor wrapAs/b2h
 * disasm + donor libui initWithSize (w40 h44 usage72 handle68
 * id128 gen140; stride48 fmt52 layers60 inferred Anw order). */
static void log_gb(const char *where, unsigned seq, int slot, const void *gb) {
    const void *handle;
    int nf = -1, ni = -1;
    if (!gb) { BLOG("seq=%u %s slot=%d gb=NULL", seq, where, slot); return; }
    handle = (const void *)W(gb, 68);
    if (handle) {
        nf = WI(handle, 4); ni = WI(handle, 8);
        if (nf < 0 || nf > 16 || ni < 0 || ni > 64) { nf = -2; ni = -2; }
    }
    BLOG("seq=%u %s slot=%d gb=%p w=%u h=%u stride=%u fmt=%d layers=%u "
         "usage=%#x/%#x handle=%p numFds=%d numInts=%d id=%#x/%#x gen=%u",
         seq, where, slot, gb, W(gb,40), W(gb,44), W(gb,48), WI(gb,52),
         W(gb,60), W(gb,72), W(gb,76), handle, nf, ni,
         W(gb,128), W(gb,132), W(gb,140));
}
/* gui QueueBufferInput raw words (offsets read by BQP queue disasm;
 * labels: ts0 ds8? crop16 w32 w36 fence40 auto132) */
static void log_gui_input(const char *where, unsigned seq, int slot, const void *in) {
    if (!in) { BLOG("seq=%u %s slot=%d input=NULL", seq, where, slot); return; }
    BLOG("seq=%u %s slot=%d ts=%lld w8=%#x w12=%#x crop=%d,%d,%d,%d "
         "w32=%#x w36=%#x fence=%p auto132=%u",
         seq, where, slot,
         (long long)((uint64_t)W(in,0) | ((uint64_t)W(in,4) << 32)),
         W(in,8), W(in,12), WI(in,16), WI(in,20), WI(in,24), WI(in,28),
         W(in,32), W(in,36), (const void *)W(in,40),
         *(const unsigned char *)((const char *)in + 132));
}
/* HIDL V1 QueueBufferInput (fence handle +48, damage vec +64/+72
 * from conversion::convertTo disasm) */
static void log_hidl1_input(const char *where, unsigned seq, int slot, const void *in) {
    if (!in) { BLOG("seq=%u %s slot=%d input=NULL", seq, where, slot); return; }
    BLOG("seq=%u %s slot=%d ts=%lld w8=%#x w12=%#x crop=%d,%d,%d,%d "
         "w32=%#x w36=%#x w40=%#x w44=%#x fenceHandle=%p dmgPtr=%p dmgSize=%u",
         seq, where, slot,
         (long long)((uint64_t)W(in,0) | ((uint64_t)W(in,4) << 32)),
         W(in,8), W(in,12), WI(in,16), WI(in,20), WI(in,24), WI(in,28),
         W(in,32), W(in,36), W(in,40), W(in,44),
         (const void *)W(in,48), (const void *)W(in,64), W(in,72));
}

/* RECT STAGE0 deep log (logging only). HIDL V1 layout proven
 * RESET2/B: fenceHandle +48, damage vec ptr +64, size +72,
 * owns word +76 (bool + pad), tail words +80/+84. Raw dump
 * +0..+84 = 22 words covers every candidate offset so a
 * layout skew is visible instead of assumed. Bounded deref
 * rule (audit s6/s8): rects read ONLY if dmgPtr non-null,
 * 4-aligned, dmgSize in 1..4; fence head read ONLY if
 * fenceHandle non-null and 4-aligned, counts then sanity-
 * bounded, no fd/int array deref. Anything else is logged
 * raw with deref=0 and never dereferenced. Cap: caller
 * (CONV n<=16) gates every line here. No writes anywhere. */
static void log_hidl1_deep(const char *where, unsigned seq, const void *in) {
    const void *dmg, *fence;
    unsigned size, owns_w;
    int i, nrect;
    if (!in) { BLOG("seq=%u %s input=NULL", seq, where); return; }
    BLOG("seq=%u %s.raw0_84 w0=%#x w4=%#x w8=%#x w12=%#x w16=%#x w20=%#x "
         "w24=%#x w28=%#x w32=%#x w36=%#x w40=%#x w44=%#x",
         seq, where, W(in,0), W(in,4), W(in,8), W(in,12), W(in,16),
         W(in,20), W(in,24), W(in,28), W(in,32), W(in,36), W(in,40),
         W(in,44));
    BLOG("seq=%u %s.raw48_84 w48=%#x w52=%#x w56=%#x w60=%#x w64=%#x "
         "w68=%#x w72=%#x w76=%#x w80=%#x w84=%#x",
         seq, where, W(in,48), W(in,52), W(in,56), W(in,60), W(in,64),
         W(in,68), W(in,72), W(in,76), W(in,80), W(in,84));
    dmg = (const void *)W(in, 64);
    size = W(in, 72);
    owns_w = W(in, 76);
    BLOG("seq=%u %s.vec dmgPtr=%p dmgSize=%u owns_w76=%#x owns_byte=%u",
         seq, where, dmg, size, owns_w,
         *(const unsigned char *)((const char *)in + 76));
    if (dmg && !((unsigned)dmg & 3u) && size >= 1 && size <= 4) {
        nrect = (int)size;
        for (i = 0; i < nrect; i++) {
            const char *r = (const char *)dmg + i * 16;
            BLOG("seq=%u %s.rect%d l=%d t=%d r=%d b=%d rect_deref=1",
                 seq, where, i, WI(r,0), WI(r,4), WI(r,8), WI(r,12));
        }
    } else {
        BLOG("seq=%u %s.rect rect_deref=0 dmgPtr=%p dmgSize=%u "
             "aligned=%d", seq, where, dmg, size,
             dmg && !((unsigned)dmg & 3u));
    }
    fence = (const void *)W(in, 48);
    if (fence && !((unsigned)fence & 3u)) {
        int nf = WI(fence, 4), ni = WI(fence, 8);
        int sane = nf >= 0 && nf <= 16 && ni >= 0 && ni <= 64;
        BLOG("seq=%u %s.fence fenceHandle=%p fence_deref=1 ver=%d "
             "numFds=%d numInts=%d counts_sane=%d",
             seq, where, fence, WI(fence,0), nf, ni, sane);
    } else {
        BLOG("seq=%u %s.fence fenceHandle=%p fence_deref=0",
             seq, where, fence);
    }
}

/* HIDL V2 QueueBufferInput (B2H queue disasm: auto8 ds12 crop16
 * transform32 sticky36 fence40 damage vec56) */
static void log_hidl2_input(const char *where, unsigned seq, int slot, const void *in) {
    if (!in) { BLOG("seq=%u %s slot=%d input=NULL", seq, where, slot); return; }
    BLOG("seq=%u %s slot=%d ts=%lld auto=%u ds=%#x crop=%d,%d,%d,%d "
         "transform=%#x sticky=%#x fenceHandle=%p dmgPtr=%p dmgSize=%u",
         seq, where, slot,
         (long long)((uint64_t)W(in,0) | ((uint64_t)W(in,4) << 32)),
         *(const unsigned char *)((const char *)in + 8), W(in,12),
         WI(in,16), WI(in,20), WI(in,24), WI(in,28),
         W(in,32), W(in,36), (const void *)W(in,40),
         (const void *)W(in,56), W(in,60));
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
 * included in clone (vcall/offset-to-top/RTTI). Fail-closed
 * checks, all must pass: buffer capacity, exact header words,
 * every primary slot non-null with Thumb LSB=1, every mapped
 * slot exact orig offset, every wrapper Thumb LSB=1 (an ARM
 * wrapper must never be forced into Thumb state via |1: that
 * was the 2026-12-19 omx SIGILL). Wrapper stored as-is. */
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
        BLOGE("clone %s FAIL base=%#x words=%d expect_words=%d buf=%d hdr=%d left alone",
              what, base, nwords, expect_nwords, buf_words, hdr);
        return (void *)0;
    }
    src = (const unsigned *)(base + vptr_off - hdr * 4);
    for (i = 0; i < hdr; i++) {
        if (src[i] != hdr_expect[i]) {
            BLOGE("clone %s hdr[%d]=%#x expect=%#x FAIL left alone",
                  what, i, src[i], hdr_expect[i]);
            return (void *)0;
        }
    }
    for (i = hdr; i < nwords; i++) {
        if (!src[i] || !(src[i] & 1u)) {
            BLOGE("clone %s slot%d=%#x null/even FAIL left alone",
                  what, i - hdr, src[i]);
            return (void *)0;
        }
    }
    for (i = 0; i < nmap; i++) {
        unsigned cur;
        if (map[i].word < 0 || hdr + map[i].word >= nwords) {
            BLOGE("clone %s slot %s word=%d out of clone FAIL left alone",
                  what, map[i].name, map[i].word);
            return (void *)0;
        }
        cur = src[hdr + map[i].word];
        if (cur != base + map[i].orig_off) {
            BLOGE("clone %s slot %s word=%d cur=%#x expect=%#x FAIL",
                  what, map[i].name, map[i].word, cur, base + map[i].orig_off);
            return (void *)0;
        }
        if (!map[i].wrapper || !((unsigned)map[i].wrapper & 1u)) {
            BLOGE("clone %s slot %s wrapper=%p not Thumb FAIL left alone",
                  what, map[i].name, map[i].wrapper);
            return (void *)0;
        }
    }
    for (i = 0; i < nwords; i++) clone_buf[i] = src[i];
    for (i = 0; i < nmap; i++)
        clone_buf[hdr + map[i].word] = (unsigned)map[i].wrapper;
    BLOG("clone %s ready vptr_off=%#x hdr=%d words=%d slots=%d thumb=1",
         what, vptr_off, hdr, nwords, nmap);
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
        BLOGE("patch %s obj=%p vptr=%#x expect=%#x FAIL left alone",
              what, obj, cur, base + expect_vptr_off);
        return;
    }
    *(unsigned *)obj = (unsigned)clone_vptr;
    BLOG("patch %s obj=%p vptr %#x -> clone %p", what, obj, cur, clone_vptr);
}

/* ================= BQP wrappers (vtable clone) ================= */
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
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_queue(o), ret;
    if (!fn) fn = (bqp_queue_fn)orig("_ZN7android19BufferQueueProducer11queueBufferEiRKNS_22IGraphicBufferProducer16QueueBufferInputEPNS1_17QueueBufferOutputE");
    if (!fn) { BLOGE("BQP.queue orig NULL return -38"); return -38; }
    if (log) {
        BLOG("seq=%u BQP.queue self=%p core=%p gen=%u slot=%d dq_slot=%d "
             "dq_ret=%d req_slot=%d req_ret=%d req_gbid_lo=%#x req_gen=%u "
             "conn_api=%d",
             seq, self, (const void *)W(self,8), o->gen, slot, o->dq_slot,
             o->dq_ret, o->req_slot, o->req_ret, o->req_gbid_lo,
             o->req_gen, o->conn_api);
        log_gui_input("BQP.queue.input", seq, slot, in);
    }
    ret = fn(self, slot, in, out);
    if (log) BLOG("seq=%u BQP.queue.ret slot=%d ret=%d out_w=%u,%u,%u,%u,%u,%u",
                  seq, slot, ret, W(out,0), W(out,4), W(out,8),
                  W(out,12), W(out,16), W(out,20));
    return ret;
}
static int w_bqp_dequeue(void *self, int *slot, void *fence, unsigned w,
                         unsigned h, int fmt, uint64_t usage,
                         unsigned *flags, void *delta) {
    static bqp_dequeue_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_dequeue(o), ret;
    if (!fn) fn = (bqp_dequeue_fn)orig("_ZN7android19BufferQueueProducer13dequeueBufferEPiPNS_2spINS_5FenceEEEjjiyPyPNS_22FrameEventHistoryDeltaE");
    if (!fn) { BLOGE("BQP.dequeue orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.dequeue.entry self=%p core=%p req=%ux%u fmt=%d usage=%#llx",
                  seq, self, (const void *)W(self,8), w, h, fmt,
                  (unsigned long long)usage);
    ret = fn(self, slot, fence, w, h, fmt, usage, flags, delta);
    o->dq_slot = slot ? *slot : -999; o->dq_ret = ret;
    if (log) BLOG("seq=%u BQP.dequeue self=%p core=%p gen=%u req=%ux%u fmt=%d "
                  "usage=%#llx ret=%d slot=%d flags=%#x fence=%p",
                  seq, self, (const void *)W(self,8), o->gen, w, h, fmt,
                  (unsigned long long)usage, ret, o->dq_slot,
                  flags ? *flags : 0, fence ? (const void *)W(fence,0) : (void*)0);
    return ret;
}
static int w_bqp_request(void *self, int slot, void *sp_gb) {
    static bqp_request_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_request(o), ret;
    const void *gb;
    if (!fn) fn = (bqp_request_fn)orig("_ZN7android19BufferQueueProducer13requestBufferEiPNS_2spINS_13GraphicBufferEEE");
    if (!fn) { BLOGE("BQP.request orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.request.entry self=%p core=%p slot=%d",
                  seq, self, (const void *)W(self,8), slot);
    ret = fn(self, slot, sp_gb);
    gb = sp_gb ? (const void *)W(sp_gb, 0) : (void *)0;
    o->req_slot = slot; o->req_ret = ret;
    o->req_gbid_lo = gb ? W(gb,128) : 0;
    o->req_gen = gb ? W(gb,140) : 0;
    if (!ret) capture_dims(seq, self, o->gen, gb); /* RECT FIX2 */
    if (log) {
        BLOG("seq=%u BQP.request self=%p core=%p gen=%u slot=%d ret=%d "
             "dq_slot=%d",
             seq, self, (const void *)W(self,8), o->gen, slot, ret,
             o->dq_slot);
        log_gb("BQP.request.gb", seq, slot, gb);
    }
    return ret;
}
static int w_bqp_connect(void *self, const void *listener, int api,
                         int controlled, void *out) {
    static bqp_connect_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_other(o), ret;
    if (!fn) fn = (bqp_connect_fn)orig("_ZN7android19BufferQueueProducer7connectERKNS_2spINS_17IProducerListenerEEEibPNS_22IGraphicBufferProducer17QueueBufferOutputE");
    if (!fn) { BLOGE("BQP.connect orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.connect.entry self=%p core=%p api=%d controlled=%d",
                  seq, self, (const void *)W(self,8), api, controlled);
    ret = fn(self, listener, api, controlled, out);
    o->conn_api = api;
    if (log) BLOG("seq=%u BQP.connect self=%p core=%p gen=%u api=%d "
                  "controlled=%d ret=%d out_w=%u,%u,%u,%u,%u,%u", seq, self,
                  (const void *)W(self,8), o->gen, api, controlled, ret,
                  W(out,0), W(out,4), W(out,8), W(out,12), W(out,16), W(out,20));
    return ret;
}
static int w_bqp_disconnect(void *self, int api, int mode) {
    static bqp_disconnect_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_other(o), ret;
    if (!fn) fn = (bqp_disconnect_fn)orig("_ZN7android19BufferQueueProducer10disconnectEiNS_22IGraphicBufferProducer14DisconnectModeE");
    if (!fn) { BLOGE("BQP.disconnect orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.disconnect.entry self=%p api=%d mode=%d",
                  seq, self, api, mode);
    ret = fn(self, api, mode);
    { int dims_cleared = dims_disconnect_clear(self, o->gen);
      if (log) BLOG("seq=%u BQP.disconnect self=%p api=%d mode=%d ret=%d conn_api=%d dims_cleared=%d",
                    seq, self, api, mode, ret, o->conn_api, dims_cleared); }
    return ret;
}
static int w_bqp_query(void *self, int what, int *value) {
    static bqp_query_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_other(o), ret;
    if (!fn) fn = (bqp_query_fn)orig("_ZN7android19BufferQueueProducer5queryEiPi");
    if (!fn) { BLOGE("BQP.query orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.query.entry self=%p core=%p what=%d CONTROL",
                  seq, self, (const void *)W(self,8), what);
    ret = fn(self, what, value);
    if (log) BLOG("seq=%u BQP.query self=%p core=%p what=%d value=%d ret=%d CONTROL",
                  seq, self, (const void *)W(self,8), what,
                  value ? *value : -999, ret);
    return ret;
}
static int w_bqp_setmax(void *self, int arg) {
    static bqp_setmax_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_other(o), ret;
    if (!fn) fn = (bqp_setmax_fn)orig("_ZN7android19BufferQueueProducer25setMaxDequeuedBufferCountEi");
    if (!fn) { BLOGE("BQP.setmax orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.setMax.entry self=%p core=%p arg=%d CONTROL",
                  seq, self, (const void *)W(self,8), arg);
    ret = fn(self, arg);
    if (log) BLOG("seq=%u BQP.setMax self=%p core=%p arg=%d ret=%d CONTROL",
                  seq, self, (const void *)W(self,8), arg, ret);
    return ret;
}
static int w_bqp_cancel(void *self, int slot, const void *fence) {
    static bqp_cancel_fn fn;
    struct obj *o = obj_for(self, 2);
    unsigned seq = next_seq();
    int log = cap_other(o), ret;
    if (!fn) fn = (bqp_cancel_fn)orig("_ZN7android19BufferQueueProducer12cancelBufferEiRKNS_2spINS_5FenceEEE");
    if (!fn) { BLOGE("BQP.cancel orig NULL return -38"); return -38; }
    if (log) BLOG("seq=%u BQP.cancel.entry self=%p slot=%d", seq, self, slot);
    ret = fn(self, slot, fence);
    if (log) BLOG("seq=%u BQP.cancel self=%p slot=%d ret=%d fence=%p",
                  seq, self, slot, ret, fence ? (const void *)W(fence,0) : (void*)0);
    return ret;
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
        BLOGE("obj_no_ctor self=%p identity_invalid=1 from_ctor=%d "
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
            BLOGE("BQP patch required FAIL failstop_armed=1");
        }
    } else {
        /* Already clone + reset entry proven above: no-op. */
        g_bqp_patch_ok = 1;
        g_bqp_reset_ok = 1;
    }
}

/* ================= TW V1 wrappers (vtable clone) =================
 * HIDL Return<T> sret in r0, this r1. Orig = base+local offset. */
typedef void *(*tw_queue_fn)(void *, void *, int, const void *, void *);
typedef void *(*tw_dequeue_fn)(void *, void *, unsigned, unsigned, int,
                               unsigned, int, void *);
typedef void *(*tw_request_fn)(void *, void *, int, void *);
typedef void *(*tw_connect_fn)(void *, void *, const void *, int, int, void *);
typedef void *(*tw_disconnect_fn)(void *, void *, int, int);
typedef void *(*tw_query_fn)(void *, void *, int, void *);
typedef void *(*tw_setmax_fn)(void *, void *, int);
typedef void *(*tw_cancel_fn)(void *, void *, int, const void *);
static void *base_orig(unsigned off) {
    unsigned b = base_addr();
    return b ? (void *)(b + off) : (void *)0;
}
static void *w_tw_queue(void *sret, void *self, int slot, const void *in, void *cb) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_queue(o);
    void *r;
    if (log) {
        BLOG("seq=%u TW.queue self=%p mBase=%p slot=%d", seq, self,
             (const void *)W(self,4), slot);
        log_hidl1_input("TW.queue.input", seq, slot, in);
        log_hidl1_deep("TW.queue.input", seq, in);
    }
    r = ((tw_queue_fn)base_orig(0x27751u))(sret, self, slot, in, cb);
    if (log) BLOG("seq=%u TW.queue.done slot=%d sret_w24=%d", seq, slot, WI(sret,24));
    return r;
}
static void *w_tw_dequeue(void *sret, void *self, unsigned w, unsigned h,
                          int fmt, unsigned usage, int get_ts, void *cb) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_dequeue(o);
    void *r = ((tw_dequeue_fn)base_orig(0x27021u))(sret, self, w, h, fmt, usage, get_ts, cb);
    if (log) BLOG("seq=%u TW.dequeue self=%p mBase=%p req=%ux%u fmt=%d usage=%#x getTs=%d",
                  seq, self, (const void *)W(self,4), w, h, fmt, usage, get_ts);
    return r;
}
static void *w_tw_request(void *sret, void *self, int slot, void *cb) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_request(o);
    void *r = ((tw_request_fn)base_orig(0x26e25u))(sret, self, slot, cb);
    if (log) BLOG("seq=%u TW.request self=%p mBase=%p slot=%d", seq, self,
                  (const void *)W(self,4), slot);
    return r;
}
static void *w_tw_connect(void *sret, void *self, const void *listener,
                          int api, int controlled, void *cb) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r = ((tw_connect_fn)base_orig(0x27cc1u))(sret, self, listener, api, controlled, cb);
    o->conn_api = api;
    if (log) BLOG("seq=%u TW.connect self=%p mBase=%p api=%d controlled=%d",
                  seq, self, (const void *)W(self,4), api, controlled);
    return r;
}
static void *w_tw_disconnect(void *sret, void *self, int api, int mode) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r = ((tw_disconnect_fn)base_orig(0x27ff1u))(sret, self, api, mode);
    if (log) BLOG("seq=%u TW.disconnect self=%p api=%d mode=%d sret_w24=%d",
                  seq, self, api, mode, WI(sret,24));
    return r;
}
static void *w_tw_query(void *sret, void *self, int what, void *cb) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r = ((tw_query_fn)base_orig(0x27c19u))(sret, self, what, cb);
    if (log) BLOG("seq=%u TW.query self=%p mBase=%p what=%d CONTROL",
                  seq, self, (const void *)W(self,4), what);
    return r;
}
static void *w_tw_setmax(void *sret, void *self, int arg) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r = ((tw_setmax_fn)base_orig(0x26f79u))(sret, self, arg);
    if (log) BLOG("seq=%u TW.setMax self=%p mBase=%p arg=%d sret_w24=%d CONTROL",
                  seq, self, (const void *)W(self,4), arg, WI(sret,24));
    return r;
}
static void *w_tw_cancel(void *sret, void *self, int slot, const void *handle) {
    struct obj *o = obj_for(self, 1);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r = ((tw_cancel_fn)base_orig(0x27ae1u))(sret, self, slot, handle);
    if (log) BLOG("seq=%u TW.cancel self=%p slot=%d handle=%p sret_w24=%d",
                  seq, self, slot, handle ? (const void *)W(handle,0) : (void*)0,
                  WI(sret,24));
    return r;
}
/* TW primary vtable: group 0x45dd0 hdr [vcall8,offset0,RTTI0],
 * address point 0x45ddc. Slots: isRemote0, IBase1-10, D1 11
 * (0x45e08, the old wrong expect), D0 12, request13 setMax14
 * setAsync15 dequeue16 detach17 detachNext18 attach19 queue20
 * cancel21 query22 connect23 disconnect24, then sideband25
 * allocate26 allow27 gen28 consumer29 shared30 auto31
 * timeout32 lastQueued33 frameTs34 unique35. Primary total
 * 36 slots, clone words = 3+36 = 39. */
static unsigned g_tw_clone[64];
static void *tw_clone_vptr(void) {
    static void *v;
    static const struct slotmap map[] = {
        {13, (void *)w_tw_request,    0x26e25u, "request"},
        {14, (void *)w_tw_setmax,     0x26f79u, "setMax"},
        {16, (void *)w_tw_dequeue,    0x27021u, "dequeue"},
        {20, (void *)w_tw_queue,      0x27751u, "queue"},
        {21, (void *)w_tw_cancel,     0x27ae1u, "cancel"},
        {22, (void *)w_tw_query,      0x27c19u, "query"},
        {23, (void *)w_tw_connect,    0x27cc1u, "connect"},
        {24, (void *)w_tw_disconnect, 0x27ff1u, "disconnect"},
    };
    static const unsigned hdr_expect[3] = {8u, 0u, 0u};
    clone_lock();
    if (!v) v = make_clone(OFF_TW_VPTR, 3, 39, 39, hdr_expect, map, 8,
                           g_tw_clone, 64, "TW");
    clone_unlock();
    return v;
}

/* ================= B2H V2 wrappers (vtable clone) ================= */
typedef void *(*b2h_queue_fn)(void *, void *, int, const void *, void *);
typedef void *(*b2h_dequeue_fn)(void *, void *, const void *, void *);
typedef void *(*b2h_request_fn)(void *, void *, int, void *);
typedef void *(*b2h_connect_fn)(void *, void *, const void *, int, int, void *);
typedef void *(*b2h_disconnect_fn)(void *, void *, int);
typedef void *(*b2h_query_fn)(void *, void *, int, void *);
typedef void *(*b2h_setmax_fn)(void *, void *, int);
typedef void *(*b2h_cancel_fn)(void *, void *, int, const void *);
#define B2H_ORIG(name) orig(name)
static void *w_b2h_queue(void *sret, void *self, int slot, const void *in, void *cb) {
    static b2h_queue_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_queue(o);
    void *r;
    if (!fn) fn = (b2h_queue_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer11queueBufferEiRKNS3_22IGraphicBufferProducer16QueueBufferInputENSt3__18functionIFvNS3_6StatusERKNS6_17QueueBufferOutputEEEE");
    if (!fn) fn = (b2h_queue_fn)base_orig(0x40341u); /* layout-checked fallback */
    if (log) {
        BLOG("seq=%u B2H.queue self=%p mBase=%p slot=%d", seq, self,
             (const void *)W(self,4), slot);
        log_hidl2_input("B2H.queue.input", seq, slot, in);
    }
    r = fn(sret, self, slot, in, cb);
    if (log) BLOG("seq=%u B2H.queue.done slot=%d sret_w24=%d", seq, slot, WI(sret,24));
    return r;
}
static void *w_b2h_dequeue(void *sret, void *self, const void *in, void *cb) {
    static b2h_dequeue_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_dequeue(o);
    void *r;
    if (!fn) fn = (b2h_dequeue_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer13dequeueBufferERKNS3_22IGraphicBufferProducer18DequeueBufferInputENSt3__18functionIFvNS3_6StatusEiRKNS6_19DequeueBufferOutputEEEE");
    if (!fn) fn = (b2h_dequeue_fn)base_orig(0x3fdb5u); /* layout-checked fallback */
    r = fn(sret, self, in, cb);
    if (log) BLOG("seq=%u B2H.dequeue self=%p mBase=%p in_w=%u,%u,%d,%#x,%u",
                  seq, self, (const void *)W(self,4), W(in,0), W(in,4),
                  WI(in,8), W(in,12),
                  in ? *(const unsigned char *)((const char *)in + 16) : 0);
    return r;
}
static void *w_b2h_request(void *sret, void *self, int slot, void *cb) {
    static b2h_request_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_request(o);
    void *r;
    if (!fn) fn = (b2h_request_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer13requestBufferEiNSt3__18functionIFvNS3_6StatusERKNS1_6common4V1_214HardwareBufferEjEEE");
    if (!fn) fn = (b2h_request_fn)base_orig(0x3fbd5u); /* layout-checked fallback */
    r = fn(sret, self, slot, cb);
    if (log) BLOG("seq=%u B2H.request self=%p mBase=%p slot=%d", seq, self,
                  (const void *)W(self,4), slot);
    return r;
}
static void *w_b2h_connect(void *sret, void *self, const void *listener,
                           int api, int controlled, void *cb) {
    static b2h_connect_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r;
    if (!fn) fn = (b2h_connect_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer7connectERKNS_2spINS3_17IProducerListenerEEENS3_14ConnectionTypeEbNSt3__18functionIFvNS3_6StatusERKNS3_22IGraphicBufferProducer17QueueBufferOutputEEEE");
    if (!fn) fn = (b2h_connect_fn)base_orig(0x407f1u); /* layout-checked fallback */
    r = fn(sret, self, listener, api, controlled, cb);
    o->conn_api = api;
    if (log) BLOG("seq=%u B2H.connect self=%p mBase=%p api=%d controlled=%d",
                  seq, self, (const void *)W(self,4), api, controlled);
    return r;
}
static void *w_b2h_disconnect(void *sret, void *self, int api) {
    static b2h_disconnect_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r;
    if (!fn) fn = (b2h_disconnect_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer10disconnectENS3_14ConnectionTypeE");
    if (!fn) fn = (b2h_disconnect_fn)base_orig(0x40c69u); /* layout-checked fallback */
    r = fn(sret, self, api);
    if (log) BLOG("seq=%u B2H.disconnect self=%p api=%d sret_w24=%d",
                  seq, self, api, WI(sret,24));
    return r;
}
static void *w_b2h_query(void *sret, void *self, int what, void *cb) {
    static b2h_query_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r;
    if (!fn) fn = (b2h_query_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer5queryEiNSt3__18functionIFviiEEE");
    if (!fn) fn = (b2h_query_fn)base_orig(0x4074du); /* layout-checked fallback */
    r = fn(sret, self, what, cb);
    if (log) BLOG("seq=%u B2H.query self=%p mBase=%p what=%d CONTROL",
                  seq, self, (const void *)W(self,4), what);
    return r;
}
static void *w_b2h_setmax(void *sret, void *self, int arg) {
    static b2h_setmax_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r;
    if (!fn) fn = (b2h_setmax_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer25setMaxDequeuedBufferCountEi");
    if (!fn) fn = (b2h_setmax_fn)base_orig(0x3fb45u); /* layout-checked fallback */
    r = fn(sret, self, arg);
    if (log) BLOG("seq=%u B2H.setMax self=%p mBase=%p arg=%d sret_w24=%d CONTROL",
                  seq, self, (const void *)W(self,4), arg, WI(sret,24));
    return r;
}
static void *w_b2h_cancel(void *sret, void *self, int slot, const void *handle) {
    static b2h_cancel_fn fn;
    struct obj *o = obj_for(self, 3);
    unsigned seq = next_seq();
    int log = cap_other(o);
    void *r;
    if (!fn) fn = (b2h_cancel_fn)B2H_ORIG("_ZN7android8hardware8graphics11bufferqueue4V2_05utils24B2HGraphicBufferProducer12cancelBufferEiRKNS0_11hidl_handleE");
    if (!fn) fn = (b2h_cancel_fn)base_orig(0x40631u); /* layout-checked fallback */
    r = fn(sret, self, slot, handle);
    if (log) BLOG("seq=%u B2H.cancel self=%p slot=%d handle=%p sret_w24=%d",
                  seq, self, slot, handle ? (const void *)W(handle,0) : (void*)0,
                  WI(sret,24));
    return r;
}
/* B2H primary vtable: _ZTV 0x45bd0 hdr [vcall12,offset0,RTTI0],
 * address point 0x45bdc. Slots isRemote0 IBase1-10 D1 11 D0 12
 * setMax13 request14 setAsync15 dequeue16 detach17 detachNext18
 * attach19 queue20 cancel21 query22 connect23 disconnect24
 * allocate25 allow26 gen27 timeout28 unique29 consumer30.
 * Primary total 31 slots, clone words = 3+31 = 34 (secondary
 * vtables in the object keep pointing at the originals). */
static unsigned g_b2h_clone[50];
static void *b2h_clone_vptr(void) {
    static void *v;
    static const struct slotmap map[] = {
        {13, (void *)w_b2h_setmax,     0x3fb45u, "setMax"},
        {14, (void *)w_b2h_request,    0x3fbd5u, "request"},
        {16, (void *)w_b2h_dequeue,    0x3fdb5u, "dequeue"},
        {20, (void *)w_b2h_queue,      0x40341u, "queue"},
        {21, (void *)w_b2h_cancel,     0x40631u, "cancel"},
        {22, (void *)w_b2h_query,      0x4074du, "query"},
        {23, (void *)w_b2h_connect,    0x407f1u, "connect"},
        {24, (void *)w_b2h_disconnect, 0x40c69u, "disconnect"},
    };
    static const unsigned hdr_expect[3] = {12u, 0u, 0u};
    clone_lock();
    if (!v) v = make_clone(OFF_B2H_VPTR, 3, 34, 34, hdr_expect, map, 8,
                           g_b2h_clone, 50, "B2H");
    clone_unlock();
    return v;
}

/* ================= PLT interpose: ctors / getter / conversion / core */
typedef void *(*ctor_bqp_fn)(void *, const void *, int);
void *id_bqp_ctor(void *self, const void *sp_core, int consumer_sf)
    __asm__("_ZN7android19BufferQueueProducerC1ERKNS_2spINS_15BufferQueueCoreEEEb");
void *id_bqp_ctor(void *self, const void *sp_core, int consumer_sf) {
    static ctor_bqp_fn fn;
    void *r;
    unsigned prev_gen, gen;
    int reused, prev_kind;
    if (!fn) fn = (ctor_bqp_fn)orig("_ZN7android19BufferQueueProducerC1ERKNS_2spINS_15BufferQueueCoreEEEb");
    if (!fn) {
        BLOGE("BQP.ctor orig NULL failstop_armed=1 identity_invalid=1");
        g_identity_fail = 1;
        return self;
    }
    r = fn(self, sp_core, consumer_sf);
    if (!r) {
        BLOGE("BQP.ctor orig returned NULL failstop_armed=1 "
              "identity_invalid=1 self=%p", self);
        g_identity_fail = 1;
        return r;
    }
    /* Temuan A + QA exact order: reset/generation AFTER the
     * orig ctor succeeds, BEFORE patch_bqp/publication, so a
     * reused address can never expose the dead object's
     * dq/req/cap state to this object's wrappers, and a
     * failed orig ctor never resets or displaces anything. */
    gen = obj_reset(self, 2, &prev_gen, &reused, &prev_kind);
    BLOG("seq=%u BQP.ctor self=%p core=%p consumer_sf=%d gen=%u "
         "reused=%d prev_gen=%u prev_kind=%d",
         next_seq(), self, sp_core ? (const void *)W(sp_core,0) : (void*)0,
         consumer_sf, gen, reused, prev_gen, prev_kind);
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
    if (!fn) { BLOGE("B2H.ctor orig NULL return self"); return self; }
    r = fn(self, sp_base);
    BLOG("seq=%u B2H.ctor self=%p mBase=%p clone_disabled_cfi_unproven=1",
         next_seq(), self, sp_base ? (const void *)W(sp_base,0) : (void*)0);
    /* QA NO-GO: B2H vptr clone disabled until CFI proof for its
     * caller exists. Map/AP fixed + sim-verified, not installed.
     * (void)b2h_clone_vptr kept referenced for sim/source audit. */
    (void)b2h_clone_vptr;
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
        BLOGE("GBS.getHGBP orig NULL failstop_armed=1");
        g_identity_fail = 1;
        if (sret) *(unsigned *)sret = 0;
        return sret;
    }
    r = fn(sret, self);
    tw = sret ? (void *)W(sret, 0) : (void *)0;
    BLOG("seq=%u GBS.getHGBP_V1 gbs=%p tw=%p mBase=%p", next_seq(), self, tw,
         tw ? (const void *)W(tw,4) : (void*)0);
    if (tw) {
        /* QA NO-GO: TW vptr clone disabled until CFI proof for
         * BnHw caller exists, despite AP 0x45ddc/slot map fixed
         * and sim-verified. TW left alone exactly as the
         * fail-closed refusal did in the invalid run. */
#ifdef RECT_TW_CLONE
        /* Separate variant ONLY on Agent A CFI GO (BnHw call-site
         * proof). Fail-stop: clone/patch failure arms identity
         * fail so configure returns -38, never a silent
         * unlogged TW session. */
        {
            void *tw_clone = tw_clone_vptr();
            if (!tw_clone) {
                g_identity_fail = 1;
                BLOGE("TW clone FAIL tw_clone_enabled=1 "
                      "identity_invalid=1 failstop_armed=1");
            } else {
                patch_obj(tw, OFF_TW_VPTR, tw_clone, "TW");
                if (W(tw, 0) == (unsigned)tw_clone) {
                    BLOG("seq=%u TW tw_clone_enabled=1 tw=%p "
                         "clone=%p", next_seq(), tw, tw_clone);
                } else {
                    g_identity_fail = 1;
                    BLOGE("TW patch FAIL tw_clone_enabled=1 "
                          "identity_invalid=1 failstop_armed=1");
                }
            }
        }
#else
        BLOG("seq=%u TW clone_disabled_cfi_unproven=1 tw_vptr_off=%#x",
             next_seq(), W(tw,0) - base_addr());
        (void)tw_clone_vptr;
#endif
        patch_bqp((void *)W(tw, 4), 0, 0);
    }
    return r;
}
typedef int (*convert_qbi_fn)(void *, const void *);
int id_convert_qbi(void *gui_out, const void *hidl_in)
    __asm__("_ZN7android10conversion9convertToEPNS_22IGraphicBufferProducer16QueueBufferInputERKNS_8hardware8graphics11bufferqueue4V1_022IGraphicBufferProducer16QueueBufferInputE");
int id_convert_qbi(void *gui_out, const void *hidl_in) {
    static convert_qbi_fn fn;
    static int n;
    unsigned seq = next_seq();
    int log = ++n <= 16, ret, rectfix = 0, cow = 0;
    /* RECT FIX3 copy-on-write buffers: stack, writable,
     * live exactly for the orig call below. copy_qbi =
     * 88B HIDL QBI (22 words); copy_rect = full rect. */
    unsigned copy_qbi[22];
    int copy_rect[4];
    const void *orig_in = hidl_in;
    /* RECT FIX3 caller predicate (identical fix2): computed EVERY call,
     * outside the log cap (QA s3.1); deep log reuses it. */
    unsigned caller = (unsigned)__builtin_return_address(0);
    unsigned base = base_addr();
    unsigned caller_off = base ? caller - base : 0;
    int caller_in_bqhelper =
        base && caller >= base && caller - base < 0x100000u;
    int owns_byte = -1;
    unsigned gb_seq = 0, owner_gen = 0;
    const char *dims_src = "none";
    const char *reason = "ok";
    void *dmg = (void *)0;
    if (!fn) fn = (convert_qbi_fn)orig("_ZN7android10conversion9convertToEPNS_22IGraphicBufferProducer16QueueBufferInputERKNS_8hardware8graphics11bufferqueue4V1_022IGraphicBufferProducer16QueueBufferInputE");
    if (log) {
        BLOG("seq=%u CONV.qbi.entry caller=%p caller_off=%#x "
             "caller_in_bqhelper=%d", seq, (const void *)caller,
             caller_off, caller_in_bqhelper);
        log_hidl1_input("CONV.qbi.hidl", seq, -1, hidl_in);
        log_hidl1_deep("CONV.qbi.hidl", seq, hidl_in);
        log_gui_input("CONV.qbi.gui_pre", seq, -1, gui_out);
    }
    if (!fn) { BLOGE("CONV.qbi orig NULL return 0"); return 0; }
    /* RECT FIX3 predicate+copy (AND, every call, outside
     * log cap; only log lines are cap16). Order identical
     * fix2: caller -> hidl ptr -> size -> owns -> dmg ptr
     * -> rect -> dims. Parcel rect dereferenced READ-ONLY
     * only after size==1 and ptr aligned. Any failure:
     * zero writes anywhere, hidl_in forwarded unchanged,
     * reason logged (cap16). Success: stack copy only,
     * ZERO parcel writes (fix2 SEGV_ACCERR lesson). */
    {
        int rect_readable = 0, rl = 0, rt = 0, rr = 0, rb = 0;
        unsigned fw = 0, fh = 0;
        if (caller_off != 0x27813u || !caller_in_bqhelper) {
            reason = "caller";
            if (hidl_in) owns_byte = (int)(W(hidl_in, 76) & 0xffu);
        } else if (!hidl_in) {
            reason = "ptr";
        } else if (W(hidl_in, 72) != 1) {
            reason = "size";
            owns_byte = (int)(W(hidl_in, 76) & 0xffu);
        } else if ((owns_byte = (int)(W(hidl_in, 76) & 0xffu)) != 1) {
            reason = "owns";
        } else if (!(dmg = (void *)W(hidl_in, 64)) ||
                   ((unsigned)dmg & 3u)) {
            reason = "ptr";
        } else if (WI(dmg,0) != 0 || WI(dmg,4) != 0 ||
                   WI(dmg,8) != -1 || WI(dmg,12) != -1) {
            reason = "rect";
            rect_readable = 1;
            rl = WI(dmg,0); rt = WI(dmg,4);
            rr = WI(dmg,8); rb = WI(dmg,12);
        } else {
            /* dims snapshot: packed word read ONCE under lock,
             * W/H derived from that single word (QA s3.4). */
            unsigned packed;
            int dstate;
            rect_readable = 1; rl = 0; rt = 0; rr = -1; rb = -1;
            obj_lock();
            packed = g_dims_packed;
            dstate = g_dims_state;
            gb_seq = g_dims_gb_seq;
            owner_gen = g_dims_owner_gen;
            __sync_lock_release(&g_obj_lock);
            fw = packed >> 16; fh = packed & 0xffffu;
            if (dstate == 2) {
                reason = "dims_conflict";
            } else if (dstate != 1 || !dims_sane_packed(packed)) {
                reason = "dims_unknown";
            } else {
                int wi;
                for (wi = 0; wi < 22; wi++)
                    copy_qbi[wi] = W(hidl_in, (unsigned)wi * 4u);
                copy_rect[0] = 0; copy_rect[1] = 0;
                copy_rect[2] = (int)fw; copy_rect[3] = (int)fh;
                copy_qbi[16] = (unsigned)copy_rect; /* +64 dmgPtr */
                orig_in = copy_qbi;
                rectfix = 1; cow = 1;
                dims_src = "request";
                reason = "ok";
            }
        }
        if (log && rectfix) {
            BLOG("seq=%u CONV.qbi.rectfix rectfix=1 caller_off=%#x "
                 "caller_in_bqhelper=%d owns=%d "
                 "before=0,0,-1,-1 after=0,0,%u,%u "
                 "dims_src=%s gb_seq=%u owner_gen=%u "
                 "cow=1 parcel_writes=0 parcel_dmgPtr=%p "
                 "copy_dmgPtr=%p reason=ok",
                 seq, caller_off, caller_in_bqhelper, owns_byte,
                 fw, fh, dims_src, gb_seq, owner_gen,
                 dmg, (const void *)copy_rect);
        } else if (log && rect_readable) {
            BLOG("seq=%u CONV.qbi.rectfix rectfix=0 caller_off=%#x "
                 "caller_in_bqhelper=%d owns=%d "
                 "before=%d,%d,%d,%d after=%d,%d,%d,%d "
                 "dims_src=%s gb_seq=%u owner_gen=%u "
                 "cow=0 parcel_writes=0 reason=%s fallback=fail_closed_orig_unchanged",
                 seq, caller_off, caller_in_bqhelper, owns_byte,
                 rl, rt, rr, rb, rl, rt, rr, rb,
                 dims_src, gb_seq, owner_gen, reason);
        } else if (log) {
            BLOG("seq=%u CONV.qbi.rectfix rectfix=0 caller_off=%#x "
                 "caller_in_bqhelper=%d owns=%d "
                 "before=unreadable after=unreadable "
                 "dims_src=%s gb_seq=%u owner_gen=%u "
                 "cow=0 parcel_writes=0 reason=%s fallback=fail_closed_orig_unchanged",
                 seq, caller_off, caller_in_bqhelper, owns_byte,
                 dims_src, gb_seq, owner_gen, reason);
        }
    }
    ret = fn(gui_out, orig_in);
    if (log) {
        /* parcel_rect_after: READ-ONLY re-read of parcel
         * rect (rectfix path only; dmg proven readable by
         * predicate) = evidence parcel stayed sentinel.
         * -999 = not re-read (predicate failed earlier). */
        int pa_l = rectfix ? WI(dmg, 0) : -999;
        int pa_t = rectfix ? WI(dmg, 4) : -999;
        int pa_r = rectfix ? WI(dmg, 8) : -999;
        int pa_b = rectfix ? WI(dmg, 12) : -999;
        BLOG("seq=%u CONV.qbi ret=%d rectfix=%d cow=%d "
             "parcel_writes=0 parcel_rect_after=%d,%d,%d,%d "
             "caller_off=%#x owns=%d dims_src=%s gb_seq=%u reason=%s",
             seq, ret, rectfix, cow, pa_l, pa_t, pa_r, pa_b,
             caller_off, owns_byte, dims_src, gb_seq, reason);
        log_gui_input("CONV.qbi.gui", seq, -1, gui_out);
        log_gui_input("CONV.qbi.gui_post", seq, -1, gui_out);
    }
    return ret;
}
typedef int (*wrap_anw_fn)(void *, const void *);
int id_wrap_anw(void *anw_out, const void *gb)
    __asm__("_ZN7android10conversion6wrapAsEPNS_8hardware5media4V1_09AnwBufferERKNS_13GraphicBufferE");
int id_wrap_anw(void *anw_out, const void *gb) {
    static wrap_anw_fn fn;
    static int n;
    unsigned seq = next_seq();
    int log = ++n <= 16, ret;
    if (!fn) fn = (wrap_anw_fn)orig("_ZN7android10conversion6wrapAsEPNS_8hardware5media4V1_09AnwBufferERKNS_13GraphicBufferE");
    if (!fn) { BLOGE("CONV.wrapAnw orig NULL return 0"); return 0; }
    ret = fn(anw_out, gb);
    if (log) {
        BLOG("seq=%u CONV.wrapAnw ret=%d anw_handle=%p anw_w=%u,%u,%u,%d,%u,%u,%u,%#x,%#x",
             seq, ret, anw_out ? (const void *)W(anw_out,0) : (void*)0,
             W(anw_out,16), W(anw_out,20), W(anw_out,24), WI(anw_out,28),
             W(anw_out,32), W(anw_out,36), W(anw_out,40),
             W(anw_out,48), W(anw_out,52));
        log_gb("CONV.wrapAnw.gb", seq, -1, gb);
    }
    return ret;
}
typedef int (*get_min_fn)(const void *);
int id_get_min(const void *core)
    __asm__("_ZNK7android15BufferQueueCore33getMinUndequeuedBufferCountLockedEv");
int id_get_min(const void *core) {
    static get_min_fn fn;
    static int n;
    int ret;
    if (!fn) fn = (get_min_fn)orig("_ZNK7android15BufferQueueCore33getMinUndequeuedBufferCountLockedEv");
    if (!fn) { BLOGE("CORE.getMinUndequeued orig NULL return 0"); return 0; }
    ret = fn(core);
    if (++n <= 32)
        BLOG("seq=%u CORE.getMinUndequeued core=%p ret=%d caller_off=%#x CONTROL",
             next_seq(), core, ret,
             (unsigned)__builtin_return_address(0) - base_addr());
    return ret;
}

/* ================= GBS probe v3 passthrough (unchanged behavior) */
struct entry {
    void *self;
    int cfg, added, emptied, frame, start, stop, rel, susp, eos;
};
static struct entry g_tab[16];
static struct entry *slot(void *self) {
    int i, free_i = -1;
    for (i = 0; i < 16; i++) {
        if (g_tab[i].self == self) return &g_tab[i];
        if (!g_tab[i].self && free_i < 0) free_i = i;
    }
    if (free_i < 0) return &g_tab[0];
    g_tab[free_i].self = self;
    return &g_tab[free_i];
}
typedef int (*configure_fn)(void *, const void *, int, int,
                            unsigned, unsigned, unsigned);
int gbs_configure(void *self, const void *comp, int dataspace, int bufcount,
                  unsigned w, unsigned h, unsigned usage)
    __asm__("_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjj");
int gbs_configure(void *self, const void *comp, int dataspace, int bufcount,
                  unsigned w, unsigned h, unsigned usage) {
    static configure_fn fn;
    struct entry *e = slot(self);
    int ret;
    if (!fn) fn = (configure_fn)orig(
        "_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjj");
    if (!fn) return -38;
    if (g_identity_fail || g_identity_fail_fwd || !g_bqp_patch_ok ||
        !g_bqp_reset_ok) {
        BLOGE("FAILSTOP identity_invalid=bqp_patch_or_layout GBS.configure "
              "identity_fail=%d fwd=%d bqp_patch_ok=%d bqp_reset_ok=%d "
              "return -38 codec_not_started", g_identity_fail,
              g_identity_fail_fwd, g_bqp_patch_ok, g_bqp_reset_ok);
        return -38;
    }
    ret = fn(self, comp, dataspace, bufcount, w, h, usage);
    e->cfg++;
    ALOGI("configure self=%p n=%d dataspace=%#x bufferCount=%d %ux%u usage=%#x ret=%d added=%d frame=%d",
          self, e->cfg, dataspace, bufcount, w, h, usage, ret, e->added, e->frame);
    BLOG("seq=%u GBS.configure self=%p bufferCount=%d usage=%#x ret=%d identity_layout=%d",
         next_seq(), self, bufcount, usage, ret,
         (g_bqp_patch_ok && g_bqp_reset_ok && !g_identity_fail &&
          !g_identity_fail_fwd) ? 1 : 0);
    return ret;
}
typedef int (*configure64_fn)(void *, const void *, int, int,
                              unsigned, unsigned, uint64_t);
int gbs_configure64(void *self, const void *comp, int dataspace, int bufcount,
                    unsigned w, unsigned h, uint64_t usage)
    __asm__("_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjy");
int gbs_configure64(void *self, const void *comp, int dataspace, int bufcount,
                    unsigned w, unsigned h, uint64_t usage) {
    static configure64_fn fn;
    struct entry *e = slot(self);
    int ret;
    if (!fn) fn = (configure64_fn)orig(
        "_ZN7android19GraphicBufferSource9configureERKNS_2spINS_16ComponentWrapperEEEiijjy");
    if (!fn) return -38;
    if (g_identity_fail || g_identity_fail_fwd || !g_bqp_patch_ok ||
        !g_bqp_reset_ok) {
        BLOGE("FAILSTOP identity_invalid=bqp_patch_or_layout GBS.configure64 "
              "identity_fail=%d fwd=%d bqp_patch_ok=%d bqp_reset_ok=%d "
              "return -38 codec_not_started", g_identity_fail,
              g_identity_fail_fwd, g_bqp_patch_ok, g_bqp_reset_ok);
        return -38;
    }
    ret = fn(self, comp, dataspace, bufcount, w, h, usage);
    e->cfg++;
    ALOGI("configure64 self=%p n=%d dataspace=%#x bufferCount=%d %ux%u usage=%#llx ret=%d",
          self, e->cfg, dataspace, bufcount, w, h,
          (unsigned long long)usage, ret);
    return ret;
}
typedef int (*void_fn)(void *);
#define WRAP_VOID(cname, mangled, field)                                     \
    int cname(void *self) __asm__(mangled);                                  \
    int cname(void *self) {                                                  \
        static void_fn fn;                                                   \
        struct entry *e = slot(self);                                        \
        int ret;                                                             \
        if (!fn) fn = (void_fn)orig(mangled);                                \
        if (!fn) return -38;                                                 \
        ret = fn(self);                                                      \
        e->field++;                                                          \
        ALOGI(#field " self=%p n=%d ret=%d cfg=%d added=%d emptied=%d frame=%d", \
              self, e->field, ret, e->cfg, e->added, e->emptied, e->frame);  \
        return ret;                                                          \
    }
WRAP_VOID(gbs_start, "_ZN7android19GraphicBufferSource5startEv", start)
WRAP_VOID(gbs_stop, "_ZN7android19GraphicBufferSource4stopEv", stop)
WRAP_VOID(gbs_release, "_ZN7android19GraphicBufferSource7releaseEv", rel)
WRAP_VOID(gbs_eos, "_ZN7android19GraphicBufferSource22signalEndOfInputStreamEv", eos)
typedef int (*added_fn)(void *, int);
int gbs_added(void *self, int id)
    __asm__("_ZN7android19GraphicBufferSource18onInputBufferAddedEi");
int gbs_added(void *self, int id) {
    static added_fn fn;
    struct entry *e = slot(self);
    int ret;
    if (!fn) fn = (added_fn)orig(
        "_ZN7android19GraphicBufferSource18onInputBufferAddedEi");
    if (!fn) return -38;
    ret = fn(self, id);
    e->added++;
    if (e->added <= 20 || (e->added % 100) == 0)
        ALOGI("onInputBufferAdded self=%p n=%d id=%d ret=%d frame=%d",
              self, e->added, id, ret, e->frame);
    return ret;
}
typedef int (*emptied_fn)(void *, int, int);
int gbs_emptied(void *self, int id, int fence)
    __asm__("_ZN7android19GraphicBufferSource20onInputBufferEmptiedEii");
int gbs_emptied(void *self, int id, int fence) {
    static emptied_fn fn;
    struct entry *e = slot(self);
    int ret;
    if (!fn) fn = (emptied_fn)orig(
        "_ZN7android19GraphicBufferSource20onInputBufferEmptiedEii");
    if (!fn) return -38;
    ret = fn(self, id, fence);
    e->emptied++;
    if (e->emptied <= 20 || (e->emptied % 100) == 0)
        ALOGI("onInputBufferEmptied self=%p n=%d id=%d fence=%d ret=%d frame=%d",
              self, e->emptied, id, fence, ret, e->frame);
    return ret;
}
typedef int (*suspend_fn)(void *, int, int64_t);
int gbs_suspend(void *self, int suspend, int64_t t)
    __asm__("_ZN7android19GraphicBufferSource10setSuspendEbx");
int gbs_suspend(void *self, int suspend, int64_t t) {
    static suspend_fn fn;
    struct entry *e = slot(self);
    int ret;
    if (!fn) fn = (suspend_fn)orig(
        "_ZN7android19GraphicBufferSource10setSuspendEbx");
    if (!fn) return -38;
    ret = fn(self, suspend, t);
    e->susp++;
    ALOGI("setSuspend self=%p n=%d suspend=%d t=%lld ret=%d frame=%d",
          self, e->susp, suspend, (long long)t, ret, e->frame);
    return ret;
}
typedef void (*frame_fn)(void *, const void *);
void gbs_frame(void *self, const void *item)
    __asm__("_ZN7android19GraphicBufferSource16onFrameAvailableERKNS_10BufferItemE");
void gbs_frame(void *self, const void *item) {
    static frame_fn fn;
    struct entry *e = slot(self);
    if (!fn) fn = (frame_fn)orig(
        "_ZN7android19GraphicBufferSource16onFrameAvailableERKNS_10BufferItemE");
    e->frame++;
    if (e->frame <= 20 || (e->frame % 100) == 0)
        ALOGI("onFrameAvailable self=%p n=%d added=%d emptied=%d start=%d",
              self, e->frame, e->added, e->emptied, e->start);
    if (fn) fn(self, item);
}

/* ---------- FENCE FIX5: Fence::unflatten interpose ----------
 * Delta tunggal vs fix3 (QA FENCE_LAYOUT s2-5). Signature
 * AAPCS 32-bit: r0=this, r1=&buffer, r2=&size, r3=&fds,
 * stack=&fdCount. Vendor layout [count,fd] fd=this[1];
 * donor layout [vptr,count,fd] fd=this[2] (tidak dibaca
 * di sini: forward utuh). */
typedef int (*fence_unflatten_fn)(void *, const void **, unsigned *,
                                  const int **, unsigned *);
__attribute__((visibility("default")))
int id_fence_unflatten(void *self, const void **buffer, unsigned *size,
                       const int **fds, unsigned *fd_count)
    __asm__("_ZN7android5Fence9unflattenERPKvRjRPKiS4_");
static fence_unflatten_fn g_fence_orig;
static int g_fence_orig_state; /* 0=untried 1=resolved (ok/gagal) */
static int g_fence_orig_src;   /* 0=none 1=libui_handle 2=rtld_next */
static void *g_fence_libui_handle;
static int g_fence_lock;
static int g_fence_vendor_logs;
static int g_fence_forward_logs;
int id_fence_unflatten(void *self, const void **buffer, unsigned *size,
                       const int **fds, unsigned *fd_count) {
    fence_unflatten_fn fn;
    Dl_info info;
    int first = 0, dl_ok = 0, vendor, ret, steal = 0, orig_src = 0;
    void *libui_handle = (void *)0;
    char err_libui[96], err_next[96];
    int this0, this1, fd_out = -999;
    unsigned caller, base, caller_off, num_fds = 0, size_in, fdc_in;
    int num_fds_read = 0, caller_in_bqhelper;
    info.dli_fname = (const char *)0;
    info.dli_fbase = (void *)0;
    info.dli_sname = (const char *)0;
    info.dli_saddr = (void *)0;
    err_libui[0] = 0; err_next[0] = 0;
    /* Orig di-cache sekali; dladdr sekali. Spinlock
     * hanya untuk resolve, log di luar lock. Urutan:
     * dlopen libui.so NOLOAD (instance sudah termuat
     * saja, nol muat salinan baru) + dlsym(handle),
     * fallback dlsym(RTLD_NEXT) -- raw F2 fix4:
     * RTLD_NEXT saja NULL di preload shim. Orig hanya
     * untuk forward + provenance; vendor parse di
     * bawah jalan tanpa orig. */
    while (__sync_lock_test_and_set(&g_fence_lock, 1)) { }
    if (!g_fence_orig_state) {
        const char *e;
        int k;
        g_fence_orig_state = 1;
        first = 1;
        fn = (fence_unflatten_fn)0;
        libui_handle = dlopen("libui.so", RTLD_NOW | RTLD_NOLOAD);
        g_fence_libui_handle = libui_handle;
        if (libui_handle) {
            fn = (fence_unflatten_fn)dlsym(
                libui_handle,
                "_ZN7android5Fence9unflattenERPKvRjRPKiS4_");
            if (fn && ((unsigned)(void *)fn & ~1u) ==
                      ((unsigned)(void *)id_fence_unflatten & ~1u))
                fn = (fence_unflatten_fn)0; /* orig==shim */
            if (fn) orig_src = 1; /* libui_handle */
        }
        if (!fn) {
            e = dlerror(); /* err tahap libui, salin sblm tertimpa */
            if (e) for (k = 0; k < 95 && e[k]; k++)
                       err_libui[k] = e[k], err_libui[k + 1] = 0;
            fn = (fence_unflatten_fn)dlsym(
                RTLD_NEXT, "_ZN7android5Fence9unflattenERPKvRjRPKiS4_");
            if (fn && ((unsigned)(void *)fn & ~1u) ==
                      ((unsigned)(void *)id_fence_unflatten & ~1u))
                fn = (fence_unflatten_fn)0; /* orig==shim */
            if (fn) orig_src = 2; /* rtld_next */
            else {
                e = dlerror();
                if (e) for (k = 0; k < 95 && e[k]; k++)
                           err_next[k] = e[k], err_next[k + 1] = 0;
            }
        }
        g_fence_orig = fn;
        g_fence_orig_src = orig_src;
        if (fn) dl_ok = dladdr((const void *)fn, &info);
    } else {
        fn = g_fence_orig;
        orig_src = g_fence_orig_src;
        libui_handle = g_fence_libui_handle;
    }
    __sync_lock_release(&g_fence_lock);
    if (first && fn) {
        BLOG("FENCE.orig dladdr=%d src=%s handle=%p path=%s "
             "base=%p sname=%s saddr=%p orig=%p orig_off=%#x "
             "err_libui=%s",
             dl_ok, orig_src == 1 ? "libui_handle" : "rtld_next",
             libui_handle,
             info.dli_fname ? info.dli_fname : "(null)",
             info.dli_fbase,
             info.dli_sname ? info.dli_sname : "(null)",
             info.dli_saddr, (const void *)fn,
             info.dli_fbase
                 ? (unsigned)(void *)fn - (unsigned)info.dli_fbase
                 : 0u,
             err_libui[0] ? err_libui : "(none)");
    } else if (first) {
        BLOGE("FENCE.orig dladdr=0 src=none handle=%p "
              "orig=NULL err_libui=%s err_next=%s "
              "vendor_parse=1 forward_fail_closed=1",
              libui_handle,
              err_libui[0] ? err_libui : "(none)",
              err_next[0] ? err_next : "(none)");
    }
    caller = (unsigned)__builtin_return_address(0);
    /* Base bqhelper dari cache saja: jalur Fence tidak
     * memicu dlopen/layout-check baru. Di rantai QBI,
     * id_convert_qbi sudah memanggil base_addr() sebelum
     * orig convertTo, jadi caller_off site terbaca. */
    base = (g_layout_ok == 1) ? g_base : 0;
    caller_off = base ? caller - base : 0;
    caller_in_bqhelper =
        base && caller >= base && caller - base < 0x100000u;
    this0 = self ? ((const int *)self)[0] : -999;
    this1 = self ? ((const int *)self)[1] : -999;
    size_in = *size;
    fdc_in = *fd_count;
    /* Diskriminator QA s3 exact, SEBELUM cek orig:
     * vendor parse tidak butuh orig (raw F2 fix4:
     * RTLD_NEXT NULL memblokir hit vendor [1,-1]).
     * Baca this[0]/this[1] saja sebelum keputusan;
     * forward argumen utuh. */
    vendor = self && ((const int *)self)[1] == -1 &&
             (unsigned)((const int *)self)[0] <= 0x10000u;
    if (vendor) {
        /* Replika VNDK31 exact, fd di this[1] STEAL. */
        if (*size < 4u) {
            ret = -12; /* NO_MEMORY, tanpa advance */
        } else {
            num_fds = *(const unsigned *)*buffer;
            num_fds_read = 1;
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
                    steal = 1;
                }
                ret = 0;
            }
        }
        fd_out = ((const int *)self)[1];
        if (__sync_add_and_fetch(&g_fence_vendor_logs, 1) <= 16)
            BLOG("seq=%u FENCE.unflatten vendor=1 forward=0 "
                 "caller=%p caller_off=%#x caller_in_bqhelper=%d "
                 "this=%p this0=%d this1=%d numFds=%u "
                 "numFds_read=%d fd=%d steal=%d ownership=steal "
                 "orig_missing=%d "
                 "size_in=%u size_out=%u fdCount_in=%u "
                 "fdCount_out=%u ret=%d",
                 next_seq(), (const void *)caller, caller_off,
                 caller_in_bqhelper, self, this0, this1, num_fds,
                 num_fds_read, fd_out, steal, fn ? 0 : 1,
                 size_in, *size, fdc_in, *fd_count, ret);
        return ret;
    }
    if (!fn) {
        /* Non-vendor tanpa orig: fail-closed -38,
         * argumen/this tidak disentuh. */
        if (__sync_add_and_fetch(&g_fence_forward_logs, 1) <= 16)
            BLOGE("seq=%u FENCE.unflatten vendor=0 forward=0 "
                  "orig_missing=1 fail_closed=1 caller=%p "
                  "caller_off=%#x caller_in_bqhelper=%d this=%p "
                  "this0=%d this1=%d numFds_read=0 fd=-999 ret=-38",
                  next_seq(), (const void *)caller, caller_off,
                  caller_in_bqhelper, self, this0, this1);
        return -38;
    }
    ret = fn(self, buffer, size, fds, fd_count);
    if (__sync_add_and_fetch(&g_fence_forward_logs, 1) <= 16)
        BLOG("seq=%u FENCE.unflatten vendor=0 forward=1 "
             "caller=%p caller_off=%#x caller_in_bqhelper=%d "
             "this=%p this0=%d this1=%d numFds_read=0 fd=-999 "
             "size_in=%u size_out=%u fdCount_in=%u "
             "fdCount_out=%u ret=%d",
             next_seq(), (const void *)caller, caller_off,
             caller_in_bqhelper, self, this0, this1, size_in,
             *size, fdc_in, *fd_count, ret);
    return ret;
}
