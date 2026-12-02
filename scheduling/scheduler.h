#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

/*
 * Statik zaman tetiklemeli scheduler (fonksiyon pointer'i yok).
 *
 * Zaman birimi: 1U = 1 tick = 100 us (10 kHz IRQ periyodu).
 *   period ve offset parametreleri tick cinsindendir.
 *   Ornek: period = 5U  -> 500 us (2 kHz)
 *          offset = 1U  -> 100 us kaydirma
 *
 * Task'lar ID ile eklenir; sch_tick() ID'ye gore switch ile
 * ilgili fonksiyonu dogrudan cagirir.
 */

#define SCH_TICK_US      (100U)     /* 1U = 100 us       */
#define SCH_HYPERPERIOD  (10000U)   /* 1 s = 10000 tick  */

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
    SCH_TASK_COUNT
} sch_task_id_t;

typedef enum
{
    SCH_OK = 0,
    SCH_ERR_PARAM,          /* gecersiz ID, period = 0, offset >= period     */
    SCH_ERR_ALREADY_ADDED,  /* ayni ID / special task zaten eklenmis         */
    SCH_ERR_SLOT_BUSY       /* offset baska bir task ile ayni slot'a dusuyor */
} sch_status_t;

/* Scheduler'i sifirlar. Init'te ilk cagrilmalidir. */
void sch_init(void);

/*
 * Special (current) task ekler: her tick'te (100 us) ilk calisan task.
 * Yalnizca bir tane olabilir.
 */
sch_status_t sch_add_special_task(sch_special_id_t id);

/*
 * Normal periyodik task ekler.
 *   period : tick cinsinden periyot (1U = 100 us)
 *   offset : tick cinsinden kaydirma, 0 <= offset < period
 * Hiperperiyot icinde daha once eklenmis bir task ile ayni tick'e
 * dusuyorsa SCH_ERR_SLOT_BUSY doner (her slot'ta en fazla bir normal task).
 */
sch_status_t sch_add_task(sch_task_id_t id, uint32_t period, uint32_t offset);

/* 10 kHz timer IRQ handler'indan cagrilir. */
void sch_tick(void);

#endif /* SCHEDULER_H */
