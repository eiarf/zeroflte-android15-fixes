#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <string.h>
#include <android/log.h>

#define LOG_TAG "HonorCameraTags"
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

typedef struct vendor_tag_ops vendor_tag_ops_t;
struct vendor_tag_ops {
    int (*get_tag_count)(const vendor_tag_ops_t *v);
    void (*get_all_tags)(const vendor_tag_ops_t *v, uint32_t *tag_array);
    const char *(*get_section_name)(const vendor_tag_ops_t *v, uint32_t tag);
    const char *(*get_tag_name)(const vendor_tag_ops_t *v, uint32_t tag);
    int (*get_tag_type)(const vendor_tag_ops_t *v, uint32_t tag);
    void *reserved[8];
};

typedef void (*get_vendor_tag_ops_fn)(vendor_tag_ops_t *ops);
typedef int (*hw_get_module_fn)(const char *id, const void **module);

static get_vendor_tag_ops_fn g_orig_get_vendor_tag_ops;
static vendor_tag_ops_t g_orig_ops;
static int g_orig_ready;

#define HONOR_TAG_CAMERA_SCENE_MODE 0x81000000u

static int honor_get_tag_count(const vendor_tag_ops_t *v) {
    (void)v;
    int orig = 0;
    if (g_orig_ready && g_orig_ops.get_tag_count) {
        orig = g_orig_ops.get_tag_count(&g_orig_ops);
        if (orig < 0) orig = 0;
    }
    ALOGI("get_tag_count orig=%d total=%d", orig, orig + 1);
    return orig + 1;
}

static void honor_get_all_tags(const vendor_tag_ops_t *v, uint32_t *tag_array) {
    (void)v;
    int orig = 0;
    if (g_orig_ready && g_orig_ops.get_tag_count && g_orig_ops.get_all_tags) {
        orig = g_orig_ops.get_tag_count(&g_orig_ops);
        if (orig < 0) orig = 0;
        if (orig > 0) g_orig_ops.get_all_tags(&g_orig_ops, tag_array);
    }
    tag_array[orig] = HONOR_TAG_CAMERA_SCENE_MODE;
}

static const char *honor_get_section_name(const vendor_tag_ops_t *v, uint32_t tag) {
    (void)v;
    if (tag == HONOR_TAG_CAMERA_SCENE_MODE) return "com.hihonor.capture.metadata";
    if (g_orig_ready && g_orig_ops.get_section_name) return g_orig_ops.get_section_name(&g_orig_ops, tag);
    return NULL;
}

static const char *honor_get_tag_name(const vendor_tag_ops_t *v, uint32_t tag) {
    (void)v;
    if (tag == HONOR_TAG_CAMERA_SCENE_MODE) return "cameraSceneMode";
    if (g_orig_ready && g_orig_ops.get_tag_name) return g_orig_ops.get_tag_name(&g_orig_ops, tag);
    return NULL;
}

static int honor_get_tag_type(const vendor_tag_ops_t *v, uint32_t tag) {
    (void)v;
    if (tag == HONOR_TAG_CAMERA_SCENE_MODE) return 1; /* TYPE_INT32 */
    if (g_orig_ready && g_orig_ops.get_tag_type) return g_orig_ops.get_tag_type(&g_orig_ops, tag);
    return -1;
}

static void honor_get_vendor_tag_ops(vendor_tag_ops_t *ops) {
    if (!ops) return;
    for (unsigned i=0;i<sizeof(g_orig_ops);i++) ((char*)&g_orig_ops)[i]=0;
    g_orig_ready = 0;
    if (g_orig_get_vendor_tag_ops && g_orig_get_vendor_tag_ops != honor_get_vendor_tag_ops) {
        g_orig_get_vendor_tag_ops(&g_orig_ops);
        g_orig_ready = 1;
    }
    for (unsigned i=0;i<sizeof(*ops);i++) ((char*)ops)[i]=0;
    ops->get_tag_count = honor_get_tag_count;
    ops->get_all_tags = honor_get_all_tags;
    ops->get_section_name = honor_get_section_name;
    ops->get_tag_name = honor_get_tag_name;
    ops->get_tag_type = honor_get_tag_type;
    ALOGI("get_vendor_tag_ops wrapped orig_ready=%d", g_orig_ready);
}

/* ---- v2: scrub Honor vendor tag from settings before HAL sees it ---- */
typedef struct { uint32_t index; uint32_t tag; uint8_t type; uint32_t count; void *data; } meta_entry_t;
typedef void *(*copy_meta_fn)(const void *, unsigned); typedef unsigned (*size_meta_fn)(const void *);
typedef int (*find_meta_fn)(void *, uint32_t, meta_entry_t *);
typedef int (*delete_meta_fn)(void *, uint32_t);
typedef int (*update_meta_fn)(void *, uint32_t, const void *, unsigned, meta_entry_t *);
typedef int (*add_meta_fn)(void *, uint32_t, const void *, unsigned);
typedef void (*free_meta_fn)(void *);
typedef int (*process_req_fn)(const void *, void *);
typedef int (*open_fn)(const void *, const char *, void **);

static process_req_fn g_orig_process_req;
static open_fn g_orig_open;
static copy_meta_fn p_copy; static size_meta_fn p_size; static find_meta_fn p_find;
static delete_meta_fn p_delete; static free_meta_fn p_free; static update_meta_fn p_update;
static add_meta_fn p_add;
static int g_meta_ready, g_scrub_logged, g_req_count, g_blob_log_count, g_face_logged;


static uint32_t rd32(const void *base, unsigned off){ return *(const uint32_t*)((uintptr_t)base+off); }
static void *rdptr(const void *base, unsigned off){ return *(void *const *)((uintptr_t)base+off); }
static void v3_log_request(void *request){
    uint32_t frame=rd32(request,0); uint32_t n=rd32(request,12); void *bufs=rdptr(request,16);
    if(n>8)n=8;
    int has_blob=0;
    if(bufs) for(uint32_t i=0;i<n;i++){ void *b=(void*)((uintptr_t)bufs+i*20); void *st=rdptr(b,0); if(st && rd32(st,12)==0x21) has_blob=1; }
    int full = (frame<=15) || (has_blob && g_blob_log_count<4);
    if(has_blob && full) g_blob_log_count++;
    if(!full || !bufs) return;
    ALOGI("v4 req frame=%u nout=%u blob=%d",frame,n,has_blob);
    for(uint32_t i=0;i<n;i++){
        void *b=(void*)((uintptr_t)bufs+i*20); void *st=rdptr(b,0); void *slot=rdptr(b,4);
        void *handle=slot?*(void**)slot:0;
        if(st) ALOGI("v4 frame=%u buf%u stream=%p %ux%u fmt=%x usage=%x ds=%x slot=%p handle=%p status=%d acq=%d rel=%d",frame,i,st,rd32(st,4),rd32(st,8),rd32(st,12),rd32(st,16),rd32(st,28),slot,handle,(int)rd32(b,8),(int)rd32(b,12),(int)rd32(b,16));
        else ALOGI("v4 frame=%u buf%u stream=NULL slot=%p handle=%p status=%d acq=%d rel=%d",frame,i,slot,handle,(int)rd32(b,8),(int)rd32(b,12),(int)rd32(b,16));
        if(handle && (((uintptr_t)handle)&3)==0){
            const int *nh=(const int*)handle;
            if(nh[0]==12 && nh[1]==2 && nh[2]==37) ALOGI("v4 id frame=%u buf%u fd=%d,%d ints=%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x",frame,i,nh[3],nh[4],nh[5],nh[6],nh[7],nh[8],nh[9],nh[10],nh[11],nh[12],nh[13],nh[14],nh[15],nh[16],nh[17],nh[18],nh[19],nh[20],nh[21],nh[22],nh[23],nh[24],nh[25],nh[26],nh[27],nh[28],nh[29],nh[30],nh[31],nh[32],nh[33],nh[34],nh[35],nh[36],nh[37],nh[38],nh[39],nh[40],nh[41]);
            else ALOGI("v4 id-invalid frame=%u buf%u version=%d fds=%d ints=%d",frame,i,nh[0],nh[1],nh[2]);
        } else ALOGI("v4 id-invalid frame=%u buf%u handle=%p",frame,i,handle);
    }
}

/* ---- v6: stabilisasi isi native_handle per-request (satu variabel vs v5) ----
   Provider legacy memberi clone handle di alamat daur ulang; HAL era
   register-buffer menyimpan pointer handle dan membacanya belakangan
   (unlock/getBuffer), saat isi clone sudah berganti/sampah (unlock ret-22
   di v5). Deep-copy handle valid ke alokasi shim yang tidak pernah
   berubah/dibebaskan selama sesi, tukar *slot sebelum HAL melihatnya.
   v8: fd di copy di-dup() dari fd clone asli (clone didaur ulang provider,
   nomor fd-nya ditutup/dipakai ulang; copy wajib punya dup sendiri seperti
   native_handle_clone). Dup gagal = fail-closed passthrough orig, dup
   sebagian ditutup, copy tidak masuk tabel. Dup terpasang tidak pernah
   di-close. Tanpa free, tanpa intercept result.
   Handle tidak valid = passthrough apa adanya. */
void *malloc(size_t size);
void free(void *);
void *memcpy(void *dst, const void *src, size_t n);
int dup(int fd);
int close(int fd);
#define V6_STAB_CAP 4096
static struct { void *copy; const void *orig; } g_v6_table[V6_STAB_CAP];
static volatile int g_v6_n, g_v6_log_n, g_v6_skip_n, g_v6_cap_logged;
static volatile int g_v7_dedupe_log_n;
static volatile int g_v8_dup_log_n, g_v8_dupfail_log_n;

static void v6_stabilize(void *request) {
    uint32_t frame = rd32(request, 0);
    uint32_t n = rd32(request, 12);
    void *bufs = rdptr(request, 16);
    if (n > 8 || !bufs) {
        int s = __sync_fetch_and_add(&g_v6_skip_n, 1);
        if (s < 20) ALOGI("v6 stab-skip frame=%u nout=%u bufs=%p", frame, n, bufs);
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        void *b = (void *)((uintptr_t)bufs + i * 20);
        void *st = rdptr(b, 0);
        void **slot = (void **)rdptr(b, 4);
        void *handle = slot ? *slot : NULL;
        if (!handle || (((uintptr_t)handle) & 3)) {
            int s = __sync_fetch_and_add(&g_v6_skip_n, 1);
            if (s < 20) ALOGI("v6 stab-skip frame=%u buf%u slot=%p handle=%p", frame, i, (void *)slot, handle);
            continue;
        }
        const int *nh = (const int *)handle;
        if (nh[0] != 12 || nh[1] < 0 || nh[1] > 4 || nh[2] < 0 || nh[2] > 64) {
            int s = __sync_fetch_and_add(&g_v6_skip_n, 1);
            if (s < 20) ALOGI("v6 stab-skip frame=%u buf%u version=%d fds=%d ints=%d", frame, i, nh[0], nh[1], nh[2]);
            continue;
        }
        /* ---- v7 dedupe cap4096 (prasyarat terpisah, bukan variabel isi) ----
           Copy lama dipakai lagi bila handle sudah copy shim, atau isi
           handle cocok kunci identitas buffer copy lama. Kunci bukan
           alamat orig. Hanya layout >=2fd/>33ints yang boleh key-reuse;
           layout lain (mis. BLOB) alokasi seperti v6. v8: kunci TANPA
           perbandingan fd (fd copy nomor dup, fd orig nomor daur ulang,
           bukan identitas buffer). Isi copy identik kecuali nomor fd dup
           yang sah, jadi dedupe tidak mengubah isi preview. */
        {
            int lim = g_v6_n; if (lim > V6_STAB_CAP) lim = V6_STAB_CAP;
            void *reuse = NULL; int reuse_kind = 0;
            for (int j = 0; j < lim; j++) {
                /* acquire: isi copy wajib terlihat utuh sesudah publish */
                const int *cp = (const int *)__atomic_load_n(
                    &g_v6_table[j].copy, __ATOMIC_ACQUIRE);
                if (!cp) continue;
                if ((void *)cp == handle) { reuse = (void *)cp; reuse_kind = 1; break; }
                if (nh[1] >= 2 && nh[2] > 33 && cp[0] == 12 && cp[1] == nh[1] && cp[2] == nh[2]) {
                    const int *ci = cp + 3 + cp[1];
                    const int *hi = nh + 3 + nh[1];
                    if (ci[7] == hi[7] && ci[11] == hi[11] && ci[12] == hi[12] && ci[13] == hi[13]
                        && ci[27] == hi[27] && ci[28] == hi[28] && ci[31] == hi[31] && ci[33] == hi[33]) {
                        reuse = (void *)cp; reuse_kind = 2; break;
                    }
                }
            }
            if (reuse) {
                *slot = reuse;
                int ln = __sync_fetch_and_add(&g_v7_dedupe_log_n, 1);
                if (ln < 20) ALOGI("v7 dedupe %s frame=%u buf%u handle=%p copy=%p",
                                   reuse_kind == 1 ? "copy-reuse" : "key-reuse", frame, i, handle, reuse);
                continue;
            }
        }
        /* hardened race: copy dibangun utuh (malloc+memcpy+dup) SEBELUM
           slot tabel direservasi/dipublish dan sebelum *slot ditukar.
           freeBuffer tidak mungkin menerima copy yang belum terpublish;
           copy cap-full tidak pernah lolos ke HAL. */
        void *copy = malloc((size_t)(3 + nh[1] + nh[2]) * 4);
        if (!copy) {
            int s = __sync_fetch_and_add(&g_v6_skip_n, 1);
            if (s < 20) ALOGI("v6 stab-skip frame=%u buf%u malloc-fail fds=%d ints=%d", frame, i, nh[1], nh[2]);
            continue;
        }
        memcpy(copy, handle, (size_t)(3 + nh[1] + nh[2]) * 4);
        {
            int *cw = (int *)copy;
            int orig0 = nh[1] > 0 ? nh[3] : -1;
            int orig1 = nh[1] > 1 ? nh[4] : -1;
            int dup_fail_fd = -2;
            for (int k = 0; k < nh[1]; k++) {
                if (nh[3 + k] < 0) continue;
                int d = dup(nh[3 + k]);
                if (d < 0) { dup_fail_fd = nh[3 + k]; break; }
                cw[3 + k] = d;
            }
            if (dup_fail_fd != -2) {
                for (int k = 0; k < nh[1]; k++)
                    if (nh[3 + k] >= 0 && cw[3 + k] != nh[3 + k]) close(cw[3 + k]);
                int ln = __sync_fetch_and_add(&g_v8_dupfail_log_n, 1);
                if (ln < 20) ALOGI("v8 dup-fail frame=%u buf%u fd=%d", frame, i, dup_fail_fd);
                free(copy);
                continue;
            }
            int ln = __sync_fetch_and_add(&g_v8_dup_log_n, 1);
            if (ln < 20) ALOGI("v8 dup frame=%u buf%u fds=%d,%d->%d,%d", frame, i,
                               orig0, orig1,
                               nh[1] > 0 ? cw[3] : -1, nh[1] > 1 ? cw[4] : -1);
        }
        int idx = __sync_fetch_and_add(&g_v6_n, 1);
        if (idx >= V6_STAB_CAP) {
            int *cw = (int *)copy;
            for (int k = 0; k < nh[1]; k++)
                if (nh[3 + k] >= 0 && cw[3 + k] != nh[3 + k]) close(cw[3 + k]);
            free(copy);
            if (__sync_fetch_and_add(&g_v6_cap_logged, 1) == 0)
                ALOGI("v6 stab-cap frame=%u buf%u cap=%d passthrough", frame, i, V6_STAB_CAP);
            continue;
        }
        g_v6_table[idx].orig = handle;
        /* release publish: pembaca acquire tidak melihat copy setengah jadi */
        __atomic_store_n(&g_v6_table[idx].copy, copy, __ATOMIC_RELEASE);
        *slot = copy;
        int ln = __sync_fetch_and_add(&g_v6_log_n, 1);
        if (ln < 20)
            ALOGI("v6 stab frame=%u buf%u orig=%p copy=%p fds=%d ints=%d fmt=%x",
                  frame, i, handle, copy, nh[1], nh[2], st ? rd32(st, 12) : 0);
    }
}

/* ---- v9.1: logger process_capture_result passthrough, nol mutasi ----
   Satu variabel koreksi slot vs v9 eb1cb5a3 (basis v8 dup+dedupe utuh):
   v9 membungkus callback_ops+4 yang ternyata notify (raw 0752 hanya
   5 log shutter notify). Disassembly libexynoscamera3 9e39f6da:
   m_callbackCaptureRequest 0xb1be4 memanggil ops+0 (ldr r2,[r0]),
   m_callbackNotifyRequest 0xb1b50 memanggil ops+4 (ldr r2,[r0,#4]).
   Jadi patch initialize (ops+0) di honor_open, bungkus callback_ops+0
   (process_capture_result; notify +4 tidak disentuh), log identitas
   result throttle 20 (metadata-only throttle 5 terpisah), lalu panggil
   callback asli persis sekali argumen identik. Tidak menulis byte apa
   pun ke result/output buffer/slot/handle/fence. Orig callback null =
   log throttle + return, tidak crash. Orig initialize null =
   fail-closed return -1 tanpa patch apa pun. */
typedef int (*initialize_fn)(const void *, const void *);
typedef void (*process_result_fn)(const void *, const void *);
static initialize_fn g_orig_initialize;
static process_result_fn g_orig_process_result;
static volatile int g_v9_result_log_n, g_v9_meta_log_n, g_v9_orignull_log_n;
static volatile int g_v9_wrap_logged;

/* ---- v10: logger metadata AE/sensor request+result, nol mutasi ----
   Satu variabel vs v9.1 (basis v8 dup+dedupe + logger result utuh):
   baca tag AE/sensor dari copy settings request (sebelum scrub/face)
   dan dari result metadata (sebelum callback asli), throttle 20
   pertama nout>=1 bukan BLOB + frame kelipatan 60 s.d. 300.
   Hanya p_find (baca); tidak p_update/p_delete atas tag AE/sensor,
   tidak menulis settings/result/slot/handle/fence. Tag absent /
   find_rc!=0 / tipe tidak cocok / count kurang / data null =
   sentinel -999 per field. Tipe metadata: BYTE=0 INT32=1 INT64=3. */
static volatile int g_v10_req_log_n, g_v10_res_log_n;
static volatile int g_v10_req_mask60, g_v10_res_mask60;
static volatile int g_v10_req_unavail_logged, g_v10_res_unavail_logged;

static int v10_get_byte(void *meta, uint32_t tag) {
    meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
    if (p_find(meta, tag, &e) != 0 || e.type != 0 || e.count < 1 || !e.data)
        return -999;
    return ((const uint8_t *)e.data)[0];
}
static int v10_get_i32(void *meta, uint32_t tag) {
    meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
    if (p_find(meta, tag, &e) != 0 || e.type != 1 || e.count < 1 || !e.data)
        return -999;
    return ((const int *)e.data)[0];
}
static long long v10_get_i64(void *meta, uint32_t tag) {
    meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
    if (p_find(meta, tag, &e) != 0 || e.type != 3 || e.count < 1 || !e.data)
        return -999;
    return ((const long long *)e.data)[0];
}
/* ---- v11: logger metadata ISP request+result, nol mutasi ----
   Satu variabel vs v10 (basis v8 dup+dedupe + logger result v9.1 +
   logger meta AE v10 utuh): di titik log yang sama, sesudah baris
   v10 meta, baca tag ISP tonemap/color/blackLevel/AWB/mode dari
   settings request dan result metadata, throttle identik v10.
   Hanya p_find (baca); tidak p_update/p_delete, tidak menulis
   settings/result/slot/handle/fence. Sentinel -999 per field
   (absent != 0), NaN -998, float milli-int clamp tanpa libm.
   Tipe metadata: BYTE=0 FLOAT=2 RATIONAL=5. */
static int v11_milli(float f) {
    if (f != f) return -998;
    if (f > 999.999f) return 999999;
    if (f < -999.999f) return -999999;
    return (int)(f * 1000.0f);
}
static int v11_get_floats(void *meta, uint32_t tag, const int *idx, int n,
                          int *out) {
    meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
    for (int i = 0; i < n; i++) out[i] = -999;
    if (p_find(meta, tag, &e) != 0 || e.type != 2 || e.count < 1 || !e.data)
        return -999;
    for (int i = 0; i < n; i++) {
        if (idx[i] >= 0 && (uint32_t)idx[i] < e.count)
            out[i] = v11_milli(((const float *)e.data)[idx[i]]);
    }
    return (int)e.count;
}
static void v11_curve(void *meta, uint32_t tag, int *n_out, int vals[5],
                      int *max_out) {
    meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
    *n_out = -999; *max_out = -999;
    for (int i = 0; i < 5; i++) vals[i] = -999;
    if (p_find(meta, tag, &e) != 0 || e.type != 2 || e.count < 1 || !e.data)
        return;
    *n_out = (int)e.count;
    if (e.count > 256) return;
    {
        const float *d = (const float *)e.data;
        uint32_t n = e.count;
        int idx[5];
        idx[0] = 0; idx[1] = (int)(n / 4); idx[2] = (int)(n / 2);
        idx[3] = (int)((3 * n) / 4); idx[4] = (int)(n - 1);
        for (int i = 0; i < 5; i++) vals[i] = v11_milli(d[idx[i]]);
        *max_out = v11_milli(d[0]);
        for (uint32_t i = 1; i < n; i++) {
            int v = v11_milli(d[i]);
            if (v > *max_out) *max_out = v;
        }
    }
}
static void v11_log_isp(const char *where, uint32_t frame, void *m) {
    static const int gain_idx[4] = {0, 1, 2, 3};
    int gains[4];
    int diag_num[3], diag_den[3];
    int curve_n[3], curve_vals[3][5], curve_max[3];
    ALOGI("v11 isp1 %s frame=%u ccMode=%d ccAberr=%d toneMode=%d blLock=%d awbMode=%d awbLock=%d awbState=%d scene=%d effect=%d nr=%d edge=%d hot=%d demosaic=%d shading=%d",
          where, frame,
          v10_get_byte(m, 0x00000000u), v10_get_byte(m, 0x00000003u),
          v10_get_byte(m, 0x00130003u), v10_get_byte(m, 0x00160000u),
          v10_get_byte(m, 0x00010007u), v10_get_byte(m, 0x00010006u),
          v10_get_byte(m, 0x00010022u), v10_get_byte(m, 0x00010010u),
          v10_get_byte(m, 0x0001000eu), v10_get_byte(m, 0x000a0000u),
          v10_get_byte(m, 0x00030000u), v10_get_byte(m, 0x00060000u),
          v10_get_byte(m, 0x00020000u), v10_get_byte(m, 0x00100000u));
    v11_get_floats(m, 0x00000002u, gain_idx, 4, gains);
    for (int i = 0; i < 3; i++) { diag_num[i] = -999; diag_den[i] = -999; }
    {
        meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
        if (p_find(m, 0x00000001u, &e) == 0 && e.type == 5 &&
            e.count >= 9 && e.data) {
            const int *r = (const int *)e.data;
            static const int diag_idx[3] = {0, 4, 8};
            for (int i = 0; i < 3; i++) {
                int num = r[diag_idx[i] * 2];
                int den = r[diag_idx[i] * 2 + 1];
                if (den != 0) { diag_num[i] = num; diag_den[i] = den; }
            }
        }
    }
    v11_curve(m, 0x00130000u, &curve_n[0], curve_vals[0], &curve_max[0]);
    v11_curve(m, 0x00130001u, &curve_n[1], curve_vals[1], &curve_max[1]);
    v11_curve(m, 0x00130002u, &curve_n[2], curve_vals[2], &curve_max[2]);
    ALOGI("v11 isp2 %s frame=%u gains=%d,%d,%d,%d ccDiag=%d/%d,%d/%d,%d/%d curveR n=%d %d,%d,%d,%d,%d max=%d curveG n=%d %d,%d,%d,%d,%d max=%d curveB n=%d %d,%d,%d,%d,%d max=%d",
          where, frame,
          gains[0], gains[1], gains[2], gains[3],
          diag_num[0], diag_den[0], diag_num[1], diag_den[1],
          diag_num[2], diag_den[2],
          curve_n[0], curve_vals[0][0], curve_vals[0][1], curve_vals[0][2],
          curve_vals[0][3], curve_vals[0][4], curve_max[0],
          curve_n[1], curve_vals[1][0], curve_vals[1][1], curve_vals[1][2],
          curve_vals[1][3], curve_vals[1][4], curve_max[1],
          curve_n[2], curve_vals[2][0], curve_vals[2][1], curve_vals[2][2],
          curve_vals[2][3], curve_vals[2][4], curve_max[2]);
}
/* ---- v14 gate per-device (amendemen rear plan 2fb9d792 S3) ----
   Gain 16x spesifik front (rasio AWB + faktor dari pixel front);
   tidak boleh bocor ke rear sebelum baseline rear terukur.
   honor_open menyimpan pemetaan *device ptr -> id numerik (tabel
   4 entri, entri ptr sama ditimpa pada open berikutnya menutup
   ptr-reuse sesudah close). honor_process_req lookup dev; paksa
   cc hanya bila id==1 (front). Id==0 (rear) dan id tak dikenal =
   passthrough cc fail-closed (skip, nol entry cc berubah),
   scrub/face/logger/stabilisasi/dup tetap jalan semua device. */
#define V14_DEV_CAP 4
static struct { const void *dev; int id; } g_v14_devs[V14_DEV_CAP];
static volatile int g_v14_dev_next;
static int v14_parse_id(const char *id) {
    if (!id || !id[0]) return -1;
    int v = 0;
    for (int i = 0; id[i]; i++) {
        if (id[i] < '0' || id[i] > '9') return -1;
        v = v * 10 + (id[i] - '0');
        if (v > 999) return -1;
    }
    return v;
}
static void v14_record_open(const char *id, const void *dev) {
    int parsed = v14_parse_id(id);
    int slot = -1;
    for (int i = 0; i < V14_DEV_CAP; i++)
        if (g_v14_devs[i].dev == dev) { slot = i; break; }
    if (slot < 0)
        for (int i = 0; i < V14_DEV_CAP; i++)
            if (!g_v14_devs[i].dev) { slot = i; break; }
    if (slot < 0) {
        slot = g_v14_dev_next;
        g_v14_dev_next = (g_v14_dev_next + 1) % V14_DEV_CAP;
    }
    g_v14_devs[slot].dev = dev;
    g_v14_devs[slot].id = parsed;
    ALOGI("v14 open id=%s dev=%p", id ? id : "(null)", dev);
}
static int v14_lookup_dev(const void *dev) {
    if (!dev) return -1;
    for (int i = 0; i < V14_DEV_CAP; i++)
        if (g_v14_devs[i].dev == dev) return g_v14_devs[i].id;
    return -1;
}
/* ---- v14: paksa colorCorrection gain scaling 16x ----
   Satu variabel vs v13 (basis v8 dup+dedupe + logger result v9.1 +
   meta AE v10 + ISP v11 utuh; audit AGENT_CAMERA_GAIN_JPEG
   b93afeb0 S5; paksa tonemap curam v13 DIHAPUS, tonemap kembali
   template FAST): di copy settings SETIAP request settings-bearing
   TERMASUK BLOB (scaling benar preview+still), sesudah logger req
   v10/v11 (nilai asli template) dan sebelum scrub/face, verifikasi
   dulu: ccMode 0x00000000 BYTE count>=1, awbMode 0x00010007 bila
   ada harus BYTE 0 (TRANSFORM_MATRIX diabaikan bila awbMode!=OFF;
   awbMode tidak diubah), gains 0x00000002 bila ada FLOAT count==4,
   transform 0x00000001 bila ada RATIONAL count==9, p_add ter-
   resolve. Baru mutasi: ccMode byte->0 (p_update count sama),
   gains->{15.512,8,8,17.936} (rasio AWB v13 x8) dan transform->
   identitas x2 diag 2/1 (total 16x) via p_update bila ada /
   p_add bila absent (copy slack +512). Fail-closed: verifikasi
   gagal = path=fail rc=-2 nol entry berubah; rc mutasi !=0 =
   path=fail berhenti, changed hanya 1 bila ketiga mutasi rc0.
   Gate per-device di atas: hanya id==1 dipaksa; rear/unknown
   skip fail-closed. Scrub/face tetap jalan seperti v13. Echo dibaca
   logger v11 isp1 ccMode/toneMode + isp2 gains/ccDiag/curve. */
static volatile int g_v14_gain_log_n, g_v14_blob_log_n;
static int v14_force_gain(void *request, void *copy, int dev_id) {
    uint32_t frame = rd32(request, 0);
    uint32_t n = rd32(request, 12);
    void *bufs = rdptr(request, 16);
    if (n == 0 || !bufs) return 0;
    uint32_t lim = n > 8 ? 8 : n;
    int blob = 0;
    for (uint32_t i = 0; i < lim; i++) {
        void *b = (void *)((uintptr_t)bufs + i * 20);
        void *st = rdptr(b, 0);
        if (st && rd32(st, 12) == 0x21) blob = 1;
    }
    if (dev_id != 1) {
        const char *skip = dev_id == 0 ? "skip-rear" : "skip-unknown";
        int sln = __sync_fetch_and_add(&g_v14_gain_log_n, 1);
        int sshow = sln < 20;
        if (blob) {
            int sbl = __sync_fetch_and_add(&g_v14_blob_log_n, 1);
            if (sbl < 4) sshow = 1;
        }
        if (sshow)
            ALOGI("v14 gain req frame=%u blob=%d devId=%d beforeCcMode=%d gainsPath=%s transformPath=%s rc=%d",
                  frame, blob, dev_id, -999, skip, skip, -3);
        return 0;
    }
    meta_entry_t em, eg, et, ea;
    for (unsigned i = 0; i < sizeof(em); i++) ((char *)&em)[i] = 0;
    for (unsigned i = 0; i < sizeof(eg); i++) ((char *)&eg)[i] = 0;
    for (unsigned i = 0; i < sizeof(et); i++) ((char *)&et)[i] = 0;
    for (unsigned i = 0; i < sizeof(ea); i++) ((char *)&ea)[i] = 0;
    int before_cc = -999;
    int gains_present = 0, transform_present = 0;
    int ok = 1;
    if (!p_add) ok = 0;
    if (p_find(copy, 0x00000000u, &em) != 0 || em.type != 0 ||
        em.count < 1 || em.count > 64 || !em.data)
        ok = 0;
    else
        before_cc = ((const uint8_t *)em.data)[0];
    if (p_find(copy, 0x00010007u, &ea) == 0) {
        if (ea.type != 0 || ea.count < 1 || !ea.data ||
            ((const uint8_t *)ea.data)[0] != 0)
            ok = 0;
    }
    if (p_find(copy, 0x00000002u, &eg) == 0) {
        gains_present = 1;
        if (eg.type != 2 || eg.count != 4 || !eg.data) ok = 0;
    }
    if (p_find(copy, 0x00000001u, &et) == 0) {
        transform_present = 1;
        if (et.type != 5 || et.count != 9 || !et.data) ok = 0;
    }
    const char *gains_path = "fail";
    const char *transform_path = "fail";
    int rc = -2;
    if (ok) {
        uint8_t zero_mode[64];
        for (unsigned i = 0; i < sizeof(zero_mode); i++) zero_mode[i] = 0;
        static const float gains[4] = {15.512f, 8.0f, 8.0f, 17.936f};
        static const int transform[18] = {2,1, 0,1, 0,1,
                                          0,1, 2,1, 0,1,
                                          0,1, 0,1, 2,1};
        rc = p_update(copy, em.index, zero_mode, em.count, NULL);
        if (rc == 0) {
            rc = gains_present
                ? p_update(copy, eg.index, gains, 4, NULL)
                : p_add(copy, 0x00000002u, gains, 4);
            if (rc == 0) gains_path = gains_present ? "update" : "add";
        }
        if (rc == 0) {
            rc = transform_present
                ? p_update(copy, et.index, transform, 9, NULL)
                : p_add(copy, 0x00000001u, transform, 9);
            if (rc == 0)
                transform_path = transform_present ? "update" : "add";
        }
    }
    int ln = __sync_fetch_and_add(&g_v14_gain_log_n, 1);
    int show = ln < 20;
    if (blob) {
        int bl = __sync_fetch_and_add(&g_v14_blob_log_n, 1);
        if (bl < 4) show = 1;
    }
    if (show)
        ALOGI("v14 gain req frame=%u blob=%d devId=%d beforeCcMode=%d gainsPath=%s transformPath=%s rc=%d",
              frame, blob, dev_id, before_cc, gains_path, transform_path, rc);
    return rc == 0;
}
static void v10_log_meta(const char *where, uint32_t frame, const void *meta) {
    if (!meta || g_meta_ready != 1 || !p_find) {
        volatile int *flag = (where[2] == 'q')
            ? &g_v10_req_unavail_logged : &g_v10_res_unavail_logged;
        if (__sync_fetch_and_add(flag, 1) == 0)
            ALOGI("v10 meta %s frame=%u unavailable", where, frame);
        return;
    }
    void *m = (void *)meta;
    int fps0 = -999, fps1 = -999;
    {
        meta_entry_t e; for (unsigned i = 0; i < sizeof(e); i++) ((char *)&e)[i] = 0;
        if (p_find(m, 0x00010005u, &e) == 0 && e.type == 1 && e.count >= 2 && e.data) {
            fps0 = ((const int *)e.data)[0];
            fps1 = ((const int *)e.data)[1];
        }
    }
    ALOGI("v10 meta %s frame=%u mode=%d intent=%d aeMode=%d aeLock=%d aeComp=%d aeState=%d fps=%d,%d exp=%lld dur=%lld iso=%d ts=%lld",
          where, frame,
          v10_get_byte(m, 0x0001000fu), v10_get_byte(m, 0x0001000du),
          v10_get_byte(m, 0x00010003u), v10_get_byte(m, 0x00010002u),
          v10_get_i32(m, 0x00010001u), v10_get_byte(m, 0x0001001fu),
          fps0, fps1,
          v10_get_i64(m, 0x000e0000u), v10_get_i64(m, 0x000e0001u),
          v10_get_i32(m, 0x000e0002u), v10_get_i64(m, 0x000e0010u));
    v11_log_isp(where, frame, m);
}
static int v10_should_log(uint32_t frame, volatile int *counter,
                          volatile int *mask60) {
    int ln = __sync_fetch_and_add(counter, 1);
    if (frame > 0 && frame <= 300 && (frame % 60) == 0) {
        int bit = 1 << (frame / 60);
        if (*mask60 & bit) return 0;
        *mask60 |= bit;
        return 1;
    }
    return ln < 20;
}
static void v10_maybe_log_req(void *request, void *copy) {
    uint32_t frame = rd32(request, 0);
    uint32_t n = rd32(request, 12);
    void *bufs = rdptr(request, 16);
    if (n == 0 || !bufs) return;
    uint32_t lim = n > 8 ? 8 : n;
    for (uint32_t i = 0; i < lim; i++) {
        void *b = (void *)((uintptr_t)bufs + i * 20);
        void *st = rdptr(b, 0);
        if (st && rd32(st, 12) == 0x21) return; /* BLOB dilewati */
    }
    if (v10_should_log(frame, &g_v10_req_log_n, &g_v10_req_mask60))
        v10_log_meta("req", frame, copy);
}
static void v10_maybe_log_res(uint32_t frame, const void *meta, uint32_t nout) {
    if (nout == 0) return;
    if (v10_should_log(frame, &g_v10_res_log_n, &g_v10_res_mask60))
        v10_log_meta("res", frame, meta);
}

static void honor_process_result(const void *callback_ops, const void *result) {
    if (!result) {
        int ln = __sync_fetch_and_add(&g_v9_meta_log_n, 1);
        if (ln < 5) ALOGI("v9 result id-invalid result=NULL");
    } else {
        uint32_t frame = rd32(result, 0);
        void *meta = rdptr(result, 4);
        uint32_t nout = rd32(result, 8);
        void *bufs = rdptr(result, 12);
        if (nout == 0 || !bufs) {
            int ln = __sync_fetch_and_add(&g_v9_meta_log_n, 1);
            if (ln < 5) ALOGI("v9 result frame=%u nout=%u meta=%d bufs=%p",
                              frame, nout, meta ? 1 : 0, bufs);
        } else {
            v10_maybe_log_res(frame, meta, nout);
            int ln = __sync_fetch_and_add(&g_v9_result_log_n, 1);
            if (ln < 20) {
                uint32_t n = nout > 8 ? 8 : nout;
                for (uint32_t i = 0; i < n; i++) {
                    const void *b = (const void *)((uintptr_t)bufs + i * 20);
                    void *st = rdptr(b, 0);
                    void *slot = rdptr(b, 4);
                    void *handle = slot ? *(void *const *)slot : NULL;
                    int fd0 = -1, fd1 = -1, ints27 = 0, ints28 = 0, valid = 0;
                    if (handle && (((uintptr_t)handle) & 3) == 0) {
                        const int *nh = (const int *)handle;
                        if (nh[0] == 12 && nh[1] == 2 && nh[2] == 37) {
                            valid = 1;
                            fd0 = nh[3]; fd1 = nh[4];
                            ints27 = nh[32]; ints28 = nh[33];
                        }
                    }
                    int copyidx = -1;
                    int lim = g_v6_n; if (lim > V6_STAB_CAP) lim = V6_STAB_CAP;
                    if (handle) for (int j = 0; j < lim; j++)
                        if (__atomic_load_n(&g_v6_table[j].copy,
                                            __ATOMIC_ACQUIRE) == handle) {
                            copyidx = j; break;
                        }
                    ALOGI("v9 result frame=%u nout=%u meta=%d buf%u stream=%p slot=%p handle=%p fd=%d,%d status=%d acq=%d rel=%d copyidx=%d ints=%x,%x",
                          frame, nout, meta ? 1 : 0, i, st, slot, handle,
                          fd0, fd1, (int)rd32(b, 8), (int)rd32(b, 12),
                          (int)rd32(b, 16), copyidx, ints27, ints28);
                    if (!valid)
                        ALOGI("v9 result id-invalid frame=%u buf%u handle=%p",
                              frame, i, handle);
                }
            }
        }
    }
    if (!g_orig_process_result) {
        int ln = __sync_fetch_and_add(&g_v9_orignull_log_n, 1);
        if (ln < 5) ALOGI("v9 result orig-null result=%p", result);
        return;
    }
    g_orig_process_result(callback_ops, result);
}

static int honor_initialize(const void *dev, const void *callback_ops) {
    if (!g_orig_initialize) return -1;
    if (callback_ops) {
        process_result_fn *slot =
            (process_result_fn *)((uintptr_t)callback_ops + 0);
        if (*slot != honor_process_result) {
            g_orig_process_result = *slot;
            *slot = honor_process_result;
            if (__sync_fetch_and_add(&g_v9_wrap_logged, 1) == 0)
                ALOGI("v9 result wrap ready orig=%p",
                      (void *)g_orig_process_result);
        }
    }
    return g_orig_initialize(dev, callback_ops);
}

/* ---- vF (v16c): ambil ownership acquire fence output ----
   Audit AGENT_CAMERA_FD_LEAK_20261219 S5 exact di atas basis v16b:
   HAL tidak men-close acquire fence preview (leak ~1,01 fd/frame
   semua varian v6-v13). Wait (poll 500ms) lalu close, set -1,
   sebelum HAL melihatnya; HAL menerima -1 persis frame siklus
   pertama pool. Timeout = fail-closed passthrough (HAL tetap
   pemilik, fence itu bocor seperti baseline, tercatat).
   Amendemen v16c vs audit: POLLNVAL (fd sudah tidak valid,
   mis. acq sama di 2 buffer) = set -1 TANPA close (nomor bisa
   sudah dipakai ulang fd lain), hitung err. Titik panggil tepat
   sesudah v3_log_request (acq asli terlog) sebelum v6_stabilize,
   menutup early-return settings-null repeating request. */
struct vF_pollfd { int fd; short events; short revents; };
int poll(struct vF_pollfd *, unsigned long, int);
extern int *__errno(void); /* bionic */
static volatile int g_vF_closed, g_vF_timeout, g_vF_err, g_vF_log_n,
    g_vF_dup, g_vF_badfd;
static void vF_close_acquire(void *request) {
    uint32_t frame = rd32(request, 0);
    uint32_t n = rd32(request, 12);
    void *bufs = rdptr(request, 16);
    if (!bufs || n > 8) return;
    int seen[8]; int nseen = 0;
    for (uint32_t i = 0; i < n; i++) {
        void *b = (void *)((uintptr_t)bufs + i * 20);
        int acq = (int)rd32(b, 12);
        if (acq < 0) continue;
        /* hardened fd: acq sama di buffer lain dalam request yang sama
           tidak di-poll/di-close dua kali (nomor bisa sudah dipakai ulang
           sesudah close pertama). Kemunculan pertama tetap pemilik
           keputusan (close/timeout/err); duplikat -> -1 tanpa close. */
        int dup = 0;
        for (int k = 0; k < nseen; k++) if (seen[k] == acq) dup = 1;
        if (dup) {
            *(int *)((uintptr_t)b + 12) = -1;
            int d = __sync_fetch_and_add(&g_vF_dup, 1);
            if (d < 20 || (d % 60) == 59)
                ALOGI("vF fence-dup frame=%u buf%u acq=%d dup=%d",
                      frame, i, acq, d + 1);
            continue;
        }
        seen[nseen++] = acq;
        if (acq < 3 || acq > 1048575) {
            /* bukan fence sah (stdio / di luar batas fd): cabut klaim
               fence tanpa close, jangan sentuh fd 0/1/2. */
            *(int *)((uintptr_t)b + 12) = -1;
            __sync_fetch_and_add(&g_vF_err, 1);
            int d = __sync_fetch_and_add(&g_vF_badfd, 1);
            if (d < 20 || (d % 60) == 59)
                ALOGI("vF fence-badfd frame=%u buf%u acq=%d badfd=%d",
                      frame, i, acq, d + 1);
            continue;
        }
        struct vF_pollfd p = { acq, 0x1 /*POLLIN*/, 0 };
        int r;
        do { r = poll(&p, 1, 500); }
        while (r < 0 && *__errno() == 4 /*EINTR*/);
        if (r > 0 && (p.revents & 0x20 /*POLLNVAL*/)) {
            *(int *)((uintptr_t)b + 12) = -1;
            int e = __sync_fetch_and_add(&g_vF_err, 1);
            if (e < 20 || (e % 60) == 59)
                ALOGI("vF fence-nval frame=%u buf%u acq=%d revents=%x err=%d",
                      frame, i, acq, p.revents, e + 1);
        } else if (r > 0 && (p.revents & 0x1b /*IN|PRI|ERR|HUP*/)) {
            close(acq);                       /* sudah dideklarasi v8 */
            *(int *)((uintptr_t)b + 12) = -1;
            int c = __sync_fetch_and_add(&g_vF_closed, 1);
            if (__sync_fetch_and_add(&g_vF_log_n, 1) < 20 || (c % 60) == 59)
                ALOGI("vF fence frame=%u buf%u acq=%d closed=%d timeout=%d err=%d dup=%d badfd=%d",
                      frame, i, acq, c + 1, g_vF_timeout, g_vF_err,
                      g_vF_dup, g_vF_badfd);
        } else if (r == 0) {
            /* timeout: fail-closed passthrough, HAL tetap pemilik */
            int t = __sync_fetch_and_add(&g_vF_timeout, 1);
            if (t < 20 || (t % 60) == 59)
                ALOGI("vF fence-timeout frame=%u buf%u acq=%d revents=%x timeout=%d",
                      frame, i, acq, p.revents, t + 1);
        } else {
            int e = __sync_fetch_and_add(&g_vF_err, 1);
            if (e < 20 || (e % 60) == 59)
                ALOGI("vF fence-err frame=%u buf%u acq=%d r=%d errno=%d err=%d",
                      frame, i, acq, r, *__errno(), e + 1);
        }
    }
}

static int honor_process_req(const void *dev, void *request) {
    if (!g_orig_process_req) return -1;
    if (!request) return g_orig_process_req(dev, request);
    v3_log_request(request);
    vF_close_acquire(request);
    v6_stabilize(request);
    void **settings_slot = (void **)((uintptr_t)request + 4);
    void *orig_settings = *settings_slot;
    if (!orig_settings) return g_orig_process_req(dev, request);
    if (!g_meta_ready) {
        void *h = dlopen("/vendor/lib/libcamera_metadata.so", RTLD_NOW);
        if (!h) h = dlopen("libcamera_metadata.so", RTLD_NOW);
        if (h) {
            p_copy = (copy_meta_fn)dlsym(h, "allocate_copy_camera_metadata_checked");
            p_find = (find_meta_fn)dlsym(h, "find_camera_metadata_entry");
            p_delete = (delete_meta_fn)dlsym(h, "delete_camera_metadata_entry");
            p_update = (update_meta_fn)dlsym(h, "update_camera_metadata_entry");
            p_add = (add_meta_fn)dlsym(h, "add_camera_metadata_entry");
            p_free = (free_meta_fn)dlsym(h, "free_camera_metadata");
            p_size = (size_meta_fn)dlsym(h, "get_camera_metadata_size");
            if (!p_size) p_size = (size_meta_fn)dlsym(h, "get_camera_metadata_compact_size");
        }
        if (!p_copy) p_copy = (copy_meta_fn)dlsym((void*)0, "allocate_copy_camera_metadata_checked");
        if (!p_find) p_find = (find_meta_fn)dlsym((void*)0, "find_camera_metadata_entry");
        if (!p_delete) p_delete = (delete_meta_fn)dlsym((void*)0, "delete_camera_metadata_entry");
        if (!p_update) p_update = (update_meta_fn)dlsym((void*)0, "update_camera_metadata_entry");
        if (!p_add) p_add = (add_meta_fn)dlsym((void*)0, "add_camera_metadata_entry");
        if (!p_size) p_size = (size_meta_fn)dlsym((void*)0, "get_camera_metadata_size");
        if (!p_size) p_size = (size_meta_fn)dlsym((void*)0, "get_camera_metadata_compact_size");
        if (!p_free) p_free = (free_meta_fn)dlsym((void*)0, "free_camera_metadata");
        g_meta_ready = (p_copy && p_size && p_find && p_delete && p_free && p_update) ? 1 : -1;
        ALOGI("meta api ready=%d copy=%p size=%p find=%p del=%p free=%p err=%s", g_meta_ready, (void*)p_copy,(void*)p_size,(void*)p_find,(void*)p_delete,(void*)p_free, dlerror());
    }
    if (g_meta_ready != 1) return g_orig_process_req(dev, request);
    void *copy = p_copy(orig_settings, p_size(orig_settings) + 512);
    if (!copy) return g_orig_process_req(dev, request);
    v10_maybe_log_req(request, copy);
    meta_entry_t e; for (unsigned i=0;i<sizeof(e);i++) ((char*)&e)[i]=0;
    int changed = v14_force_gain(request, copy, v14_lookup_dev(dev));
    int frc = p_find(copy, HONOR_TAG_CAMERA_SCENE_MODE, &e);
    if (g_req_count < 5) ALOGI("v3 req %d find_rc=%d index=%u tag=%x", g_req_count, frc, e.index, e.tag);
    if (frc == 0 && p_delete(copy, e.index) == 0) changed = 1;
    meta_entry_t fe; for (unsigned i=0;i<sizeof(fe);i++) ((char*)&fe)[i]=0;
    int ferc = p_find(copy, 0x00110000u, &fe);
    if (g_req_count < 5 || !g_face_logged) ALOGI("v3 face find_rc=%d index=%u type=%u count=%u val=%d", ferc, fe.index, fe.type, fe.count, (ferc==0&&fe.data&&fe.count>=1)?((uint8_t*)fe.data)[0]:-1);
    if (ferc == 0 && fe.type == 0 && fe.count == 1 && fe.data && (((uint8_t*)fe.data)[0] == 1 || ((uint8_t*)fe.data)[0] == 2)) {
        uint8_t zero = 0;
        if (p_update(copy, fe.index, &zero, 1, NULL) == 0) { changed = 1; if(!g_face_logged){ ALOGI("v3 face nonzero->0"); g_face_logged=1; } }
        else ALOGE("v3 face_rewrite_failed");
    }
    g_req_count++;
    if (!changed) { p_free(copy); return g_orig_process_req(dev, request); }
    if (!g_scrub_logged) { ALOGI("v3 scrubbed cameraSceneMode from request settings"); g_scrub_logged = 1; }
    *settings_slot = copy;
    int ret = g_orig_process_req(dev, request);
    *settings_slot = orig_settings;
    p_free(copy);
    return ret;
}

static int honor_open(const void *module, const char *id, void **device) {
    if (!g_orig_open) return -1;
    int ret = g_orig_open(module, id, device);
    if (ret == 0 && device && *device) {
        v14_record_open(id, *device);
        void *ops = *(void **)((uintptr_t)(*device) + 64);
        if (ops) {
            initialize_fn *islot = (initialize_fn *)((uintptr_t)ops + 0);
            if (*islot != honor_initialize) {
                if (!g_orig_initialize) g_orig_initialize = *islot;
                *islot = honor_initialize;
                ALOGI("patched initialize orig=%p", (void *)g_orig_initialize);
            }
            process_req_fn *slot = (process_req_fn *)((uintptr_t)ops + 16);
            if (*slot != honor_process_req) {
                g_orig_process_req = *slot;
                *slot = honor_process_req;
                ALOGI("patched process_capture_request orig=%p", (void *)g_orig_process_req);
            }
        }
    }
    return ret;
}


/* ---- v5: read-only logger of gralloc lock/unlock/lock_ycbcr results ----
   One variable vs v4. Wrappers pass arguments/results through untouched.
   gralloc_module_t (32-bit): hw_module_t=128, registerBuffer=128,
   unregisterBuffer=132, lock=136, unlock=140, perform=144, lock_ycbcr=148
   (field order per AOSP hardware/gralloc.h). */
typedef int (*gralloc_lock_fn)(const void *, const void *, int, int, int, int, int, void **);
typedef int (*gralloc_unlock_fn)(const void *, const void *);
typedef int (*gralloc_lock_ycbcr_fn)(const void *, const void *, int, int, int, int, int, void *);
static gralloc_lock_fn g_orig_gralloc_lock;
static gralloc_unlock_fn g_orig_gralloc_unlock;
static gralloc_lock_ycbcr_fn g_orig_gralloc_lock_ycbcr;
static volatile int g_v5_lock_n, g_v5_unlock_n, g_v5_ycbcr_n;

static int v5_handle_valid(const void *handle) {
    if (!handle || (((uintptr_t)handle) & 3)) return 0;
    const int *nh = (const int *)handle;
    return nh[0] == 12 && nh[1] == 2 && nh[2] == 37;
}
/* native_handle: [0]version [1]numFds [2]numInts [3..4]fds, ints[i]=nh[5+i] */
/* ---- v15: remap BLOB saja (audit 7495b565 S5 + konsolidasi
   29b44727 S3). Basis v14 persis, satu variabel perilaku: handle
   BLOB (total 39 word, magic 0x03141592, fmt word12=0x21) yang
   base word36-41-nya asing nonzero dinolkan di copy stabilisasi
   sebelum orig lock, memaksa grallocMap=mmap(size0,fd0) di
   provider. Sekali per copy (tabel 64 + spinlock); copy sama
   dengan base hasil remap = passthrough. Kandidat total-39 yang
   gagal deteksi tapi fmt=0x21/usage=0x20003 hanya dilog
   remap=0 (logger mismatch, nol mutasi). Selain itu passthrough
   persis v14. */
static volatile int g_v15_blob_log_n;
static volatile int g_v15_blob_full_log_n;
static volatile int g_v15_blob_spin;
static struct { const int *copy; int mapped_base; } g_v15_blob_map[64];
static void v15_blob_log_pre(const int *nh) {
    ALOGI("v15 blob lock pre fds=%d ints=%d fd0=%d usage=%x size0=%d size1=%d size2=%d fmt=%x w14=%d w15=%d w16=%d w17=%d w18=%d w19=%d base0=%x base1=%x base2=%x",
          nh[1], nh[2], nh[3], nh[7], nh[8], nh[9], nh[10], nh[12],
          nh[14], nh[15], nh[16], nh[17], nh[18], nh[19],
          nh[36], nh[38], nh[40]);
}
static int v5_lock(const void *module, const void *handle, int usage,
                   int l, int t, int w, int h, void **vaddr) {
    int n = __sync_fetch_and_add(&g_v5_lock_n, 1);
    int log = n < 20;
    int valid = v5_handle_valid(handle);
    int v15_candidate = 0, v15_blob = 0, v15_log = 0, v15_remap = 0;
    int v15_slot = -1, v15_full = 0;
    if (handle && !(((uintptr_t)handle) & 3)) {
        const int *nh = (const int *)handle;
        if (nh[0] == 12 && nh[1] + nh[2] == 39) {
            v15_blob = nh[6] == 0x03141592 && nh[12] == 0x21;
            v15_candidate = v15_blob || nh[12] == 0x21 || nh[7] == 0x20003;
        }
    }
    if (v15_candidate)
        v15_log = __sync_fetch_and_add(&g_v15_blob_log_n, 1) < 8;
    if (v15_blob) {
        int *nh = (int *)handle;
        int i;
        while (__sync_lock_test_and_set(&g_v15_blob_spin, 1)) { }
        for (i = 0; i < 64; i++) {
            if (g_v15_blob_map[i].copy == nh) { v15_slot = i; break; }
            if (!g_v15_blob_map[i].copy && v15_slot < 0) v15_slot = i;
        }
        if (v15_slot < 0) v15_full = 1;
        if (v15_log) v15_blob_log_pre(nh);
        if (nh[36] != 0 &&
            !(v15_slot >= 0 && g_v15_blob_map[v15_slot].copy == nh &&
              g_v15_blob_map[v15_slot].mapped_base == nh[36])) {
            if (v15_full) {
                if (__sync_fetch_and_add(&g_v15_blob_full_log_n, 1) == 0)
                    ALOGI("v15 blob map full passthrough");
            } else {
                nh[36] = 0; nh[37] = 0; nh[38] = 0;
                nh[39] = 0; nh[40] = 0; nh[41] = 0;
                v15_remap = 1;
            }
        }
    } else if (v15_candidate && v15_log) {
        v15_blob_log_pre((const int *)handle);
    }
    if (log) {
        if (valid) {
            const int *nh = (const int *)handle;
            ALOGI("v5 lock#%d usage=%x l=%d t=%d w=%d h=%d handle=%p base0=%x base1=%x",
                  n, usage, l, t, w, h, handle, nh[36], nh[38]);
        } else {
            ALOGI("v5 lock#%d usage=%x l=%d t=%d w=%d h=%d handle=%p id-invalid",
                  n, usage, l, t, w, h, handle);
        }
    }
    int ret = g_orig_gralloc_lock(module, handle, usage, l, t, w, h, vaddr);
    if (v15_blob) {
        const int *nh = (const int *)handle;
        if (ret == 0 && vaddr && *vaddr && v15_slot >= 0) {
            g_v15_blob_map[v15_slot].copy = nh;
            g_v15_blob_map[v15_slot].mapped_base = (int)(uintptr_t)*vaddr;
        }
        if (v15_log)
            ALOGI("v15 blob lock post ret=%d vaddr=%p base0=%x remap=%d",
                  ret, vaddr ? *vaddr : (void *)0, nh[36], v15_remap);
        __sync_lock_release(&g_v15_blob_spin);
    } else if (v15_candidate && v15_log) {
        const int *nh = (const int *)handle;
        ALOGI("v15 blob lock post ret=%d vaddr=%p base0=%x remap=%d",
              ret, vaddr ? *vaddr : (void *)0, nh[36], 0);
    }
    if (log) {
        if (valid) {
            const int *nh = (const int *)handle;
            ALOGI("v5 lock#%d ret=%d vaddr=%p base0=%x base1=%x",
                  n, ret, vaddr ? *vaddr : (void *)0, nh[36], nh[38]);
        } else {
            ALOGI("v5 lock#%d ret=%d vaddr=%p id-invalid",
                  n, ret, vaddr ? *vaddr : (void *)0);
        }
    }
    return ret;
}
static int v5_unlock(const void *module, const void *handle) {
    int n = __sync_fetch_and_add(&g_v5_unlock_n, 1);
    int log = n < 20;
    if (log) {
        if (v5_handle_valid(handle))
            ALOGI("v5 unlock#%d handle=%p usage=%x", n, handle, ((const int *)handle)[7]);
        else
            ALOGI("v5 unlock#%d handle=%p id-invalid", n, handle);
    }
    int ret = g_orig_gralloc_unlock(module, handle);
    if (log) ALOGI("v5 unlock#%d ret=%d", n, ret);
    return ret;
}
static int v5_lock_ycbcr(const void *module, const void *handle, int usage,
                         int l, int t, int w, int h, void *ycbcr) {
    int n = __sync_fetch_and_add(&g_v5_ycbcr_n, 1);
    int log = n < 8;
    if (log) ALOGI("v5 lock_ycbcr#%d usage=%x l=%d t=%d w=%d h=%d handle=%p",
                   n, usage, l, t, w, h, handle);
    int ret = g_orig_gralloc_lock_ycbcr(module, handle, usage, l, t, w, h, ycbcr);
    if (log) {
        if (ret == 0 && ycbcr) {
            /* android_ycbcr 32-bit: y,cb,cr,ystride,cstride,chroma_step */
            void **y = (void **)ycbcr;
            unsigned *st = (unsigned *)((uintptr_t)ycbcr + 12);
            ALOGI("v5 lock_ycbcr#%d ret=%d y=%p cb=%p cr=%p ystride=%u cstride=%u chroma_step=%d",
                  n, ret, y[0], y[1], y[2], st[0], st[1], (int)st[2]);
        } else {
            ALOGI("v5 lock_ycbcr#%d ret=%d ycbcr=%p", n, ret, ycbcr);
        }
    }
    return ret;
}
static void v5_wrap_gralloc(const void *module) {
    gralloc_lock_fn *lock_slot = (gralloc_lock_fn *)((uintptr_t)module + 136);
    gralloc_unlock_fn *unlock_slot = (gralloc_unlock_fn *)((uintptr_t)module + 140);
    gralloc_lock_ycbcr_fn *ycbcr_slot = (gralloc_lock_ycbcr_fn *)((uintptr_t)module + 148);
    if (*lock_slot == v5_lock && *unlock_slot == v5_unlock &&
        *ycbcr_slot == v5_lock_ycbcr) return; /* already wrapped */
    if (!*lock_slot || !*unlock_slot || !*ycbcr_slot) {
        ALOGE("v5 gralloc wrap skipped null lock=%p unlock=%p lock_ycbcr=%p",
              (void *)*lock_slot, (void *)*unlock_slot, (void *)*ycbcr_slot);
        return; /* fail-closed: struct untouched */
    }
    g_orig_gralloc_lock = *lock_slot;
    g_orig_gralloc_unlock = *unlock_slot;
    g_orig_gralloc_lock_ycbcr = *ycbcr_slot;
    *lock_slot = v5_lock;
    *unlock_slot = v5_unlock;
    *ycbcr_slot = v5_lock_ycbcr;
    const char *mid = *(const char *const *)((uintptr_t)module + 8);
    const char *mname = *(const char *const *)((uintptr_t)module + 12);
    ALOGI("v5 gralloc wrap module=%p id=%s name=%s lock=%p unlock=%p lock_ycbcr=%p",
          module, mid ? mid : "(null)", mname ? mname : "(null)",
          (void *)g_orig_gralloc_lock, (void *)g_orig_gralloc_unlock,
          (void *)g_orig_gralloc_lock_ycbcr);
}

/* ---- v7/v8: interposisi csc_* logger passthrough ----
   Basis v6 persis. Cabang dstfmt-fix v7 DIBUANG di v8 (dstfmt terbukti
   sudah 0x11d sejak awal, no-op, jangan jadi confound): nol re-set
   format dst/src dalam kondisi apa pun, semua argumen diteruskan apa
   adanya. Orig null/self = fail-closed return 2, jangan panggil diri
   sendiri. */
typedef int (*csc_set_format_fn)(void *, int, int, int, int, int, int, int, int);
typedef int (*csc_set_buffer_fn)(void *, int *, int);
typedef int (*csc_convert_fn)(void *);
typedef int (*csc_convert_rot_fn)(void *, int, int, int);
static csc_set_format_fn g_orig_csc_set_src_format, g_orig_csc_set_dst_format;
static csc_set_buffer_fn g_orig_csc_set_src_buffer, g_orig_csc_set_dst_buffer;
static csc_convert_fn g_orig_csc_convert;
static csc_convert_rot_fn g_orig_csc_convert_with_rotation;
static volatile int g_v7_csc_ready; /* 0 belum, 2 resolving, 1 ok, -1 fail */
static volatile int g_v7_dstfmt_log_n, g_v7_srcfmt_log_n, g_v7_dstbuf_log_n;
static volatile int g_v7_srcbuf_log_n, g_v7_conv_log_n, g_v7_unknown_log_n;
#define V7_CSC_MAX 16
static struct {
    void *handle;
    int dst_args[8]; int dst_fmt; int dst_fds[3]; int dst_type; int dst_valid;
    int src_fmt; int src_fds[3]; int src_type;
} g_v7_csc[V7_CSC_MAX];

int csc_set_src_format(void *h, int a, int b, int c, int d, int e, int f, int fmt, int g);
int csc_set_dst_format(void *h, int a, int b, int c, int d, int e, int f, int fmt, int g);
int csc_set_src_buffer(void *h, int *fds, int type);
int csc_set_dst_buffer(void *h, int *fds, int type);
int csc_convert(void *h);
int csc_convert_with_rotation(void *h, int rot, int flip_v, int flip_h);

static void *v7_csc_resolve_one(const char *name, void *self) {
    void *fn = dlsym(RTLD_NEXT, name);
    if (!fn || fn == self) {
        void *lh = dlopen("/vendor/lib/libcsc.so", RTLD_NOW);
        if (!lh) lh = dlopen("libcsc.so", RTLD_NOW);
        if (lh) fn = dlsym(lh, name);
    }
    if (!fn || fn == self) return NULL;
    return fn;
}
static int v7_csc_resolve(void) {
    if (g_v7_csc_ready == 1) return 1;
    if (g_v7_csc_ready == -1) return 0;
    if (!__sync_bool_compare_and_swap(&g_v7_csc_ready, 0, 2)) {
        while (g_v7_csc_ready == 2) __sync_synchronize();
        return g_v7_csc_ready == 1;
    }
    g_orig_csc_set_src_format = (csc_set_format_fn)v7_csc_resolve_one("csc_set_src_format", (void *)csc_set_src_format);
    g_orig_csc_set_dst_format = (csc_set_format_fn)v7_csc_resolve_one("csc_set_dst_format", (void *)csc_set_dst_format);
    g_orig_csc_set_src_buffer = (csc_set_buffer_fn)v7_csc_resolve_one("csc_set_src_buffer", (void *)csc_set_src_buffer);
    g_orig_csc_set_dst_buffer = (csc_set_buffer_fn)v7_csc_resolve_one("csc_set_dst_buffer", (void *)csc_set_dst_buffer);
    g_orig_csc_convert = (csc_convert_fn)v7_csc_resolve_one("csc_convert", (void *)csc_convert);
    g_orig_csc_convert_with_rotation = (csc_convert_rot_fn)v7_csc_resolve_one("csc_convert_with_rotation", (void *)csc_convert_with_rotation);
    const char *bad = NULL;
    if (!g_orig_csc_set_src_format) bad = "csc_set_src_format";
    else if (!g_orig_csc_set_dst_format) bad = "csc_set_dst_format";
    else if (!g_orig_csc_set_src_buffer) bad = "csc_set_src_buffer";
    else if (!g_orig_csc_set_dst_buffer) bad = "csc_set_dst_buffer";
    else if (!g_orig_csc_convert) bad = "csc_convert";
    else if (!g_orig_csc_convert_with_rotation) bad = "csc_convert_with_rotation";
    if (bad) {
        ALOGE("v7 csc wrap-fail %s", bad);
        __sync_synchronize();
        g_v7_csc_ready = -1;
        return 0;
    }
    ALOGI("v7 csc wrap ready");
    __sync_synchronize();
    g_v7_csc_ready = 1;
    return 1;
}
static void *v7_csc_slot(void *h, int create) {
    if (!h) return NULL;
    for (int i = 0; i < V7_CSC_MAX; i++)
        if (g_v7_csc[i].handle == h) return &g_v7_csc[i];
    if (!create) return NULL;
    for (int i = 0; i < V7_CSC_MAX; i++) {
        if (__sync_bool_compare_and_swap(&g_v7_csc[i].handle, (void *)NULL, h)) {
            g_v7_csc[i].dst_fmt = 0; g_v7_csc[i].dst_fds[0] = -1;
            g_v7_csc[i].dst_fds[1] = -1; g_v7_csc[i].dst_fds[2] = -1;
            g_v7_csc[i].dst_valid = 0; g_v7_csc[i].src_fmt = 0;
            g_v7_csc[i].src_fds[0] = -1; g_v7_csc[i].src_fds[1] = -1; g_v7_csc[i].src_fds[2] = -1;
            return &g_v7_csc[i];
        }
        if (g_v7_csc[i].handle == h) return &g_v7_csc[i];
    }
    int ln = __sync_fetch_and_add(&g_v7_unknown_log_n, 1);
    if (ln < 20) ALOGI("v7 csc table-full h=%p passthrough", h);
    return NULL;
}
int csc_set_dst_format(void *h, int a, int b, int c, int d, int e, int f, int fmt, int g) {
    if (!v7_csc_resolve()) return 2;
    void *st = v7_csc_slot(h, 1);
    if (st) {
        __typeof__(&g_v7_csc[0]) s = st;
        s->dst_args[0] = a; s->dst_args[1] = b; s->dst_args[2] = c; s->dst_args[3] = d;
        s->dst_args[4] = e; s->dst_args[5] = f; s->dst_args[6] = fmt; s->dst_args[7] = g;
        s->dst_fmt = fmt; s->dst_valid |= 1;
    }
    int ln = __sync_fetch_and_add(&g_v7_dstfmt_log_n, 1);
    if (ln < 20) ALOGI("v7 csc dstfmt h=%p a=%d,%d,%d,%d,%d,%d fmt=%x g=%d", h, a, b, c, d, e, f, fmt, g);
    return g_orig_csc_set_dst_format(h, a, b, c, d, e, f, fmt, g);
}
int csc_set_src_format(void *h, int a, int b, int c, int d, int e, int f, int fmt, int g) {
    if (!v7_csc_resolve()) return 2;
    void *st = v7_csc_slot(h, 1);
    if (st) ((__typeof__(&g_v7_csc[0]))st)->src_fmt = fmt;
    int ln = __sync_fetch_and_add(&g_v7_srcfmt_log_n, 1);
    if (ln < 20) ALOGI("v7 csc srcfmt h=%p a=%d,%d,%d,%d,%d,%d fmt=%x g=%d", h, a, b, c, d, e, f, fmt, g);
    return g_orig_csc_set_src_format(h, a, b, c, d, e, f, fmt, g);
}
int csc_set_dst_buffer(void *h, int *fds, int type) {
    if (!v7_csc_resolve()) return 2;
    int f0 = fds ? fds[0] : -1, f1 = fds ? fds[1] : -1, f2 = fds ? fds[2] : -1;
    void *st = v7_csc_slot(h, 1);
    if (st) {
        __typeof__(&g_v7_csc[0]) s = st;
        s->dst_fds[0] = f0; s->dst_fds[1] = f1; s->dst_fds[2] = f2;
        s->dst_type = type; s->dst_valid |= 2;
    }
    int ln = __sync_fetch_and_add(&g_v7_dstbuf_log_n, 1);
    if (ln < 20) ALOGI("v7 csc dstbuf h=%p fds=%d,%d,%d type=%d", h, f0, f1, f2, type);
    return g_orig_csc_set_dst_buffer(h, fds, type);
}
int csc_set_src_buffer(void *h, int *fds, int type) {
    if (!v7_csc_resolve()) return 2;
    int f0 = fds ? fds[0] : -1, f1 = fds ? fds[1] : -1, f2 = fds ? fds[2] : -1;
    void *st = v7_csc_slot(h, 1);
    if (st) {
        __typeof__(&g_v7_csc[0]) s = st;
        s->src_fds[0] = f0; s->src_fds[1] = f1; s->src_fds[2] = f2; s->src_type = type;
    }
    int ln = __sync_fetch_and_add(&g_v7_srcbuf_log_n, 1);
    if (ln < 20) ALOGI("v7 csc srcbuf h=%p fds=%d,%d,%d type=%d", h, f0, f1, f2, type);
    return g_orig_csc_set_src_buffer(h, fds, type);
}
static void v7_csc_log_convert(void *h, int ret) {
    void *st = v7_csc_slot(h, 0);
    int sf = st ? ((__typeof__(&g_v7_csc[0]))st)->src_fmt : 0;
    int df = st ? ((__typeof__(&g_v7_csc[0]))st)->dst_fmt : 0;
    int ln = __sync_fetch_and_add(&g_v7_conv_log_n, 1);
    if (ln < 20) ALOGI("v7 csc convert h=%p srcfmt=%x dstfmt=%x ret=%d", h, sf, df, ret);
}
int csc_convert(void *h) {
    if (!v7_csc_resolve()) return 2;
    int ret = g_orig_csc_convert(h);
    v7_csc_log_convert(h, ret);
    return ret;
}
int csc_convert_with_rotation(void *h, int rot, int flip_v, int flip_h) {
    if (!v7_csc_resolve()) return 2;
    int ret = g_orig_csc_convert_with_rotation(h, rot, flip_v, flip_h);
    v7_csc_log_convert(h, ret);
    return ret;
}

int hw_get_module(const char *id, const void **module) {
    static hw_get_module_fn real_fn;
    if (!real_fn) {
        void *lh = dlopen("libhardware.so", RTLD_NOW);
        if (lh) real_fn = (hw_get_module_fn)dlsym(lh, "hw_get_module");
        if (!real_fn || real_fn == hw_get_module) real_fn = (hw_get_module_fn)dlsym(RTLD_NEXT, "hw_get_module");
        if (real_fn == hw_get_module) real_fn = 0;
        if (!real_fn) {
            ALOGE("dlsym hw_get_module failed: %s", dlerror());
            return -1;
        }
    }
    int ret = real_fn(id, module);
    if (ret == 0 && id && module && *module && strcmp(id, "gralloc") == 0) {
        v5_wrap_gralloc(*module);
    }
    if (ret == 0 && id && module && *module && strcmp(id, "camera") == 0) {
        /* camera_module_t.get_vendor_tag_ops offset on 32-bit:
           sizeof(hw_module_t)=128, then get_number_of_cameras,
           get_camera_info, set_callbacks => +12 = 140. */
        get_vendor_tag_ops_fn *slot = (get_vendor_tag_ops_fn *)((uintptr_t)(*module) + 140);
        if (*slot != honor_get_vendor_tag_ops) {
            g_orig_get_vendor_tag_ops = *slot;
            *slot = honor_get_vendor_tag_ops;
            ALOGI("patched camera module get_vendor_tag_ops orig=%p", (void *)g_orig_get_vendor_tag_ops);
        }
        void *methods = *(void **)((uintptr_t)(*module) + 20);
        if (methods) {
            open_fn *oslot = (open_fn *)methods;
            if (*oslot != honor_open) {
                g_orig_open = *oslot;
                *oslot = honor_open;
                ALOGI("patched camera module open orig=%p", (void *)g_orig_open);
            }
        }
    }
    return ret;
}

/* ---- v16c: freeBuffer orig resolve + mapper-null guard ----
   Koreksi akar v16 (disassembly impl terpasang, audit FD_FIX):
   orig freeBuffer (3.2-impl 1df61738 @0x28a34, 1.0-impl 3d6f7e2a
   @0x1e1a8, kode identik 200B, GLOBAL DEFAULT -- BUKAN hidden)
   sudah null-check handle sendiri (cmp r1,#0; beq return).
   Crash tombstone_08/09 freeBuffer+80 = ldr r2,[r1] @+0x50:
   r1 = IMapper* dari sp self+0x10/+0xc/+0x8, semua null ->
   fault 0. Jadi guard yang benar = mapper-null, bukan
   handle-null; v16 null-guard=0 terbukti, crash berhenti
   karena handle non-null ditelan (orig tidak pernah dipanggil)
   dengan biaya leak 27-34 handle/sesi.
   RTLD_NEXT/dlopen gagal bukan karena hidden: shim LD_PRELOAD,
   impl HIDL passthrough RTLD_LOCAL/namespace lain, simbolnya
   tidak di global scope sesudah shim. Resolve exact tanpa
   namespace: dladdr(return_address) -> base impl pemanggil +
   offset freeBuffer impl itu (fname diverifikasi).
   Urutan keputusan, tanpa regresi v6/v15:
   1. handle NULL -> return (sama orig).
   2. handle = copy shim di tabel v6 -> telan, JANGAN close/free:
      copy+dup fd wajib hidup untuk dedupe key-reuse lintas sesi;
      orig yang bekerja akan menutup dup + free copy -> tabel
      dangling. Leak terbatas pool (cap 4096, nyata ~14), bukan
      per frame.
   3. mapper absent (self NULL atau self+8/+c/+10 semua 0,
      mask=0) -> orig pasti crash +80: fallback manual
      native_handle_close + delete HANYA untuk handle asing
      tervalidasi exact private_handle (hardened di bawah);
      bentuk tak valid -> telan + log reason, nol close/free.
      Mapper parsial (mask!=0) AMAN untuk orig: disassembly
      kedua impl memilih +0x10, lalu +0xc, lalu +0x8
      (cbz/cmp+ldreq), crash hanya bila ketiganya 0.
   4. selain itu panggil orig hasil resolve per-impl;
      unresolved -> fallback manual yang sama (fd tertutup,
      hanya registrasi mapper yang bocor, bukan fd).
   Hardened (QA ee9d8dab S1/S2): magic+sum39+pad, fd range/
   dup/<3, cache per-impl revalidasi base+prolog+suffix exact,
   publish race v6/vF-dedupe di blok masing-masing. */
typedef void (*v16_free_buffer_fn)(void *, const void *);
/* cache per-impl: 0=camera.device@3.2-impl, 1=@1.0-impl,
   2=fallback pemanggil tak dikenal. Pemanggil impl pertama tidak
   lagi menang permanen untuk impl lain. */
static void *g_v16_orig_cache[3];
static volatile int g_v16_null_n, g_v16_pass_n, g_v16_copy_n,
    g_v16_manual_n, g_v16_invalid_n;
char *strstr(const char *, const char *);
struct v16_dl_info { const char *dli_fname; void *dli_fbase;
                     const char *dli_sname; void *dli_saddr; };
int dladdr(const void *, struct v16_dl_info *);
void v16_free_buffer(void *self, const void *handle)
    __asm__("_ZN7android8hardware6camera6common4V1_06helper14HandleImporter10freeBufferEPK13native_handle");
static int v16_handle_is_copy(const void *handle) {
    int lim = g_v6_n; if (lim > V6_STAB_CAP) lim = V6_STAB_CAP;
    for (int j = 0; j < lim; j++)
        if (__atomic_load_n(&g_v6_table[j].copy, __ATOMIC_ACQUIRE) == handle)
            return 1;
    return 0;
}
/* Validasi exact private_handle_t 42-word untuk jalur manual
   destruktif (close+free). Layout terbukti audit konsolidasi/
   JPEG_BLOB: header 3 word, fd slot word3/4/5 (slot tak terpakai
   =-1), magic 0x03141592 word6, numFds+numInts=39 (preview
   2+37, BLOB 1+38). Di luar bentuk ini = telan (leak), bukan
   close/free tebakan. Reason: 1 align, 2 version, 3 numFds,
   4 sum!=39, 5 magic, 6 pad, 7 fd-range, 8 fd-dup. */
static int v16_manual_validate(const void *handle) {
    if (((uintptr_t)handle) & 3) return 1;
    const int *nh = (const int *)handle;
    if (nh[0] != 12) return 2;
    if (nh[1] < 1 || nh[1] > 3) return 3;
    if (nh[1] + nh[2] != 39) return 4;
    if ((unsigned)nh[6] != 0x03141592u) return 5;
    for (int i = 3 + nh[1]; i <= 5; i++)
        if (nh[i] != -1) return 6;
    for (int i = 0; i < nh[1]; i++) {
        int fd = nh[3 + i];
        if (fd != -1 && (fd < 3 || fd > 1048575)) return 7;
        for (int k = 0; k < i; k++)
            if (fd >= 0 && nh[3 + k] == fd) return 8;
    }
    return 0;
}
static void v16_manual_free(const void *handle, const char *why, int mask) {
    int reason = v16_manual_validate(handle);
    if (reason) {
        int ver = -1, fds = -1, ints = -1; unsigned magic = 0;
        if (!(((uintptr_t)handle) & 3)) {
            const int *nh = (const int *)handle;
            ver = nh[0]; fds = nh[1]; ints = nh[2];
            if (ver == 12 && fds >= 1 && fds <= 3 && fds + ints == 39)
                magic = (unsigned)nh[6];
        }
        int n = __sync_fetch_and_add(&g_v16_invalid_n, 1);
        if (n < 20 || (n % 60) == 59)
            ALOGE("v16c freeBuffer invalid-swallow #%d why=%s mask=%d reason=%d handle=%p ver=%d fds=%d ints=%d magic=%x",
                  n, why, mask, reason, handle, ver, fds, ints, magic);
        return;
    }
    const int *nh = (const int *)handle;
    for (int i = 0; i < nh[1]; i++)
        if (nh[3 + i] >= 3) close(nh[3 + i]);
    int n = __sync_fetch_and_add(&g_v16_manual_n, 1);
    if (n < 20 || (n % 60) == 59)
        ALOGI("v16c freeBuffer manual #%d why=%s mask=%d handle=%p fds=%d ints=%d fd=%d,%d,%d",
              n, why, mask, handle, nh[1], nh[2], nh[3], nh[4], nh[5]);
    free((void *)handle);
}
static int v16_fname_is_impl(const char *fname, const char *base) {
    int len = 0; while (base[len]) len++;
    const char *p = fname;
    while ((p = strstr(p, base)) != 0) {
        /* suffix exact: bukan substring di tengah path/nama lain */
        if (p[len] == 0 && (p == fname || p[-1] == '/')) return 1;
        p++;
    }
    return 0;
}
static int v16_prolog_ok(uintptr_t thumb_addr) {
    return (thumb_addr & 1) &&
        *(const unsigned short *)(thumb_addr - 1) == 0xb5f0 &&
        *(const unsigned short *)(thumb_addr + 1) == 0xb08d;
}
static v16_free_buffer_fn v16_resolve_orig(void *retaddr, int *impl_out) {
    struct v16_dl_info info;
    for (unsigned i = 0; i < sizeof(info); i++) ((char *)&info)[i] = 0;
    if (dladdr(retaddr, &info) && info.dli_fname && info.dli_fbase) {
        int impl = -1; uintptr_t off = 0;
        if (v16_fname_is_impl(info.dli_fname, "camera.device@3.2-impl.so")) {
            impl = 0; off = 0x28a35; /* 1df61738 freeBuffer thumb */
        } else if (v16_fname_is_impl(info.dli_fname,
                                     "camera.device@1.0-impl.so")) {
            impl = 1; off = 0x1e1a9; /* 3d6f7e2a freeBuffer thumb */
        }
        if (impl >= 0) {
            *impl_out = impl;
            uintptr_t cand = (uintptr_t)info.dli_fbase + off;
            /* impl dikenal tapi prolog tak cocok = versi lain:
               JANGAN jatuh ke dlopen salinan lain, manual saja. */
            if (!v16_prolog_ok(cand)) return NULL;
            void *old = __atomic_load_n(&g_v16_orig_cache[impl],
                                         __ATOMIC_ACQUIRE);
            if (old != (void *)cand) {
                /* cache revalidasi base tiap panggilan; base berubah
                   (reload) -> cache lama tidak dipakai. CAS: penulis
                   konkuren idempoten, nilai akhir kandidat sah. */
                if (__sync_bool_compare_and_swap(&g_v16_orig_cache[impl],
                                                 old, (void *)cand))
                    ALOGI("v16c freeBuffer orig dladdr impl=%d fname=%s base=%p off=%x orig=%p",
                          impl, info.dli_fname, info.dli_fbase,
                          (unsigned)off, (void *)cand);
            }
            return (v16_free_buffer_fn)cand;
        }
    }
    /* pemanggil tak dikenal: fallback terisolasi slot 2, tidak
       mencemari cache impl dikenal; kandidat wajib prolog exact. */
    *impl_out = 2;
    void *cached = __atomic_load_n(&g_v16_orig_cache[2], __ATOMIC_ACQUIRE);
    if (cached) return (v16_free_buffer_fn)cached;
    const char *sym = "_ZN7android8hardware6camera6common4V1_06helper14HandleImporter10freeBufferEPK13native_handle";
    void *cand = dlsym(RTLD_NEXT, sym);
    const char *paths[] = {"/vendor/lib/camera.device@3.2-impl.so",
        "/system/vendor/lib/camera.device@3.2-impl.so",
        "/vendor/lib/camera.device@1.0-impl.so",
        "/system/vendor/lib/camera.device@1.0-impl.so",
        "camera.device@3.2-impl.so", "camera.device@1.0-impl.so", 0};
    for (int i = 0; paths[i] && !cand; i++) {
        void *h = dlopen(paths[i], RTLD_NOW);
        if (h) cand = dlsym(h, sym);
    }
    if (!cand || cand == (void *)v16_free_buffer ||
        !v16_prolog_ok((uintptr_t)cand))
        return NULL;
    if (__sync_bool_compare_and_swap(&g_v16_orig_cache[2], NULL, cand))
        ALOGI("v16c freeBuffer orig fallback impl=2 orig=%p", cand);
    return (v16_free_buffer_fn)__atomic_load_n(&g_v16_orig_cache[2],
                                                __ATOMIC_ACQUIRE);
}
void v16_free_buffer(void *self, const void *handle) {
    if (!handle) {
        int n = __sync_fetch_and_add(&g_v16_null_n, 1);
        if (n < 20) ALOGI("v16 freeBuffer null-guard #%d self=%p", n, self);
        return;
    }
    if (v16_handle_is_copy(handle)) {
        int n = __sync_fetch_and_add(&g_v16_copy_n, 1);
        if (n < 20 || (n % 60) == 59)
            ALOGI("v16c freeBuffer copy-swallow #%d handle=%p", n, handle);
        return;
    }
    int mask = 0;
    if (self) {
        if (rdptr(self, 8)) mask |= 1;
        if (rdptr(self, 12)) mask |= 2;
        if (rdptr(self, 16)) mask |= 4;
    }
    if (!mask) {
        v16_manual_free(handle, "mapper-null", mask);
        return;
    }
    int impl = -1;
    v16_free_buffer_fn orig =
        v16_resolve_orig(__builtin_return_address(0), &impl);
    if (orig && orig != v16_free_buffer) {
        int n = __sync_fetch_and_add(&g_v16_pass_n, 1);
        if (n < 5 || (n % 60) == 59)
            ALOGI("v16c freeBuffer passthrough #%d impl=%d mask=%d handle=%p orig=%p",
                  n, impl, mask, handle, (void *)orig);
        orig(self, handle);
    } else {
        v16_manual_free(handle, "orig-unresolved", mask);
    }
}
