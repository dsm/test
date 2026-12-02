#ifndef TASKS_H
#define TASKS_H

#include <stdint.h>

/* Uygulama task'lari (tanimlari uygulama tarafinda) */

/*
 * Special (current) task, her 100 us.
 * ILK IS olarak CCDL paketini gondermeli; pakette:
 *   - sch_get_tick()     : gonderenin tick'i (0..9999, 14 bit)
 *   - tsync_is_synced()  : senkron bayragi (1 bit)
 * Gonderim ani zaman senkronunun referansidir.
 */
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

void tasks_init(uint8_t node_id);   /* node_id: 0..3 (RM kimligi) */

#endif /* TASKS_H */
