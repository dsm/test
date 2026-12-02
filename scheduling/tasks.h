#ifndef TASKS_H
#define TASKS_H

/* Uygulama task'lari (tanimlari uygulama tarafinda) */

/* Special (current) task */
void irq_10khz_task(void);

/* Normal task'lar */
void ddv_2khz_task(void);
void ram_1khz_task(void);
void can_1khz_task(void);
void can_tx_100hz_task(void);
void bit_100hz_task_1(void);
void bit_100hz_task_2(void);
void bit_100hz_task_3(void);
void bit_100hz_task_4(void);
void bit_100hz_task_5(void);
void log_1hz_task(void);

void tasks_init(void);

#endif /* TASKS_H */
