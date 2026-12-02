/*
 * tsync HAL - TMS570LC4357 (RTI capture + VIM capture event).
 * Adresler: TMS570LC43x TRM SPNU563A
 *   RTI  : Table 17-1, taban 0xFFFFFC00
 *   VIM  : Table 19-x, kontrol taban 0xFFFFFE00, CAPEVT ofset 0x78
 *
 * Notlar
 *   - VIM CAPEVT ve RTI register'lari yalnizca ayricalikli (privileged) modda
 *     yazilabilir (WP).
 *   - Capture, secilen kesme ISTEGI ile tetiklenir; kesmenin VIM'de acik
 *     olmasi gerekmez (REQENASET etkilemez, TRM §19.7). ISR yok.
 *   - Kesme istegi seviye tabanliysa, cevre birimindeki bayrak temizlenmeden
 *     yeni olay yeni capture uretmeyebilir: donanimda dogrulayin.
 */
#include "tsync_hal.h"
#include "tsync.h"

#define RTI_BASE        (0xFFFFFC00U)
#define RTI_REG(off)    (*(volatile uint32_t *)(RTI_BASE + (off)))
#define RTIGCTRL        RTI_REG(0x00U)
#define RTICAPCTRL      RTI_REG(0x08U)
#define RTIFRC0         RTI_REG(0x10U)
#define RTIUC0          RTI_REG(0x14U)
#define RTICPUC0        RTI_REG(0x18U)
#define RTICAFRC0       RTI_REG(0x20U)
#define RTICAUC0        RTI_REG(0x24U)
#define RTIFRC1         RTI_REG(0x30U)
#define RTIUC1          RTI_REG(0x34U)
#define RTICPUC1        RTI_REG(0x38U)
#define RTICAFRC1       RTI_REG(0x40U)
#define RTICAUC1        RTI_REG(0x44U)

#define RTIGCTRL_CNT0EN (1U << 0)
#define RTIGCTRL_CNT1EN (1U << 1)
#define RTICAPCTRL_CNT0_SRC0_CNT1_SRC1  (0x2U)   /* CAPCNTR1 = 1, CAPCNTR0 = 0 */

#define VIM_CAPEVT      (*(volatile uint32_t *)(0xFFFFFE00U + 0x78U))
#define VIM_CAPEVT_SRC0_MASK   (0x0000007FU)     /* bit 6..0   */
#define VIM_CAPEVT_SRC1_MASK   (0x007F0000U)     /* bit 22..16 */
#define VIM_CAPEVT_SRC1_SHIFT  (16U)

#define TSYNC_REQ_NONE  (0xFFU)

/*
 * TODO (projeye ozel): Her RM'den gelen CCDL paketinin "paket tamamlandi"
 * kesme ISTEGI numarasi (VIM request no, 0..127). Kart baglantisina gore
 * doldurun; kendi ID'nizin girisi kullanilmaz.
 * Oneri: paket basina tek istek ureten kaynak (ornek: DMA frame/blok
 * tamamlandi). SCI RX istegi byte basina tetikler; o da calisir cunku
 * okuma aninda son byte'in zamani kilitli kalir.
 * Istek numaralari datasheet'teki (SPNS195) VIM tablosundadir.
 */
static const uint8_t s_peer_req[TSYNC_NODE_COUNT] =
{
    TSYNC_REQ_NONE,   /* RM-A */
    TSYNC_REQ_NONE,   /* RM-B */
    TSYNC_REQ_NONE,   /* RM-C */
    TSYNC_REQ_NONE    /* RM-D */
};

void tsync_hal_capture_init(void)
{
    uint32_t gctrl = RTIGCTRL;

    /* Iki sayac blogunu durdur */
    RTIGCTRL = gctrl & ~(RTIGCTRL_CNT0EN | RTIGCTRL_CNT1EN);

    /* Sayac 1 = sayac 0 ile ayni prescaler (FRC 1 MHz) */
    RTICPUC1 = RTICPUC0;
    RTIUC0   = 0U;
    RTIFRC0  = 0U;
    RTIUC1   = 0U;
    RTIFRC1  = 0U;

    /* blok 0 <- capture kaynagi 0, blok 1 <- capture kaynagi 1 */
    RTICAPCTRL = RTICAPCTRL_CNT0_SRC0_CNT1_SRC1;

    /* Ikisini TEK yazmayla birlikte baslat: FRC0 == FRC1 */
    RTIGCTRL = gctrl | RTIGCTRL_CNT0EN | RTIGCTRL_CNT1EN;
}

void tsync_hal_capture_select(uint8_t cap, uint8_t peer)
{
    uint32_t req;
    uint32_t v;

    if (peer >= TSYNC_NODE_COUNT)
    {
        return;
    }
    req = (uint32_t)s_peer_req[peer];
    if (req > 0x7FU)
    {
        return;                      /* tanimsiz: kaynak degistirilmez */
    }

    v = VIM_CAPEVT;
    if (cap == 0U)
    {
        v = (v & ~VIM_CAPEVT_SRC0_MASK) | req;
    }
    else
    {
        v = (v & ~VIM_CAPEVT_SRC1_MASK) | (req << VIM_CAPEVT_SRC1_SHIFT);
    }
    VIM_CAPEVT = v;
}

uint32_t tsync_hal_capture_read(uint8_t cap)
{
    uint32_t frc;

    /* Okuma sirasi: once CAFRC, sonra CAUC (TRM §17.2.1.1/§17.2.1.2) */
    if (cap == 0U)
    {
        frc = RTICAFRC0;
        (void)RTICAUC0;
    }
    else
    {
        frc = RTICAFRC1;
        (void)RTICAUC1;
    }
    return frc;
}
