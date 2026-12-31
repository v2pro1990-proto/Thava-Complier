#pragma once
#include <stdint.h>

#ifdef THAVA_FLEX_BUILD
#define FLEX_API __declspec(dllexport)
#else
#define FLEX_API __declspec(dllimport)
#endif

typedef struct FlexPacket {
    uint64_t stamp;
    uint8_t marker;
    uint8_t payload[];
} FlexPacket;

typedef struct FlexPoint {
    int16_t x;
    uint16_t y;
} FlexPoint;

typedef struct FlexRows {
    uint32_t count;
    FlexPoint points[][2];
} FlexRows;

FLEX_API int flex_packet_layout(void);
FLEX_API void flex_fill_packet(FlexPacket *packet, uint32_t count);
FLEX_API unsigned flex_read_packet(const FlexPacket *packet, uint32_t index);
FLEX_API void flex_fill_rows(FlexRows *rows, uint32_t count);
FLEX_API int flex_read_point(const FlexRows *rows, uint32_t row, uint32_t col);

#undef FLEX_API
