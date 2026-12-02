#include "scheduler.h"
#include "tasks.h"
#include "tsync.h"

/*
 * Zamanlama tablosu (1U = 100 us)
 *
 *  Task          Frekans   Period    Offset    Calistigi tick'ler
 *  ------------  --------  --------  --------  -----------------------------
 *  IRQ (special) 10 kHz        1U        -     her tick (her 100 us)
 *  DDV            2 kHz        5U        1U    1, 6, 11, 16 ...
 *  RAM            1 kHz       10U        2U    2, 12, 22 ...
 *  CAN            1 kHz       10U        3U    3, 13, 23 ...
 *  CAN TX       100 Hz      100U       14U    1.4 ms, 11.4 ms ...
 *  BIT1         100 Hz      100U        4U    0.4 ms, 10.4 ms ...
 *  BIT2         100 Hz      100U       24U    2.4 ms, 12.4 ms ...
 *  BIT3         100 Hz      100U       44U    4.4 ms, 14.4 ms ...
 *  BIT4         100 Hz      100U       64U    6.4 ms, 16.4 ms ...
 *  BIT5         100 Hz      100U       84U    8.4 ms, 18.4 ms ...
 *  LOG            1 Hz    10000U        5U    0.5 ms, 1000.5 ms ...
 *  TSYNC          1 kHz       10U        8U    8, 18, 28 ...  (zaman senkronu)
 *
 *  CAN TX, CAN 1 kHz'ten hemen sonraki slot'ta (tek ms'lerin slot 4'u)
 *  calisir; BIT task'lari cift ms'lerin slot 4'unde. Boylece her ms'de
 *  en fazla bir 100 Hz task'i olur.
 *
 *  Her ms'deki bos slot'lar: 0, 9 (yedek)
 *  Slot 7 BOS KALMALI: slot 8'in CCDL paketi tam sinirda gitsin (tsync olcumu).
 */

static uint32_t s_init_error_count;

static void init_check(sch_status_t status)
{
    if (status != SCH_OK)
    {
        s_init_error_count++;
    }
}

void tasks_init(uint8_t node_id)
{
    s_init_error_count = 0U;

    sch_init();
    tsync_init(node_id);   /* RTI capture kurulumu: sch_start'tan once */

    /* Current task: 10 kHz IRQ, her 100 us */
    init_check(sch_add_special_task(SCH_SPECIAL_IRQ_10KHZ));

    /*                      task ID                 period   offset           */
    init_check(sch_add_task(SCH_TASK_DDV_2KHZ,         5U,     1U));  /* 2 kHz  */
    init_check(sch_add_task(SCH_TASK_RAM_1KHZ,        10U,     2U));  /* 1 kHz  */
    init_check(sch_add_task(SCH_TASK_CAN_1KHZ,        10U,     3U));  /* 1 kHz  */
    init_check(sch_add_task(SCH_TASK_CAN_TX_100HZ,   100U,    14U));  /* 100 Hz */
    init_check(sch_add_task(SCH_TASK_BIT_100HZ_1,    100U,     4U));  /* 100 Hz */
    init_check(sch_add_task(SCH_TASK_BIT_100HZ_2,    100U,    24U));  /* 100 Hz */
    init_check(sch_add_task(SCH_TASK_BIT_100HZ_3,    100U,    44U));  /* 100 Hz */
    init_check(sch_add_task(SCH_TASK_BIT_100HZ_4,    100U,    64U));  /* 100 Hz */
    init_check(sch_add_task(SCH_TASK_BIT_100HZ_5,    100U,    84U));  /* 100 Hz */
    init_check(sch_add_task(SCH_TASK_LOG_1HZ,      10000U,     5U));  /* 1 Hz   */
    init_check(sch_add_task(SCH_TASK_TSYNC_1KHZ,      10U,     8U));  /* 1 kHz  */

    if (s_init_error_count != 0U)
    {
        /* Init hatasi: parametre / tekrar eklenmis task / slot cakismasi */
        for (;;) { }
    }
}
