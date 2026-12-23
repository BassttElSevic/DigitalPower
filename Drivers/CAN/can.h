#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Classic CAN only. One owning task, one transmit mailbox, FIFO0 accepts all. */
typedef struct {
    uint32_t id;
    uint8_t dlc, data[8];
    bool extended, remote;
} CAN_Frame;

typedef enum { CAN_LISTEN_ONLY, CAN_SILENT_LOOPBACK, CAN_NORMAL } CAN_Mode;
typedef enum {
    CAN_OK, CAN_INVALID, CAN_TIMEOUT, CAN_DISABLED, CAN_BUS_OFF,
    CAN_BUSY, CAN_EMPTY, CAN_OVERRUN, CAN_ARB_LOST, CAN_TX_ERROR
} CAN_Result;

/* 125000, 250000, 500000, 1000000 bit/s. Reinitialization drops pending frames. */
CAN_Result CAN_Init(uint32_t bitrate, CAN_Mode mode);
/* CAN_OK means queued. No automatic retry. Poll status before the next send. */
CAN_Result CAN_TrySend(const CAN_Frame *frame);
CAN_Result CAN_TxStatus(void); /* latest request: CAN_BUSY until completed */
/* CAN_OVERRUN reports lost frames without consuming the oldest queued frame. */
CAN_Result CAN_TryReceive(CAN_Frame *frame);
