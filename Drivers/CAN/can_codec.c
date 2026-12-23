#include "can_codec.h"

/* RM0402 §28. APB1=24 MHz, 12 tq/bit (1+9+2), sample at 83.33%, SJW=1. */
bool CAN_BitTiming(uint32_t rate, uint32_t *timing)
{
    if (!timing || (rate != 125000U && rate != 250000U &&
                    rate != 500000U && rate != 1000000U)) return false;
    uint32_t prescaler = 24000000U / (12U * rate);
    *timing = (1U << 20) | (8U << 16) | (prescaler - 1U);
    return true;
}

enum { REMOTE = 1U << 1, EXTENDED = 1U << 2, EXT_SHIFT = 3, STD_SHIFT = 21 };

bool CAN_Pack(const CAN_Frame *frame, CAN_Mailbox *box)
{
    if (!frame || !box || frame->dlc > 8 ||
        frame->id > (frame->extended ? 0x1fffffffU : 0x7ffU)) return false;

    box->identifier = frame->extended ? (frame->id << EXT_SHIFT) | EXTENDED
                                      : frame->id << STD_SHIFT;
    if (frame->remote) box->identifier |= REMOTE;
    box->length = frame->dlc;
    box->low = box->high = 0;
    if (!frame->remote) {
        for (unsigned i = 0; i < frame->dlc; ++i) {
            uint32_t byte = frame->data[i];
            if (i < 4) box->low |= byte << (8 * i);
            else box->high |= byte << (8 * (i - 4));
        }
    }
    return true;
}

bool CAN_Unpack(const CAN_Mailbox *box, CAN_Frame *frame)
{
    if (!box || !frame || (box->length & 15U) > 8) return false;
    frame->extended = (box->identifier & EXTENDED) != 0;
    frame->remote = (box->identifier & REMOTE) != 0;
    frame->id = box->identifier >> (frame->extended ? EXT_SHIFT : STD_SHIFT);
    frame->dlc = box->length & 15U;
    for (unsigned i = 0; i < 8; ++i) {
        uint32_t word = i < 4 ? box->low : box->high;
        frame->data[i] = (i < frame->dlc && !frame->remote)
                         ? (uint8_t)(word >> (8 * (i % 4))) : 0;
    }
    return true;
}
