#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

/*
 * Super-loop (while) tabanli statik scheduler. Kesme yok, fonksiyon
 * pointer'i yok.
 *
 *   while (1) { sch_run(); }
 *
 * sch_run() serbest calisan RTI sayacini okur. Son tick'ten bu yana
 * fark SCH_RTI_PER_TICK (100) olunca bir tick isler:
 *     1) special (current) task      -> her tick
 *     2) en fazla 1 normal task      -> (tick % period) == offset olan
 *
 * Zaman birimi: 1U = 1 tick = 100 us.
 * Tick sayaci 0 .. SCH_HYPERPERIOD-1 (0..9999) arasinda doner, saniyede
 * bir basa sarar. Tum sayaclar sinirli (bounded).
 */

#define SCH_TICK_US         (100U)    /* 1U = 100 us                          */
#define SCH_RTI_PER_TICK    (100U)    /* RTI sayaci 1 MHz (1 us) varsayildi   */
#define SCH_HYPERPERIOD     (10000U)  /* 1 s = 10000 tick, tick sayaci siniri */
#define SCH_MAX_LAG_TICKS   (10U)     /* bundan fazla gecikmede yeniden senk. */

/* Special (current) task ID'leri: her tick'te calisir */
typedef enum
{
    SCH_SPECIAL_IRQ_10KHZ = 0,
    SCH_SPECIAL_COUNT
} sch_special_id_t;

/* Normal task ID'leri */
typedef enum
{
    SCH_TASK_DDV_2KHZ = 0,
    SCH_TASK_RAM_1KHZ,
    SCH_TASK_CAN_1KHZ,
    SCH_TASK_CAN_TX_100HZ,
    SCH_TASK_BIT_100HZ_1,
    SCH_TASK_BIT_100HZ_2,
    SCH_TASK_BIT_100HZ_3,
    SCH_TASK_BIT_100HZ_4,
    SCH_TASK_BIT_100HZ_5,
    SCH_TASK_LOG_1HZ,
    SCH_TASK_TSYNC_1KHZ,
    SCH_TASK_COUNT
} sch_task_id_t;

typedef enum
{
    SCH_OK = 0,
    SCH_ERR_PARAM,          /* gecersiz ID, period 10000'i tam bolmuyor,
                               offset >= period                              */
    SCH_ERR_ALREADY_ADDED,  /* ayni ID / special task zaten eklenmis         */
    SCH_ERR_SLOT_BUSY       /* offset baska bir task ile ayni slot'a dusuyor */
} sch_status_t;

/* Scheduler tablolarini sifirlar. Init'te ilk cagrilmalidir. */
void sch_init(void);

/* Special (current) task ekler: her tick'te ilk calisan task. Tek olabilir. */
sch_status_t sch_add_special_task(sch_special_id_t id);

/*
 * Normal periyodik task ekler.
 *   period : tick (1U = 100 us), SCH_HYPERPERIOD'u tam bolmeli
 *            (5U, 10U, 100U, 10000U ...)
 *   offset : tick (1U = 100 us), 0 <= offset < period
 * Ayni tick'e dusen iki task kabul edilmez -> SCH_ERR_SLOT_BUSY.
 */
sch_status_t sch_add_task(sch_task_id_t id, uint32_t period, uint32_t offset);

/* while(1)'e girmeden hemen once cagrilir: RTI referansini alir, tick = 0. */
void sch_start(void);

/* while(1) icinde surekli cagrilir. */
void sch_run(void);

/* Zaman senkronizasyonu (tsync) icin */
uint32_t sch_get_tick_start_rti(void);  /* calisan tick'in RTI sinir zamani     */
void     sch_adjust_phase(int32_t delta_us);  /* sonraki sinirlari kaydirir (+: gecikir) */
void     sch_jump(int32_t delta_us);    /* tick + faz birlikte kaydirilir (STARTUP) */

/* Teshis */
uint16_t sch_get_tick(void);            /* 0..9999                          */
uint32_t sch_get_overrun_count(void);   /* tick'in gec islendigi durum sayisi */
uint32_t sch_get_resync_count(void);    /* asiri gecikmede yeniden senk.    */

#endif /* SCHEDULER_H */
