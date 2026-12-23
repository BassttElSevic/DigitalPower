#include "can_codec.h"
#include "bsp.h"
#include "pins.h"

_Static_assert(BSP_APB1_HZ == 24000000U, "Update CAN_BitTiming for this APB1 clock");
static bool started;
static CAN_Mode current_mode;

static bool wait_mode(uint32_t target)
{
    uint32_t start = BSP_Micros();
    while ((CAN1->MSR & (CAN_MSR_INAK | CAN_MSR_SLAK)) != target)
        if (BSP_Micros() - start >= 10000U) return false;
    return true;
}

CAN_Result CAN_Init(uint32_t bitrate, CAN_Mode mode)
{
    uint32_t timing;
    if ((unsigned)mode > CAN_NORMAL || !CAN_BitTiming(bitrate, &timing)) return CAN_INVALID;
    if (mode != CAN_NORMAL) timing |= CAN_BTR_SILM;
    if (mode == CAN_SILENT_LOOPBACK) timing |= CAN_BTR_LBKM;

    started = false;
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_CAN1EN;
    (void)RCC->APB1ENR;
    RCC->APB1RSTR |= RCC_APB1RSTR_CAN1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_CAN1RST;
    CAN1->MCR = CAN_MCR_INRQ | CAN_MCR_NART | CAN_MCR_RFLM;
    if (!wait_mode(CAN_MSR_INAK)) return CAN_TIMEOUT;
    CAN1->BTR = timing;

    /* One 32-bit mask filter with zero mask. No application IDs assigned. */
    CAN1->FMR |= CAN_FMR_FINIT;
    CAN1->FA1R &= ~CAN_FA1R_FACT0;
    CAN1->FM1R &= ~CAN_FM1R_FBM0;
    CAN1->FS1R |= CAN_FS1R_FSC0;
    CAN1->FFA1R &= ~CAN_FFA1R_FFA0;
    CAN1->sFilterRegister[0].FR1 = 0;
    CAN1->sFilterRegister[0].FR2 = 0;
    CAN1->FA1R |= CAN_FA1R_FACT0;
    CAN1->FMR &= ~CAN_FMR_FINIT;

    BSP_PinAF(GPIOA, 11, 9, false); /* CAN1_RX */
    BSP_PinAF(GPIOA, 12, 9, false); /* CAN1_TX */
    CAN1->MCR &= ~CAN_MCR_INRQ;
    if (!wait_mode(0)) {
        CAN1->MCR |= CAN_MCR_INRQ;
        return CAN_TIMEOUT;
    }
    current_mode = mode;
    started = true;
    return CAN_OK;
}

CAN_Result CAN_TrySend(const CAN_Frame *frame)
{
    CAN_Mailbox box;
    if (!started || current_mode == CAN_LISTEN_ONLY) return CAN_DISABLED;
    if (!CAN_Pack(frame, &box)) return CAN_INVALID;
    if (CAN1->ESR & CAN_ESR_BOFF) return CAN_BUS_OFF;
    if (!(CAN1->TSR & CAN_TSR_TME0)) return CAN_BUSY;

    CAN1->TSR = CAN_TSR_RQCP0;
    CAN_TxMailBox_TypeDef *tx = &CAN1->sTxMailBox[0];
    tx->TDTR = box.length;
    tx->TDLR = box.low;
    tx->TDHR = box.high;
    tx->TIR = box.identifier | CAN_TI0R_TXRQ;
    return CAN_OK;
}

CAN_Result CAN_TxStatus(void)
{
    if (!started || current_mode == CAN_LISTEN_ONLY) return CAN_DISABLED;
    if (CAN1->ESR & CAN_ESR_BOFF) return CAN_BUS_OFF;
    uint32_t status = CAN1->TSR;
    if (!(status & CAN_TSR_TME0)) return CAN_BUSY;
    if (!(status & CAN_TSR_RQCP0)) return CAN_EMPTY;
    if (status & CAN_TSR_TXOK0) return CAN_OK;
    return status & CAN_TSR_ALST0 ? CAN_ARB_LOST : CAN_TX_ERROR;
}

CAN_Result CAN_TryReceive(CAN_Frame *frame)
{
    if (!started) return CAN_DISABLED;
    if (!frame) return CAN_INVALID;
    uint32_t status = CAN1->RF0R;
    if (status & CAN_RF0R_FOVR0) {
        CAN1->RF0R = CAN_RF0R_FOVR0;
        return CAN_OVERRUN;
    }
    if (!(status & CAN_RF0R_FMP0))
        return CAN1->ESR & CAN_ESR_BOFF ? CAN_BUS_OFF : CAN_EMPTY;

    CAN_FIFOMailBox_TypeDef *rx = &CAN1->sFIFOMailBox[0];
    CAN_Mailbox box = { rx->RIR, rx->RDTR, rx->RDLR, rx->RDHR };
    CAN1->RF0R = CAN_RF0R_RFOM0;
    return CAN_Unpack(&box, frame) ? CAN_OK : CAN_INVALID;
}
