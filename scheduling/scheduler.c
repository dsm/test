#include "scheduler.h"
#include "tasks.h"
#include "rti.h"
#include "tsync.h"
#include <stdbool.h>

typedef struct
{
    sch_task_id_t id;
    uint16_t      period;   /* tick (1U = 100 us), 10000'i tam boler */
    uint16_t      offset;   /* tick (1U = 100 us), < period          */
} sch_task_t;

static bool             s_special_set;
static sch_special_id_t s_special_id;
static sch_task_t       s_tasks[SCH_TASK_COUNT];
static uint32_t         s_task_count;

static uint32_t s_last_rti;       /* son islenen tick'in RTI zamani      */
static uint16_t s_tick;           /* 0 .. SCH_HYPERPERIOD-1 (1 s'de doner) */
static uint32_t s_overrun_count;
static uint32_t s_resync_count;

static uint32_t gcd(uint32_t a, uint32_t b)
{
    while (b != 0U)
    {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static bool is_task_added(sch_task_id_t id)
{
    uint32_t i;
    for (i = 0U; i < s_task_count; i++)
    {
        if (s_tasks[i].id == id)
        {
            return true;
        }
    }
    return false;
}

/*
 * (P1,O1) ve (P2,O2) task'lari, O1 = O2 (mod gcd(P1,P2)) ise
 * 1 s icinde en az bir kez ayni tick'te calisir.
 */
static bool is_slot_busy(uint32_t period, uint32_t offset)
{
    uint32_t i;
    for (i = 0U; i < s_task_count; i++)
    {
        uint32_t g = gcd(period, s_tasks[i].period);
        if ((offset % g) == ((uint32_t)s_tasks[i].offset % g))
        {
            return true;
        }
    }
    return false;
}

static void run_special_task(sch_special_id_t id)
{
    switch (id)
    {
        case SCH_SPECIAL_IRQ_10KHZ: irq_10khz_task(); break;
        case SCH_SPECIAL_COUNT:
        default:                                      break;
    }
}

static void run_task(sch_task_id_t id)
{
    switch (id)
    {
        case SCH_TASK_DDV_2KHZ:     ddv_2khz_task();     break;
        case SCH_TASK_RAM_1KHZ:     ram_1khz_task();     break;
        case SCH_TASK_CAN_1KHZ:     can_1khz_task();     break;
        case SCH_TASK_CAN_TX_100HZ: can_tx_100hz_task(); break;
        case SCH_TASK_BIT_100HZ_1:  bit_100hz_task_1();  break;
        case SCH_TASK_BIT_100HZ_2:  bit_100hz_task_2();  break;
        case SCH_TASK_BIT_100HZ_3:  bit_100hz_task_3();  break;
        case SCH_TASK_BIT_100HZ_4:  bit_100hz_task_4();  break;
        case SCH_TASK_BIT_100HZ_5:  bit_100hz_task_5();  break;
        case SCH_TASK_LOG_1HZ:      log_1hz_task();      break;
        case SCH_TASK_TSYNC_1KHZ:   tsync_task();        break;
        case SCH_TASK_COUNT:
        default:                                         break;
    }
}

void sch_init(void)
{
    uint32_t i;
    s_special_set   = false;
    s_special_id    = SCH_SPECIAL_IRQ_10KHZ;
    s_task_count    = 0U;
    s_last_rti      = 0U;
    s_tick          = 0U;
    s_overrun_count = 0U;
    s_resync_count  = 0U;
    for (i = 0U; i < (uint32_t)SCH_TASK_COUNT; i++)
    {
        s_tasks[i].id     = SCH_TASK_COUNT;
        s_tasks[i].period = 0U;
        s_tasks[i].offset = 0U;
    }
}

sch_status_t sch_add_special_task(sch_special_id_t id)
{
    if (id >= SCH_SPECIAL_COUNT)
    {
        return SCH_ERR_PARAM;
    }
    if (s_special_set)
    {
        return SCH_ERR_ALREADY_ADDED;
    }
    s_special_id  = id;
    s_special_set = true;
    return SCH_OK;
}

sch_status_t sch_add_task(sch_task_id_t id, uint32_t period, uint32_t offset)
{
    sch_task_t *t;

    if ((id >= SCH_TASK_COUNT) || (period == 0U) ||
        (period > SCH_HYPERPERIOD) || ((SCH_HYPERPERIOD % period) != 0U) ||
        (offset >= period))
    {
        return SCH_ERR_PARAM;
    }
    if (is_task_added(id))
    {
        return SCH_ERR_ALREADY_ADDED;
    }
    if (is_slot_busy(period, offset))
    {
        return SCH_ERR_SLOT_BUSY;
    }

    t         = &s_tasks[s_task_count];
    t->id     = id;
    t->period = (uint16_t)period;
    t->offset = (uint16_t)offset;
    s_task_count++;

    return SCH_OK;
}

void sch_start(void)
{
    s_tick     = 0U;
    s_last_rti = rti_get_counter();
}

void sch_run(void)
{
    int32_t  diff;
    uint32_t elapsed;
    uint32_t i;

    /* Fark isaretli yorumlanir: RTI 32 bit tasmasinda dogru, ve faz
     * duzeltmesi (sch_adjust_phase / sch_jump) siniri ileri attiginda
     * olusan NEGATIF fark "cok gec kaldik" sanilmaz. */
    diff = (int32_t)(rti_get_counter() - s_last_rti);
    if (diff < (int32_t)SCH_RTI_PER_TICK)
    {
        return;                         /* 100 us dolmadi (veya sinir ileride) */
    }
    elapsed = (uint32_t)diff;

    if (elapsed >= (SCH_MAX_LAG_TICKS * SCH_RTI_PER_TICK))
    {
        /* Asiri gecikme (debugger vb.): biriken tick'leri atla */
        s_last_rti += elapsed - (elapsed % SCH_RTI_PER_TICK);
        s_resync_count++;
    }
    else
    {
        if (elapsed >= (2U * SCH_RTI_PER_TICK))
        {
            s_overrun_count++;          /* gec kaldik, sonraki turlarda yetisir */
        }
        s_last_rti += SCH_RTI_PER_TICK; /* kaymasiz: faz korunur */
    }

    /* 1) Special (current) task: her tick */
    if (s_special_set)
    {
        run_special_task(s_special_id);
    }

    /* 2) Bu tick'in normal task'i: (tick % period) == offset.
     *    Cakisma init'te engellendigi icin en fazla bir tane. */
    for (i = 0U; i < s_task_count; i++)
    {
        if ((s_tick % s_tasks[i].period) == s_tasks[i].offset)
        {
            run_task(s_tasks[i].id);
            break;
        }
    }

    /* 3) Tick sayaci: 0..9999, saniyede bir basa sarar */
    s_tick++;
    if (s_tick >= SCH_HYPERPERIOD)
    {
        s_tick = 0U;
    }
}

uint32_t sch_get_tick_start_rti(void)
{
    return s_last_rti;
}

/*
 * Bir sonraki tick sinirini delta_us kadar kaydirir (+: gecikir, -: erken).
 * Cagiran sinirlar (tsync: +-2 us/ms). Task icinden cagrilir.
 */
void sch_adjust_phase(int32_t delta_us)
{
    s_last_rti += (uint32_t)delta_us;   /* isaretsiz tasma ile -delta de dogru */
}

/*
 * Sanal zamani delta_us kadar geri alir (sinirlar delta_us kadar gecikir):
 *   delta = q*100 + r  (1 s'ye gore normalize)  ->  tick -= q, sinir += r
 * Yalnizca STARTUP'ta kullanilir; o ms'de task atlanabilir/tekrarlanabilir.
 */
void sch_jump(int32_t delta_us)
{
    const int32_t frame = (int32_t)(SCH_HYPERPERIOD * SCH_TICK_US);
    int32_t  d = delta_us % frame;
    uint32_t q;
    uint32_t r;

    if (d < 0)
    {
        d += frame;
    }
    q = (uint32_t)d / SCH_TICK_US;        /* 0..9999 */
    r = (uint32_t)d % SCH_TICK_US;        /* 0..99   */

    s_tick = (uint16_t)(((uint32_t)s_tick + SCH_HYPERPERIOD - q) % SCH_HYPERPERIOD);
    s_last_rti += r;
}

uint16_t sch_get_tick(void)
{
    return s_tick;
}

uint32_t sch_get_overrun_count(void)
{
    return s_overrun_count;
}

uint32_t sch_get_resync_count(void)
{
    return s_resync_count;
}
