#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

/*
 * Statik zaman tetiklemeli scheduler.
 *
 * Zaman birimi: 1U = 1 tick = 100 us (10 kHz IRQ periyodu).
 *   period ve offset parametreleri tick cinsindendir.
 *   Ornek: period = 5U  -> 500 us (2 kHz)
 *          offset = 1U  -> 100 us kaydirma
 */

#define SCH_TICK_US          (100U)     /* 1U = 100 us                    */
#define SCH_MAX_TASKS        (16U)      /* normal task kapasitesi         */
#define SCH_HYPERPERIOD      (10000U)   /* 1 s = 10000 tick               */

typedef void (*SchTaskFunc_t)(void);

typedef enum
{
    SCH_OK = 0,
    SCH_ERR_PARAM,          /* NULL fonksiyon, period = 0, offset >= period */
    SCH_ERR_FULL,           /* tablo dolu                                    */
    SCH_ERR_SPECIAL_SET,    /* special task zaten tanimli                    */
    SCH_ERR_SLOT_BUSY       /* offset baska bir task ile ayni slot'a dusuyor */
} SchStatus_t;

/* Scheduler'i sifirlar. Init'te ilk cagrilmalidir. */
void Sch_Init(void);

/*
 * Special (current) task: her tick'te (her 100 us) ilk calisan task.
 * 10 kHz IRQ task'i buraya eklenir. Yalnizca bir tane olabilir.
 */
SchStatus_t Sch_AddSpecialTask(SchTaskFunc_t func);

/*
 * Normal periyodik task ekler.
 *   period : tick cinsinden periyot (1U = 100 us)
 *   offset : tick cinsinden baslangic kaydirmasi, 0 <= offset < period
 * Eklenen task, daha once eklenmis bir task ile hiperperiyot icinde
 * ayni tick'e dusuyorsa SCH_ERR_SLOT_BUSY doner (her slot'ta en fazla
 * bir normal task calisir -> en dusuk WCET).
 */
SchStatus_t Sch_AddTask(SchTaskFunc_t func, uint32_t period, uint32_t offset);

/* 10 kHz timer IRQ handler'indan cagrilir. */
void Sch_Tick(void);

#endif /* SCHEDULER_H */
