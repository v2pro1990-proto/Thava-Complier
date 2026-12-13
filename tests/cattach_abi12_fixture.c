#ifndef THAVA_ABI12_REFERENCE
#define THAVA_ABI12_BUILD
#endif
#include "cattach_abi12_fixture.h"

#include <stddef.h>

_Static_assert(sizeof(AbiCell) == 4, "register-sized record");
_Static_assert(sizeof(AbiGrid) == 88 && _Alignof(AbiGrid) == 8, "indirect record");
_Static_assert(offsetof(AbiGrid, cells) == 24 && offsetof(AbiGrid, marker) == 80, "array layout");
_Static_assert(sizeof(AbiOverlay) == 8, "register-sized union");

#ifdef THAVA_ABI12_REFERENCE
#include <inttypes.h>
#include <stdio.h>

static AbiCell adjust(AbiCell tag, int bump) {
    tag.value = (int16_t)(tag.value + bump);
    return tag;
}

static AbiGrid update(int marker, double factor, AbiCell tag, AbiGrid grid, float tail, int extra) {
    if (factor == 2.5 && tail == 3.5f) {
        grid.marker = grid.marker + marker + tag.value + (int)tag.flags - 50000 + extra + grid.ids[0][1][1];
    }
    return grid;
}

static AbiOverlay flip(AbiOverlay value) {
    AbiOverlay result;
    result.word = (uint64_t)value.matrix[1][1] + 1;
    return result;
}

int main(void) {
    AbiGrid grid = {0};
    printf("%u\n", (unsigned)grid.ids[1][2][1]);
    abi_fill_grid(&grid);
    printf("%u\n", (unsigned)grid.ids[1][2][1]);
    printf("%d\n", (int)grid.cells[1][2].value);
    printf("%u\n", (unsigned)grid.cells[1][2].flags);
    printf("%" PRIu64 "\n", grid.wide[1][1]);
    const AbiCell small = abi_run_cell(adjust);
    printf("%d\n%u\n", (int)small.value, (unsigned)small.flags);
    const AbiGrid changed = abi_run_grid(update, &grid);
    printf("%d\n%u\n%d\n", changed.marker, (unsigned)changed.ids[1][2][1], grid.marker);
    printf("%" PRIu64 "\n", abi_run_overlay(flip).word);
    return 0;
}

#else

void abi_fill_grid(AbiGrid *grid) {
    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 3; ++col) {
            for (int depth = 0; depth < 2; ++depth)
                grid->ids[row][col][depth] = (uint16_t)(100 * row + 10 * col + depth);
            grid->cells[row][col].value = (int16_t)(-30 + 10 * row + col);
            grid->cells[row][col].flags = (uint16_t)(50000 + 10 * row + col);
        }
        for (int col = 0; col < 2; ++col)
            grid->wide[row][col] = UINT64_MAX - (uint64_t)(1 - row) - (uint64_t)(1 - col);
    }
    grid->marker = 9;
}

AbiCell abi_run_cell(CellCallback callback) {
    const AbiCell tag = {-3, 50000};
    return callback(tag, -4);
}

AbiGrid abi_run_grid(GridCallback callback, const AbiGrid *grid) {
    const AbiCell tag = {-3, 50000};
    return callback(5, 2.5, tag, *grid, 3.5f, 17);
}

AbiOverlay abi_run_overlay(OverlayCallback callback) {
    AbiOverlay value = {0};
    value.matrix[1][1] = 17;
    return callback(value);
}
#endif
