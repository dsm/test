#ifndef RTI_H
#define RTI_H

#include <stdint.h>

/*
 * Serbest calisan RTI sayacini dondurur (donanima ozel, uygulama tanimlar).
 *   - 1 MHz (1 us) sayacak sekilde ayarlanmis olmali.
 *   - 32 bit, 0xFFFFFFFF'ten 0'a tasar; scheduler fark aldigi icin
 *     tasma sorun olmaz (isaretsiz cikarma).
 * Ornek (TMS570/RM4x): return rtiREG1->CNT[0U].FRCx;
 */
uint32_t rti_get_counter(void);

#endif /* RTI_H */
