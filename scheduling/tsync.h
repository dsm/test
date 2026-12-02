#ifndef TSYNC_H
#define TSYNC_H

#include <stdint.h>
#include <stdbool.h>

/*
 * 4 RM arasi zaman senkronizasyonu (CCDL paket gelis ani + RTI capture).
 *
 * Olcum
 *   - Her RM, her tick'in basinda (special task'in ILK isi) CCDL paketini
 *     gonderir. Paket gonderenin tick'ini (0..9999) ve senkron bayragini
 *     tasir.
 *   - Paketin son byte'inin gelis ani RTI capture ile donanimda kilitlenir
 *     (kesme/FIQ yok). Capture PAKET BASINA bir kez tetiklenmeli (ornek:
 *     DMA "paket tamamlandi" istegi). Byte basina tetiklenirse, acilista
 *     fazlar rastgeleyken capture ile paket tick'i farkli paketlere ait
 *     olabilir (~100 us olcum hatasi); senkron durumda sorun cikmaz.
 *   - RTI'de 2 capture kaynagi oldugu icin her ms'de 3 esten 2'si
 *     olculur; kombinasyon ms'de bir doner:
 *         ms%3 = 0 : +1, +2    ms%3 = 1 : +2, +3    ms%3 = 2 : +3, +1
 *     Boylece her es 3 ms'nin 2'sinde olculur.
 *   - Olcum slot 8'de (bos slot) TSYNC_READ_PHASE_US aninda yapilir.
 *     Slot 7 BOS kalmalidir: slot 8 paketi tam zamaninda gitsin.
 *
 * Duzeltme (her ms)
 *   - offset_p = esin tick sinirinin benim saatimdeki zamani - benim sinirim
 *     (+ : es geride)
 *   - {0, offset_1, offset_2, offset_3} -> en buyuk ve en kucuk atilir,
 *     ortadaki 2'nin ortalamasi (4 degerde 1 arizali RM'yi tolere eder).
 *   - SYNCED: olu bolge TSYNC_DEADBAND_US, adim +-TSYNC_MAX_SLEW_US / ms.
 *   - STARTUP: senkron eslerin degerine atlama, sonra dogrulama.
 *
 * Birimler: RTI 1 MHz -> tum zamanlar us.
 */

#define TSYNC_NODE_COUNT          (4U)

#define TSYNC_LINK_DELAY_US       (30)    /* 9 byte x 10 bit / 3 Mbit. KALIBRE EDIN */
#define TSYNC_READ_PHASE_US       (50U)   /* slot 8 icinde capture okuma ani     */
#define TSYNC_MAX_AGE_MS          (3U)    /* olcum gecerlilik suresi            */

#define TSYNC_DEADBAND_US         (1)     /* SYNCED: bu kadar fark duzeltilmez   */
#define TSYNC_MAX_SLEW_US         (2)     /* SYNCED: ms basina en fazla duzeltme */
#define TSYNC_LOST_THRESHOLD_US   (50)    /* SYNCED: bunu asan fark ...          */
#define TSYNC_LOST_COUNT          (3U)    /* ... art arda bu kadar ms -> STARTUP */
#define TSYNC_PEER_FAULT_US       (25)    /* teshis: bu farki asan es sayilir    */

#define TSYNC_JUMP_THRESHOLD_US   (20)    /* STARTUP: bundan buyukse atla        */
#define TSYNC_STARTUP_GOOD_COUNT  (3U)    /* STARTUP: art arda kucuk fark -> SYNCED */
#define TSYNC_LISTEN_MS           (20U)   /* STARTUP: once senkron kume ara      */
#define TSYNC_SEED_TIMEOUT_MS     (200U)  /* dusuk ID'li es seed olmazsa ben olurum */
#define TSYNC_ALIVE_MS            (10U)   /* bu sure icinde paket gelen es canli */

typedef enum
{
    TSYNC_STATE_STARTUP = 0,
    TSYNC_STATE_SYNCED
} tsync_state_t;

typedef struct
{
    uint32_t jump_count;         /* STARTUP atlamalari                       */
    uint32_t lost_count;         /* SYNCED -> STARTUP gecisleri              */
    uint32_t rx_missing_count;   /* olcum aninda esten taze paket yok        */
    uint32_t peer_fault_count;   /* |offset| > TSYNC_PEER_FAULT_US           */
    uint32_t alone_count;        /* oylanacak es yok (ms)                    */
    int32_t  last_correction_us; /* son uygulanan duzeltme                   */
} tsync_diag_t;

/* tasks_init icinde, sch_start'tan ONCE cagrilir (RTI sayaclarini sifirlar). */
void tsync_init(uint8_t my_id);

/* 1 kHz task: period 10U, offset 8U (slot 8). Scheduler cagirir. */
void tsync_task(void);

bool          tsync_is_synced(void);      /* CCDL paketine yazilacak bayrak */
tsync_state_t tsync_get_state(void);
int32_t       tsync_get_peer_offset_us(uint8_t peer);
void          tsync_get_diag(tsync_diag_t *diag);

#endif /* TSYNC_H */
