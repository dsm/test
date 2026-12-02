#include "tsync.h"
#include "tsync_hal.h"
#include "scheduler.h"
#include "rti.h"

#define TSYNC_FRAME_US      ((int32_t)SCH_HYPERPERIOD * (int32_t)SCH_TICK_US) /* 1 s */
#define TSYNC_HALF_FRAME_US (TSYNC_FRAME_US / 2)
#define TSYNC_WAIT_GUARD    (100000U)  /* busy-wait ust siniri (RTI arizasina karsi) */
#define TSYNC_AGE_MAX       (255U)
#define TSYNC_ROT_COUNT     (3U)

typedef struct
{
    int32_t offset_us;  /* esin sinir zamani - benim sinirim (+: es geride) */
    uint8_t age_ms;     /* olcum yasi (doymali)                             */
    bool    valid;
    bool    synced;     /* esin pakette bildirdigi durum                    */
    uint8_t seen_age_ms;/* son taze paketten beri gecen ms (canlilik, doymali) */
} tsync_peer_t;

/* Kombinasyon donusu: her ms'de dinlenecek eslerin (benim ID'me gore) ofsetleri */
static const uint8_t s_rot_offsets[TSYNC_ROT_COUNT][2] =
{
    { 1U, 2U },
    { 2U, 3U },
    { 3U, 1U }
};

static uint8_t       s_my_id;
static tsync_state_t s_state;
static tsync_peer_t  s_peers[TSYNC_NODE_COUNT];
static uint8_t       s_rot;
static uint8_t       s_cap_peer[2];
static uint32_t      s_cap_last[2];
static uint8_t       s_good_count;
static uint8_t       s_lost_count;
static uint16_t      s_startup_ms;
static tsync_diag_t  s_diag;

/* ------------------------------------------------------------------------ */

static uint32_t sat_inc(uint32_t v)
{
    return (v < 0xFFFFFFFFU) ? (v + 1U) : v;
}

static int32_t abs_i32(int32_t v)
{
    return (v < 0) ? -v : v;
}

static int32_t clamp_i32(int32_t v, int32_t lim)
{
    if (v > lim)
    {
        return lim;
    }
    if (v < -lim)
    {
        return -lim;
    }
    return v;
}

static int32_t wrap_frame(int32_t v)
{
    if (v >= TSYNC_HALF_FRAME_US)
    {
        v -= TSYNC_FRAME_US;
    }
    else if (v < -TSYNC_HALF_FRAME_US)
    {
        v += TSYNC_FRAME_US;
    }
    else
    {
        /* aralikta */
    }
    return v;
}

/* Hata toleransli ortalama: n<=4. 4: uc degerler atilir; 3: ortanca. */
static int32_t fault_tolerant_avg(int32_t *v, uint32_t n)
{
    uint32_t i;
    uint32_t j;

    for (i = 1U; i < n; i++)
    {
        int32_t key = v[i];
        j = i;
        while ((j > 0U) && (v[j - 1U] > key))
        {
            v[j] = v[j - 1U];
            j--;
        }
        v[j] = key;
    }

    switch (n)
    {
        case 4U: return (v[1] + v[2]) / 2;
        case 3U: return v[1];
        case 2U: return (v[0] + v[1]) / 2;
        case 1U: return v[0];
        default: return 0;
    }
}

static bool peer_usable(uint8_t p)
{
    return (p != s_my_id) && s_peers[p].valid && (s_peers[p].age_ms <= TSYNC_MAX_AGE_MS);
}

static void invalidate_peers(void)
{
    uint8_t p;
    for (p = 0U; p < TSYNC_NODE_COUNT; p++)
    {
        s_peers[p].valid  = false;
        s_peers[p].age_ms = (uint8_t)TSYNC_AGE_MAX;
    }
}

static bool peer_alive(uint8_t p)
{
    return (p != s_my_id) && (s_peers[p].seen_age_ms <= TSYNC_ALIVE_MS);
}

static void select_captures(void)
{
    uint8_t cap;
    for (cap = 0U; cap < 2U; cap++)
    {
        s_cap_peer[cap] = (uint8_t)((s_my_id + s_rot_offsets[s_rot][cap]) % TSYNC_NODE_COUNT);
        tsync_hal_capture_select(cap, s_cap_peer[cap]);
    }
}

/* Sinir duzeltmesi: c > 0 -> benim sinirlarim c kadar gecikir. */
static void apply_correction(int32_t c)
{
    uint8_t p;
    if (c == 0)
    {
        s_diag.last_correction_us = 0;
        return;
    }
    sch_adjust_phase(c);
    for (p = 0U; p < TSYNC_NODE_COUNT; p++)
    {
        if (s_peers[p].valid)
        {
            s_peers[p].offset_us -= c;   /* referansim kaydi */
        }
    }
    s_diag.last_correction_us = c;
}

static void measure_peer(uint8_t cap, uint32_t tick_start, uint16_t my_tick)
{
    uint8_t      peer = s_cap_peer[cap];
    tsync_peer_t *pp  = &s_peers[peer];
    uint32_t     cap_rti;
    uint16_t     peer_tick;
    bool         peer_synced;
    int32_t      dtick;
    uint32_t     peer_boundary;
    int32_t      offset;

    cap_rti = tsync_hal_capture_read(cap);

    if (!ccdl_get_last_rx(peer, &peer_tick, &peer_synced) ||
        (peer_tick >= (uint16_t)SCH_HYPERPERIOD))
    {
        s_diag.rx_missing_count = sat_inc(s_diag.rx_missing_count);
        return;
    }
    pp->seen_age_ms = 0U;   /* es canli */

    /* Secimden beri yeni capture olayi yoksa deger bayat: kullanma */
    if (cap_rti == s_cap_last[cap])
    {
        s_diag.rx_missing_count = sat_inc(s_diag.rx_missing_count);
        return;
    }
    s_cap_last[cap] = cap_rti;

    /* Esin tick'inin, benim saatimde baslamasi gereken an */
    dtick = (int32_t)my_tick - (int32_t)peer_tick;
    if (dtick >= ((int32_t)SCH_HYPERPERIOD / 2))
    {
        dtick -= (int32_t)SCH_HYPERPERIOD;
    }
    else if (dtick < -((int32_t)SCH_HYPERPERIOD / 2))
    {
        dtick += (int32_t)SCH_HYPERPERIOD;
    }
    else
    {
        /* aralikta */
    }
    peer_boundary = tick_start - (uint32_t)(dtick * (int32_t)SCH_TICK_US);

    /* gelis - hat gecikmesi - benim sinirim */
    offset = wrap_frame((int32_t)(cap_rti - peer_boundary) - TSYNC_LINK_DELAY_US);

    pp->offset_us = offset;
    pp->age_ms    = 0U;
    pp->valid     = true;
    pp->synced    = peer_synced;

    if (abs_i32(offset) > TSYNC_PEER_FAULT_US)
    {
        s_diag.peer_fault_count = sat_inc(s_diag.peer_fault_count);
    }
}

/* ------------------------------------------------------------------------ */

static void startup_step(void)
{
    int32_t  v[TSYNC_NODE_COUNT];
    uint32_t n = 0U;
    bool     lower_alive = false;
    uint8_t  p;
    int32_t  c;

    if (s_startup_ms < 0xFFFFU)
    {
        s_startup_ms++;
    }

    /* 1) Senkron bir kume varsa ona katil */
    for (p = 0U; p < TSYNC_NODE_COUNT; p++)
    {
        if ((p < s_my_id) && peer_alive(p))
        {
            lower_alive = true;
        }
        if (peer_usable(p))
        {
            if (s_peers[p].synced)
            {
                v[n] = s_peers[p].offset_us;
                n++;
            }
        }
    }

    if (n == 0U)
    {
        /* 2) Soguk baslangic: canli en dusuk ID'li RM seed olur */
        if ((s_startup_ms >= TSYNC_LISTEN_MS) &&
            ((!lower_alive) || (s_startup_ms >= TSYNC_SEED_TIMEOUT_MS)))
        {
            s_state      = TSYNC_STATE_SYNCED;
            s_lost_count = 0U;
        }
        return;
    }

    c = fault_tolerant_avg(v, n);

    if (abs_i32(c) > TSYNC_JUMP_THRESHOLD_US)
    {
        sch_jump(c);
        invalidate_peers();
        s_good_count = 0U;
        s_diag.jump_count = sat_inc(s_diag.jump_count);
        s_diag.last_correction_us = c;
        return;
    }

    apply_correction(c);
    s_good_count++;
    if (s_good_count >= TSYNC_STARTUP_GOOD_COUNT)
    {
        s_state      = TSYNC_STATE_SYNCED;
        s_lost_count = 0U;
    }
}

static void synced_step(void)
{
    int32_t  v[TSYNC_NODE_COUNT];
    uint32_t n = 0U;
    uint8_t  p;
    int32_t  c;

    v[n] = 0;          /* kendi degerim */
    n++;
    for (p = 0U; p < TSYNC_NODE_COUNT; p++)
    {
        if (peer_usable(p) && s_peers[p].synced)
        {
            v[n] = s_peers[p].offset_us;
            n++;
        }
    }

    if (n < 2U)
    {
        s_diag.alone_count = sat_inc(s_diag.alone_count);
        s_diag.last_correction_us = 0;
        return;        /* oylanacak es yok: serbest calis */
    }

    c = fault_tolerant_avg(v, n);

    /* Kayip karari icin en az 2 esin (n >= 3) ayni seyi soylemesi gerekir;
     * tek es ile kim hatali bilinemez: yalnizca sinirli adimla yaklas. */
    if ((abs_i32(c) > TSYNC_LOST_THRESHOLD_US) && (n >= 3U))
    {
        s_lost_count++;
        if (s_lost_count >= TSYNC_LOST_COUNT)
        {
            s_state      = TSYNC_STATE_STARTUP;
            s_startup_ms = 0U;
            s_good_count = 0U;
            s_lost_count = 0U;
            s_diag.lost_count = sat_inc(s_diag.lost_count);
        }
        return;
    }
    s_lost_count = 0U;

    if (abs_i32(c) <= TSYNC_DEADBAND_US)
    {
        c = 0;
    }
    apply_correction(clamp_i32(c, TSYNC_MAX_SLEW_US));
}

/* ------------------------------------------------------------------------ */

void tsync_init(uint8_t my_id)
{
    uint8_t p;

    s_my_id      = (uint8_t)(my_id % TSYNC_NODE_COUNT);
    s_state      = TSYNC_STATE_STARTUP;
    s_rot        = 0U;
    s_good_count = 0U;
    s_lost_count = 0U;
    s_startup_ms = 0U;
    s_diag.jump_count         = 0U;
    s_diag.lost_count         = 0U;
    s_diag.rx_missing_count   = 0U;
    s_diag.peer_fault_count   = 0U;
    s_diag.alone_count        = 0U;
    s_diag.last_correction_us = 0;
    invalidate_peers();
    for (p = 0U; p < TSYNC_NODE_COUNT; p++)
    {
        s_peers[p].seen_age_ms = (uint8_t)TSYNC_AGE_MAX;
        s_peers[p].offset_us   = 0;
        s_peers[p].synced      = false;
    }
    s_cap_last[0] = 0U;
    s_cap_last[1] = 0U;

    tsync_hal_capture_init();
    select_captures();
}

void tsync_task(void)
{
    uint32_t tick_start = sch_get_tick_start_rti();
    uint16_t my_tick    = sch_get_tick();
    uint32_t guard;
    uint8_t  p;
    uint8_t  cap;

    /* 1) Slot icinde okuma anini bekle: slot 8'in paketi gelmis,
     *    slot 9'unki henuz baslamamis olur. */
    for (guard = 0U; guard < TSYNC_WAIT_GUARD; guard++)
    {
        if ((rti_get_counter() - tick_start) >= TSYNC_READ_PHASE_US)
        {
            break;
        }
    }

    /* 2) Olcumleri yaslandir */
    for (p = 0U; p < TSYNC_NODE_COUNT; p++)
    {
        if (s_peers[p].age_ms < TSYNC_AGE_MAX)
        {
            s_peers[p].age_ms++;
        }
        if (s_peers[p].seen_age_ms < TSYNC_AGE_MAX)
        {
            s_peers[p].seen_age_ms++;
        }
    }

    /* 3) Bu ms'nin 2 esini olc */
    for (cap = 0U; cap < 2U; cap++)
    {
        measure_peer(cap, tick_start, my_tick);
    }

    /* 4) Sonraki ms icin kombinasyonu dondur */
    s_rot = (uint8_t)((s_rot + 1U) % TSYNC_ROT_COUNT);
    select_captures();

    /* 5) Karar ve duzeltme */
    if (s_state == TSYNC_STATE_STARTUP)
    {
        startup_step();
    }
    else
    {
        synced_step();
    }
}

bool tsync_is_synced(void)
{
    return (s_state == TSYNC_STATE_SYNCED);
}

tsync_state_t tsync_get_state(void)
{
    return s_state;
}

int32_t tsync_get_peer_offset_us(uint8_t peer)
{
    if ((peer >= TSYNC_NODE_COUNT) || (!s_peers[peer].valid))
    {
        return 0;
    }
    return s_peers[peer].offset_us;
}

void tsync_get_diag(tsync_diag_t *diag)
{
    if (diag != (tsync_diag_t *)0)
    {
        *diag = s_diag;
    }
}
