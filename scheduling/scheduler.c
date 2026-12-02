#include "scheduler.h"
#include <stddef.h>

typedef struct
{
    SchTaskFunc_t func;
    uint32_t      period;   /* tick (1U = 100 us)            */
    uint32_t      offset;   /* tick (1U = 100 us)            */
    uint32_t      counter;  /* bir sonraki calismaya kalan   */
} SchTask_t;

static SchTaskFunc_t s_specialTask;
static SchTask_t     s_tasks[SCH_MAX_TASKS];
static uint32_t      s_taskCount;

static uint32_t Gcd(uint32_t a, uint32_t b)
{
    while (b != 0U)
    {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/*
 * (P1,O1) ve (P2,O2) task'lari, O1 = O2 (mod gcd(P1,P2)) ise
 * hiperperiyot icinde en az bir kez ayni tick'te calisir.
 */
static int IsSlotBusy(uint32_t period, uint32_t offset)
{
    uint32_t i;
    for (i = 0U; i < s_taskCount; i++)
    {
        uint32_t g = Gcd(period, s_tasks[i].period);
        if ((offset % g) == (s_tasks[i].offset % g))
        {
            return 1;
        }
    }
    return 0;
}

void Sch_Init(void)
{
    uint32_t i;
    s_specialTask = NULL;
    s_taskCount   = 0U;
    for (i = 0U; i < SCH_MAX_TASKS; i++)
    {
        s_tasks[i].func    = NULL;
        s_tasks[i].period  = 0U;
        s_tasks[i].offset  = 0U;
        s_tasks[i].counter = 0U;
    }
}

SchStatus_t Sch_AddSpecialTask(SchTaskFunc_t func)
{
    if (func == NULL)
    {
        return SCH_ERR_PARAM;
    }
    if (s_specialTask != NULL)
    {
        return SCH_ERR_SPECIAL_SET;
    }
    s_specialTask = func;
    return SCH_OK;
}

SchStatus_t Sch_AddTask(SchTaskFunc_t func, uint32_t period, uint32_t offset)
{
    SchTask_t *t;

    if ((func == NULL) || (period == 0U) || (offset >= period))
    {
        return SCH_ERR_PARAM;
    }
    if (s_taskCount >= SCH_MAX_TASKS)
    {
        return SCH_ERR_FULL;
    }
    if (IsSlotBusy(period, offset) != 0)
    {
        return SCH_ERR_SLOT_BUSY;
    }

    t          = &s_tasks[s_taskCount];
    t->func    = func;
    t->period  = period;
    t->offset  = offset;
    t->counter = offset;   /* ilk calisma: tick = offset */
    s_taskCount++;

    return SCH_OK;
}

void Sch_Tick(void)
{
    uint32_t      i;
    SchTaskFunc_t due = NULL;

    /* 1) Special (current) task: her 100 us, her zaman ilk */
    if (s_specialTask != NULL)
    {
        s_specialTask();
    }

    /* 2) Sayaclari ilerlet; slot cakismasi init'te engellendigi icin
     *    bu tick'te en fazla bir task due olur. */
    for (i = 0U; i < s_taskCount; i++)
    {
        if (s_tasks[i].counter == 0U)
        {
            due                = s_tasks[i].func;
            s_tasks[i].counter = s_tasks[i].period - 1U;
        }
        else
        {
            s_tasks[i].counter--;
        }
    }

    /* 3) Bu slot'un normal task'i */
    if (due != NULL)
    {
        due();
    }
}
