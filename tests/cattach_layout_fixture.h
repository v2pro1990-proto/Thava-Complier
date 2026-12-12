#include <stddef.h>
#include <stdint.h>

typedef struct Coordinates {
    float x, y;
} Coordinates;

typedef union Reading {
    int integer;
    float real;
} Reading;

typedef struct Flags {
    unsigned on : 1;
    signed mood : 5;
    unsigned count : 12;
} Flags;

typedef struct Sample {
    Coordinates point;
    Reading reading;
    Flags flags;
    float values[3];
} Sample;

typedef struct Batch {
    Coordinates positions[12];
    int marker;
} Batch;

typedef struct WideRecord {
    size_t size;
    uint64_t count;
    uint64_t values[2];
} WideRecord;

typedef union WideValue {
    uint64_t number;
    int64_t signed_number;
} WideValue;

__declspec(dllexport) WideRecord read_wide(void);
__declspec(dllexport) WideRecord roundtrip_wide(WideRecord record);
__declspec(dllexport) WideValue roundtrip_wide_value(WideValue value);
__declspec(dllexport) Sample read_sample(void);
__declspec(dllexport) int check_sample(Sample sample);
__declspec(dllexport) Reading flip_reading(Reading reading);
__declspec(dllexport) Flags check_flags(Flags flags);
__declspec(dllexport) Batch read_batch(void);
__declspec(dllexport) int check_batch(float scale, Batch batch, int marker);
__declspec(dllexport) int check_array_parameter(const char text[4]);
