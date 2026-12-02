/* 4 RM zaman senkronu simulasyonu (yalnizca Linux host testi).
 * Her RM, scheduler + tsync kodunun ayri bir kopyasi (objcopy --prefix-symbols).
 * ucontext esyordamlari; her adimda yerel zamani en kucuk RM ilerletilir.
 * Modellenenler: farkli kristal sapmalari (ppm), farkli acilis anlari, 3 Mbit
 * CCDL (9 byte = 30 us), RTI capture (paket/byte basina), iki yuzlu ariza.
 * Kullanim: ./build_sim.sh && ./sim_tsync <senaryo 1..7>   (TRACE=1 ile durum gecisleri) */
#define _XOPEN_SOURCE 700
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <ucontext.h>

#define N 4
#define READ_COST_NS   400
#define SPECIAL_NS     15000
#define TASK_NS        40000
#define BYTE_NS        3333.333
#define CAP_LAT_NS     100
#define PKT_RING       64
#define LOG_MAX        40000

typedef struct { int64_t t_tx; uint16_t tick; bool synced; } pkt_t;
typedef struct { int peer; int64_t sel_t; uint32_t val; } cap_t;
typedef struct { int64_t t; uint16_t tick; } blog_t;

typedef struct {
    int64_t t, boot, death;
    double ppm; uint32_t rti_off;
    ucontext_t ctx; char *stack;
    pkt_t pk[PKT_RING]; uint32_t npk;
    cap_t cap[2];
    blog_t *log; uint32_t nlog;
    bool dead;
} node_t;

static node_t nd[N];
static ucontext_t main_ctx;
static int cur;
static int64_t extra_ns[N][N];   /* gonderen -> alici ek gecikme (iki yuzlu ariza) */
static double d_err_ns;           /* gercek hat gecikmesi - yapilandirilmis */
static int per_byte_capture;      /* 1: SCI RX byte basina, 0: paket basina */

typedef struct {
    void (*tasks_init)(uint8_t); void (*sch_start)(void); void (*sch_run)(void);
    uint16_t (*get_tick)(void); bool (*is_synced)(void); int (*get_state)(void);
    void (*get_diag)(void *); uint32_t (*overrun)(void);
} fn_t;
static fn_t fn[N];
typedef struct { uint32_t jump, lost, rxmiss, pfault, alone; int32_t lastc; } diag_t;

static uint32_t rti_at(int i, int64_t t) {
    double us = (double)(t - nd[i].boot) * (1.0 + nd[i].ppm * 1e-6) / 1000.0;
    return (uint32_t)((uint64_t)floor(us) + nd[i].rti_off);
}
static void yield(void) { swapcontext(&nd[cur].ctx, &main_ctx); }

static uint32_t h_rti_read(int i) { nd[i].t += READ_COST_NS; yield(); return rti_at(i, nd[i].t); }
static void h_cost(int i, int64_t ns) { nd[i].t += ns; }
static void h_special(int i) {
    node_t *n = &nd[i];
    pkt_t *p = &n->pk[n->npk % PKT_RING];
    p->t_tx = n->t; p->tick = fn[i].get_tick(); p->synced = fn[i].is_synced(); n->npk++;
    if (n->nlog < LOG_MAX) { n->log[n->nlog].t = n->t; n->log[n->nlog].tick = p->tick; n->nlog++; }
    n->t += SPECIAL_NS;
}
static double arrival(int s, int r, const pkt_t *p, int b) {
    return (double)p->t_tx + (double)extra_ns[s][r] + d_err_ns + (b + 1) * BYTE_NS + CAP_LAT_NS;
}
static void h_cap_select(int i, uint8_t c, uint8_t p) { nd[i].cap[c].peer = p; nd[i].cap[c].sel_t = nd[i].t; }
static uint32_t h_cap_read(int i, uint8_t c) {
    cap_t *cp = &nd[i].cap[c]; node_t *s = &nd[cp->peer];
    double best = -1;
    uint32_t k0 = s->npk > PKT_RING ? s->npk - PKT_RING : 0;
    for (uint32_t k = k0; k < s->npk; k++)
        for (int b = per_byte_capture ? 0 : 8; b < 9; b++) {
            double a = arrival(cp->peer, i, &s->pk[k % PKT_RING], b);
            if (a <= (double)nd[i].t && a > (double)cp->sel_t && a > best) best = a;
        }
    if (best >= 0) cp->val = rti_at(i, (int64_t)best);
    return cp->val;
}
static bool h_rx(int i, uint8_t peer, uint16_t *tick, bool *synced) {
    node_t *s = &nd[peer]; double best = -1; const pkt_t *bp = NULL;
    uint32_t k0 = s->npk > PKT_RING ? s->npk - PKT_RING : 0;
    for (uint32_t k = k0; k < s->npk; k++) {
        double a = arrival(peer, i, &s->pk[k % PKT_RING], 8);
        if (a <= (double)nd[i].t && a > best) { best = a; bp = &s->pk[k % PKT_RING]; }
    }
    if (!bp || (double)nd[i].t - best > 150000.0) return false;
    *tick = bp->tick; *synced = bp->synced;
    return true;
}

#define NODE_GLUE(K) \
  void n##K##_tasks_init(uint8_t); void n##K##_sch_start(void); void n##K##_sch_run(void); \
  uint16_t n##K##_sch_get_tick(void); bool n##K##_tsync_is_synced(void); int n##K##_tsync_get_state(void); \
  void n##K##_tsync_get_diag(void *); uint32_t n##K##_sch_get_overrun_count(void); \
  uint32_t n##K##_rti_get_counter(void) { return h_rti_read(K); } \
  void n##K##_irq_10khz_task(void) { h_special(K); } \
  void n##K##_ddv_2khz_task(void) { h_cost(K, TASK_NS); } \
  void n##K##_ram_1khz_task(void) { h_cost(K, TASK_NS); } \
  void n##K##_can_1khz_task(void) { h_cost(K, TASK_NS); } \
  void n##K##_can_tx_100hz_task(void) { h_cost(K, TASK_NS); } \
  void n##K##_bit_100hz_task_1(void) { h_cost(K, TASK_NS); } \
  void n##K##_bit_100hz_task_2(void) { h_cost(K, TASK_NS); } \
  void n##K##_bit_100hz_task_3(void) { h_cost(K, TASK_NS); } \
  void n##K##_bit_100hz_task_4(void) { h_cost(K, TASK_NS); } \
  void n##K##_bit_100hz_task_5(void) { h_cost(K, TASK_NS); } \
  void n##K##_log_1hz_task(void) { h_cost(K, TASK_NS); } \
  void n##K##_tsync_hal_capture_init(void) {} \
  void n##K##_tsync_hal_capture_select(uint8_t c, uint8_t p) { h_cap_select(K, c, p); } \
  uint32_t n##K##_tsync_hal_capture_read(uint8_t c) { return h_cap_read(K, c); } \
  bool n##K##_ccdl_get_last_rx(uint8_t p, uint16_t *t, bool *s) { return h_rx(K, p, t, s); } \
  static void bind##K(void) { fn[K] = (fn_t){ n##K##_tasks_init, n##K##_sch_start, n##K##_sch_run, \
    n##K##_sch_get_tick, n##K##_tsync_is_synced, n##K##_tsync_get_state, n##K##_tsync_get_diag, \
    n##K##_sch_get_overrun_count }; }
NODE_GLUE(0) NODE_GLUE(1) NODE_GLUE(2) NODE_GLUE(3)

static void node_main(int i) { fn[i].tasks_init((uint8_t)i); fn[i].sch_start(); for (;;) fn[i].sch_run(); }


/* Ayni tick'in RM'ler arasi baslama farki (us) */
static double skew_at(int64_t t0, uint16_t tick, bool *ok) {
    double mn = 1e18, mx = -1e18; *ok = true;
    for (int j = 0; j < N; j++) {
        if (nd[j].dead) continue;
        node_t *n = &nd[j]; uint32_t lo = 0, hi = n->nlog;
        while (lo < hi) { uint32_t m = (lo + hi) / 2; if (n->log[m].t < t0) lo = m + 1; else hi = m; }
        double best = 1e18; bool f = false;
        for (int64_t k = (int64_t)lo - 3; k <= (int64_t)lo + 3; k++) {
            if (k < 0 || k >= n->nlog) continue;
            if (n->log[k].tick == tick && fabs((double)(n->log[k].t - t0)) < fabs(best)) { best = (double)(n->log[k].t - t0); f = true; }
        }
        if (!f) { *ok = false; return 0; }
        if (best < mn) mn = best; if (best > mx) mx = best;
    }
    return (mx - mn) / 1000.0;
}

int main(int argc, char **argv) {
    int sc = argc > 1 ? atoi(argv[1]) : 1;
    double T_END = 1.5e9;
    double ppm[N] = { +40, -35, +10, -50 };
    int64_t boot[N] = { 0, 1300000, 2700000, 4100000 };
    int64_t death[N] = { -1, -1, -1, -1 };
    const char *name = "";
    d_err_ns = 0;
    switch (sc) {
    case 1: name = "soguk baslangic, +-50 ppm"; break;
    case 2: name = "hat gecikmesi 0.5 us yanlis kalibre"; d_err_ns = 500; break;
    case 3: name = "RM-D 600 ms'de katiliyor"; boot[3] = 600000000; break;
    case 4: name = "RM-C 700 ms'de oluyor"; death[2] = 700000000; break;
    case 5: name = "RM-D iki yuzlu (alicilara farkli gecikme)";
            extra_ns[3][1] = 40000; extra_ns[3][2] = 15000; extra_ns[3][0] = 0; break;
    case 6: name = "RM-A (seed) iki yuzlu"; extra_ns[0][1] = 30000; extra_ns[0][3] = 12000; break;
    case 7: name = "capture byte basina (SCI RX istegi)"; per_byte_capture = 1; break;
    }
    bind0(); bind1(); bind2(); bind3();
    srand(1234);
    for (int i = 0; i < N; i++) {
        nd[i].t = boot[i]; nd[i].boot = boot[i]; nd[i].death = death[i]; nd[i].ppm = ppm[i];
        nd[i].rti_off = (uint32_t)rand(); nd[i].stack = malloc(1 << 16);
        nd[i].log = malloc(sizeof(blog_t) * LOG_MAX);
        getcontext(&nd[i].ctx); nd[i].ctx.uc_stack.ss_sp = nd[i].stack; nd[i].ctx.uc_stack.ss_size = 1 << 16;
        nd[i].ctx.uc_link = &main_ctx; makecontext(&nd[i].ctx, (void (*)(void))node_main, 1, i);
    }
    for (;;) {
        int bi = -1;
        for (int i = 0; i < N; i++) {
            if (!nd[i].dead && nd[i].death >= 0 && nd[i].t >= nd[i].death) nd[i].dead = true;
            if (nd[i].dead) continue;
            if (bi < 0 || nd[i].t < nd[bi].t) bi = i;
        }
        if (bi < 0 || (double)nd[bi].t > T_END) break;
        cur = bi; swapcontext(&main_ctx, &nd[bi].ctx);
        if (getenv("TRACE")) { static int ps[N] = {-1,-1,-1,-1}; static uint32_t pj[N];
            diag_t d; memset(&d,0,sizeof d); fn[bi].get_diag(&d); int st = fn[bi].get_state();
            if (st != ps[bi] || d.jump != pj[bi]) { printf("  t=%8.3f ms RM-%c %s jump=%u lastc=%d tick=%u\n", nd[bi].t/1e6, 'A'+bi, st?"SYNCED":"STARTUP", d.jump, d.lastc, fn[bi].get_tick()); ps[bi]=st; pj[bi]=d.jump; } }
    }
    /* Degerlendirme: son 500 ms, her 1 ms bir ornek (RM-0'in tick'leri) */
    int ref = 0; while (nd[ref].dead) ref++;
    int64_t from = (int64_t)(T_END - 500e6), to = (int64_t)(T_END - 2e6);
    double mxs = 0, sum = 0; int cnt = 0, miss = 0;
    int64_t tf = -1, tl = -1; uint32_t nper = 0;
    for (uint32_t k = 0; k < nd[ref].nlog; k++) {
        blog_t *b = &nd[ref].log[k];
        if (b->t < from || b->t > to) continue;
        if (tf < 0) tf = b->t; tl = b->t; nper++;
        if (b->tick % 10 != 0) continue;
        bool ok; double s = skew_at(b->t, b->tick, &ok);
        if (!ok) { miss++; continue; }
        if (s > mxs) mxs = s; sum += s; cnt++;
    }
    double per_ns = (double)(tl - tf) / (double)(nper - 1);
    printf("Senaryo %d: %s\n", sc, name);
    for (int i = 0; i < N; i++) {
        diag_t d; memset(&d, 0, sizeof d);
        if (nd[i].boot <= (int64_t)T_END) fn[i].get_diag(&d);
        printf("  RM-%c ppm=%+4.0f %-8s durum=%s atlama=%u kayip=%u es_yok=%u overrun=%u\n", 'A' + i, nd[i].ppm,
               nd[i].dead ? "(oldu)" : "", fn[i].get_state() ? "SYNCED " : "STARTUP", d.jump, d.lost, d.rxmiss,
               fn[i].overrun());
    }
    printf("  son 500 ms: ayni tick'in RM'ler arasi farki  max=%.2f us  ort=%.2f us  (ornek=%d, eslesmeyen=%d)\n",
           mxs, cnt ? sum / cnt : 0, cnt, miss);
    printf("  ortalama tick periyodu = %.4f us  (nominal 100 us -> %+.0f ppm)\n", per_ns / 1000.0,
           (per_ns / 100000.0 - 1.0) * 1e6);
    return 0;
}
