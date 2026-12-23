#include "can_codec.h"
#include <assert.h>
#include <stdio.h>

static void timing(void)
{
    uint32_t btr;
    for (uint32_t rate = 125000; rate <= 1000000U; rate *= 2U) {
        assert(CAN_BitTiming(rate, &btr));
        unsigned brp = (btr & 1023U) + 1U;
        unsigned ts1 = ((btr >> 16) & 15U) + 1U;
        unsigned ts2 = ((btr >> 20) & 7U) + 1U;
        assert(ts1 == 9 && ts2 == 2 && !(btr >> 24));
        assert(rate * brp * (1 + ts1 + ts2) == 24000000U);
    }
    assert(!CAN_BitTiming(0, &btr) && !CAN_BitTiming(500001, &btr));
}

int main(void)
{
    timing();
    CAN_Frame tx = { .id = 0x123, .dlc = 8,
                     .data = {1, 2, 3, 4, 5, 6, 7, 0xff} };
    CAN_Mailbox box;
    CAN_Frame rx;
    assert(CAN_Pack(&tx, &box));
    assert(box.identifier == 0x24600000 && box.length == 8);
    assert(box.low == 0x04030201 && box.high == 0xff070605U);
    tx.extended = true;
    tx.remote = true;
    tx.id = 0x1fffffffU;
    assert(CAN_Pack(&tx, &box));
    assert(box.identifier == 0xfffffffeU && box.length == 8);
    assert(!box.low && !box.high);

    for (unsigned flags = 0; flags < 4; ++flags) {
        tx.extended = flags & 1;
        tx.remote = flags & 2;
        tx.id = tx.extended ? 0x1fffffffU : 0x7ffU;
        for (tx.dlc = 0; tx.dlc <= 8; ++tx.dlc) {
            assert(CAN_Pack(&tx, &box));
            box.length |= 0xdead5500U; /* timestamp and filter index */
            assert(CAN_Unpack(&box, &rx));
            assert(tx.id == rx.id && tx.dlc == rx.dlc);
            assert(tx.remote == rx.remote && tx.extended == rx.extended);
            for (unsigned i = 0; i < 8; ++i)
                assert(rx.data[i] == (tx.remote || i >= tx.dlc ? 0 : tx.data[i]));
        }
        assert(!CAN_Pack(&tx, &box)); /* DLC 9 */
        tx.dlc = 0;
        ++tx.id;
        assert(!CAN_Pack(&tx, &box));
    }
    box.length = 15;
    assert(!CAN_Unpack(&box, &rx));
    assert(!CAN_Pack(NULL, &box) && !CAN_Unpack(&box, NULL));
    puts("PASS CAN: bit timing, standard/extended IDs, remote/data frames, DLC bounds");
    return 0;
}
