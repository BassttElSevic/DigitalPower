#pragma once
#include "can.h"

/* bxCAN mailbox representation, independent of volatile peripheral access. */
typedef struct {
    uint32_t identifier, length, low, high;
} CAN_Mailbox;

bool CAN_BitTiming(uint32_t rate, uint32_t *timing);
bool CAN_Pack(const CAN_Frame *frame, CAN_Mailbox *box);
bool CAN_Unpack(const CAN_Mailbox *box, CAN_Frame *frame);
