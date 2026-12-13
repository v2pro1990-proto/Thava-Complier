#ifndef THAVA_FLEX_REFERENCE
#define THAVA_FLEX_BUILD
#endif
#include "cattach_flex_fixture.h"
#include <stddef.h>

_Static_assert(sizeof(FlexPacket) == 16, "fixed header includes padding");
_Static_assert(offsetof(FlexPacket, payload) == 9, "payload starts in header padding");
_Static_assert(_Alignof(FlexPacket) == 8 && sizeof(FlexPoint) == 4, "record alignment and stride");
_Static_assert(offsetof(FlexRows, points) == 4, "row array offset");

#ifdef THAVA_FLEX_REFERENCE
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const uint32_t count = 128;
    const uint32_t row_count = 3;
    FlexPacket *packet = calloc(1, sizeof(*packet) + count * sizeof(packet->payload[0]));
    FlexRows *rows = calloc(1, sizeof(*rows) + row_count * sizeof(rows->points[0]));
    if (!packet || !rows) {
        free(packet);
        free(rows);
        return 1;
    }

    packet->stamp = UINT64_C(0xFEDCBA9876543210);
    packet->marker = 7;
    printf("%d\n", flex_packet_layout());
    printf("%u\n%u\n", (unsigned)packet->payload[count - 1], (unsigned)packet->marker);
    printf("%" PRIu64 "\n", packet->stamp);
    flex_fill_packet(packet, count);
    printf("%u\n%u\n", (unsigned)packet->payload[count - 1], flex_read_packet(packet, count - 1));
    flex_fill_rows(rows, row_count);
    printf("%" PRIu32 "\n", rows->count);
    printf("%d\n%u\n%d\n", (int)rows->points[2][1].x, (unsigned)rows->points[2][1].y,
           flex_read_point(rows, 2, 1));
    free(rows);
    free(packet);
    return 0;
}
#else

int flex_packet_layout(void) {
    return (int)(100 * sizeof(FlexPacket) + offsetof(FlexPacket, payload));
}

void flex_fill_packet(FlexPacket *packet, uint32_t count) {
    packet->marker = 29;
    for (uint32_t i = 0; i < count; ++i)
        packet->payload[i] = (uint8_t)(i ^ 0xA5u);
}

unsigned flex_read_packet(const FlexPacket *packet, uint32_t index) {
    return (unsigned)packet->marker + (unsigned)packet->payload[index];
}

void flex_fill_rows(FlexRows *rows, uint32_t count) {
    rows->count = count + 100;
    for (uint32_t row = 0; row < count; ++row) {
        for (uint32_t col = 0; col < 2; ++col) {
            rows->points[row][col].x = (int16_t)((int)(10 * row + col) - 24);
            rows->points[row][col].y = (uint16_t)(60000 + 10 * row + col);
        }
    }
}

int flex_read_point(const FlexRows *rows, uint32_t row, uint32_t col) {
    return rows->points[row][col].x + rows->points[row][col].y;
}
#endif
