#ifndef TSYNC_HAL_H
#define TSYNC_HAL_H

#include <stdint.h>
#include <stdbool.h>

/*
 * tsync modulunun donanim ve CCDL baglantilari.
 * TMS570LC4357 icin RTI/VIM kismi tsync_hal_tms570.c'de hazir;
 * ccdl_get_last_rx() CCDL katmani tarafindan saglanir.
 */

/*
 * RTI capture altyapisini kurar (TRM SPNU563A §17.2.1.2, §17.3.3, §19.9.17):
 *   - sayac blogu 0 <- capture kaynagi 0, sayac blogu 1 <- capture kaynagi 1
 *   - sayac 1, sayac 0 ile ayni prescaler'la ve AYNI ANDA baslatilir
 *     (FRC0 == FRC1), boylece iki capture da ayni zaman tabaninda olur.
 * RTI sayaclarini sifirlar: sch_start()'tan ONCE cagrilmali.
 */
void tsync_hal_capture_init(void);

/* cap (0/1) capture kaynagini, 'peer' RM'den gelen paketin kesme istegine baglar. */
void tsync_hal_capture_select(uint8_t cap, uint8_t peer);

/* cap (0/1) icin kilitlenmis RTI degeri (RTICAFRCx, us). */
uint32_t tsync_hal_capture_read(uint8_t cap);

/*
 * CCDL katmani saglar:
 * 'peer' RM'den son 1 tick icinde tamamlanmis en son paketin gonderen
 * tick'i (0..9999) ve senkron bayragi. Taze paket yoksa false.
 */
bool ccdl_get_last_rx(uint8_t peer, uint16_t *tick, bool *synced);

#endif /* TSYNC_HAL_H */
