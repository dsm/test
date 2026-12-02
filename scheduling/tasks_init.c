#include "scheduler.h"

/* Task fonksiyonlari (uygulama tarafinda tanimli) */
extern void Irq10kHz_Task(void);
extern void Ddv2kHz_Task(void);
extern void Ram1kHz_Task(void);
extern void Can1kHz_Task(void);
extern void Bit100Hz_Task1(void);
extern void Bit100Hz_Task2(void);
extern void Bit100Hz_Task3(void);
extern void Bit100Hz_Task4(void);
extern void Bit100Hz_Task5(void);
extern void Log1Hz_Task(void);

/*
 * Zamanlama tablosu (1U = 100 us)
 *
 *  Task          Frekans   Period    Offset    Calistigi tick'ler
 *  ------------  --------  --------  --------  -----------------------------
 *  IRQ (special) 10 kHz        1U        -     her tick
 *  DDV            2 kHz        5U        1U    1, 6, 11, 16 ...
 *  RAM            1 kHz       10U        2U    2, 12, 22 ...
 *  CAN            1 kHz       10U        3U    3, 13, 23 ...
 *  BIT1         100 Hz      100U        4U    0.4 ms, 10.4 ms ...
 *  BIT2         100 Hz      100U       24U    2.4 ms, 12.4 ms ...
 *  BIT3         100 Hz      100U       44U    4.4 ms, 14.4 ms ...
 *  BIT4         100 Hz      100U       64U    6.4 ms, 16.4 ms ...
 *  BIT5         100 Hz      100U       84U    8.4 ms, 18.4 ms ...
 *  LOG            1 Hz    10000U        5U    0.5 ms, 1000.5 ms ...
 *
 *  Her ms'deki bos slot'lar: 0, 7, 8, 9 (yedek)
 */
void Tasks_Init(void)
{
    SchStatus_t st = SCH_OK;

    Sch_Init();

    /* Current task: 10 kHz IRQ, her 100 us */
    st |= Sch_AddSpecialTask(Irq10kHz_Task);

    /*                  fonksiyon        period   offset            */
    st |= Sch_AddTask(Ddv2kHz_Task,       5U,     1U);   /* 2 kHz  */
    st |= Sch_AddTask(Ram1kHz_Task,      10U,     2U);   /* 1 kHz  */
    st |= Sch_AddTask(Can1kHz_Task,      10U,     3U);   /* 1 kHz  */
    st |= Sch_AddTask(Bit100Hz_Task1,   100U,     4U);   /* 100 Hz */
    st |= Sch_AddTask(Bit100Hz_Task2,   100U,    24U);   /* 100 Hz */
    st |= Sch_AddTask(Bit100Hz_Task3,   100U,    44U);   /* 100 Hz */
    st |= Sch_AddTask(Bit100Hz_Task4,   100U,    64U);   /* 100 Hz */
    st |= Sch_AddTask(Bit100Hz_Task5,   100U,    84U);   /* 100 Hz */
    st |= Sch_AddTask(Log1Hz_Task,    10000U,     5U);   /* 1 Hz   */

    if (st != SCH_OK)
    {
        /* Init hatasi: parametre / slot cakismasi / tablo dolu */
        for (;;) { }
    }
}

/* 10 kHz timer kesmesi */
void TIM_10kHz_IRQHandler(void)
{
    /* timer flag'ini temizle (MCU'ya ozel) */
    Sch_Tick();
}
