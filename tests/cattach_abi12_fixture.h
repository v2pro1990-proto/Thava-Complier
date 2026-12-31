#pragma once
#include <stdint.h>

#ifdef THAVA_ABI12_BUILD
#define ABI12_API __declspec(dllexport)
#else
#define ABI12_API __declspec(dllimport)
#endif

typedef struct AbiCell {
    int16_t value;
    uint16_t flags;
} AbiCell;

typedef struct AbiGrid {
    uint16_t ids[2][3][2];
    AbiCell cells[2][3];
    uint64_t wide[2][2];
    int marker;
} AbiGrid;

typedef union AbiOverlay {
    uint16_t matrix[2][2];
    uint64_t word;
} AbiOverlay;

typedef AbiCell (*CellCallback)(AbiCell tag, int bump);
typedef AbiGrid (*GridCallback)(int marker, double factor, AbiCell tag, AbiGrid grid, float tail, int extra);
typedef AbiOverlay (*OverlayCallback)(AbiOverlay value);

ABI12_API void abi_fill_grid(AbiGrid *grid);
ABI12_API AbiCell abi_run_cell(CellCallback callback);
ABI12_API AbiGrid abi_run_grid(GridCallback callback, const AbiGrid *grid);
ABI12_API AbiOverlay abi_run_overlay(OverlayCallback callback);

#undef ABI12_API
