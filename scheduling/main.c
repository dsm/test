#include "scheduler.h"
#include "tasks.h"

/* Donanim init'i (uygulama tanimlar):
 *   - saat ayarlari
 *   - RTI serbest calisan sayaci 1 MHz (1 us) olacak sekilde ayarla ve baslat
 *   - CAN, RAM, ... cevre birimleri
 */
extern void hw_init(void);

int main(void)
{
    hw_init();
    tasks_init();   /* sch_init + sch_add_special_task + sch_add_task'lar */
    sch_start();    /* RTI referansi alinir, tick = 0 */

    while (1)
    {
        sch_run();  /* RTI farki >= 100 ise: special + en fazla 1 task */
    }
}
