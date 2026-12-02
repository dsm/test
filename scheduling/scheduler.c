#include "scheduler.h"
#include "tasks.h"
#include <stdbool.h>

typedef struct
{
    sch_task_id_t id;
    uint32_t      period;   /* tick (1U = 100 us)          */
    uint32_t      offset;   /* tick (1U = 100 us)          */
    uint32_t      counter;  /* bir sonraki calismaya kalan */
} sch_task_t;

static bool             s_special_set;
static sch_special_id_t s_special_id;
static sch_task_t       s_tasks[SCH_TASK_COUNT];
static uint32_t         s_task_count;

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
 * hiperperiyot icinde en az bir kez ayni tick'te calisir.
 */
static bool is_slot_busy(uint32_t period, uint32_t offset)
{
    uint32_t i;
    for (i = 0U; i < s_task_count; i++)
    {
        uint32_t g = gcd(period, s_tasks[i].period);
        if ((offset % g) == (s_tasks[i].offset % g))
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
        case SCH_TASK_COUNT:
        default:                                         break;
    }
}

void sch_init(void)
{
    uint32_t i;
    s_special_set = false;
    s_special_id  = SCH_SPECIAL_IRQ_10KHZ;
    s_task_count  = 0U;
    for (i = 0U; i < (uint32_t)SCH_TASK_COUNT; i++)
    {
        s_tasks[i].id      = SCH_TASK_COUNT;
        s_tasks[i].period  = 0U;
        s_tasks[i].offset  = 0U;
        s_tasks[i].counter = 0U;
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

    if ((id >= SCH_TASK_COUNT) || (period == 0U) || (offset >= period))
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

    t          = &s_tasks[s_task_count];
    t->id      = id;
    t->period  = period;
    t->offset  = offset;
    t->counter = offset;   /* ilk calisma: tick = offset */
    s_task_count++;

    return SCH_OK;
}

void sch_tick(void)
{
    uint32_t      i;
    bool          has_due = false;
    sch_task_id_t due_id  = SCH_TASK_COUNT;

    /* 1) Special (current) task: her 100 us, her zaman ilk */
    if (s_special_set)
    {
        run_special_task(s_special_id);
    }

    /* 2) Sayaclari ilerlet; slot cakismasi init'te engellendigi icin
     *    bu tick'te en fazla bir task due olur. */
    for (i = 0U; i < s_task_count; i++)
    {
        if (s_tasks[i].counter == 0U)
        {
            has_due            = true;
            due_id             = s_tasks[i].id;
            s_tasks[i].counter = s_tasks[i].period - 1U;
        }
        else
        {
            s_tasks[i].counter--;
        }
    }

    /* 3) Bu slot'un normal task'i */
    if (has_due)
    {
        run_task(due_id);
    }
}
