#include <stdbool.h>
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
typedef struct ProbeOut {
    int value;
    int marker;
} ProbeOut;

typedef float (*ProbeCallback)(int base, float weight, void *data, double offset,
                               float extra, uint64_t wide);

__declspec(dllexport) ProbeOut *get_probe_pointer(void);
__declspec(dllexport) int fill_probe(ProbeOut *out, int value);
__declspec(dllexport) int check_probe(const ProbeOut *input);
__declspec(dllexport) size_t fill_probe_bytes(uint8_t *out, size_t capacity);
__declspec(dllexport) float call_probe(ProbeCallback callback, void *data);
__declspec(dllexport) void register_probe(ProbeCallback callback, void *data);
__declspec(dllexport) int unregister_probe(ProbeCallback callback);
__declspec(dllexport) float invoke_probe(void);
__declspec(dllexport) double probe_variadic(float fixed, int mode, ...);
__declspec(dllexport) WideRecord read_variadic_wide(int mode, ...);
#pragma pack(push, 1)
typedef struct PackedProbe {
    uint8_t tag;
    uint64_t serial;
    int16_t delta;
} PackedProbe;
#pragma pack(pop)

__declspec(dllexport) extern int32_t probe_counter;
__declspec(dllexport) extern const int16_t probe_readonly;
__declspec(dllexport) extern uint64_t probe_mask;
__declspec(dllexport) extern float probe_fraction;
__declspec(dllexport) extern double probe_ratio;
__declspec(dllexport) extern bool probe_ready;
__declspec(dllexport) extern const char *probe_message;
__declspec(dllexport) void change_probe_counter(int32_t count);
__declspec(dllexport) PackedProbe read_packed_probe(void);
__declspec(dllexport) int check_packed_probe(PackedProbe probe);
__declspec(dllexport) Sample read_sample(void);
__declspec(dllexport) int check_sample(Sample sample);
__declspec(dllexport) Reading flip_reading(Reading reading);
__declspec(dllexport) Flags check_flags(Flags flags);
__declspec(dllexport) Batch read_batch(void);
__declspec(dllexport) int check_batch(float scale, Batch batch, int marker);
__declspec(dllexport) int check_array_parameter(const char text[4]);
