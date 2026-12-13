#include "cattach_layout_fixture.h"
#include <stdarg.h>

WideRecord read_wide(void) {
    return (WideRecord){SIZE_MAX - 1, UINT64_C(1) << 63, {UINT64_MAX, (UINT64_C(1) << 63) + 1}};
}

WideRecord roundtrip_wide(WideRecord record) {
    if (record.size != SIZE_MAX || record.count != (UINT64_C(1) << 63) + 2 ||
        record.values[0] != UINT64_MAX || record.values[1] != (UINT64_C(1) << 63) + 1)
        return (WideRecord){0};
    return record;
}

WideValue roundtrip_wide_value(WideValue value) {
    return value;
}

ProbeOut *get_probe_pointer(void) {
    static ProbeOut probe = {12, 20};
    return &probe;
}

int fill_probe(ProbeOut *out, int value) {
    if (!out) return -1;
    *out = (ProbeOut){value, 81};
    return 1;
}

int check_probe(const ProbeOut *input) {
    return input ? input->value + input->marker : -2;
}

size_t fill_probe_bytes(uint8_t *out, size_t capacity) {
    if (!out || capacity < 4) return 0;
    out[0] = 32;
    out[1] = 255;
    out[2] = 0;
    out[3] = 64;
    return 4;
}

float call_probe(ProbeCallback callback, void *data) {
    return callback ? callback(-7, 1.5f, data, 2.25, 3.5f, UINT64_MAX) : -999.0f;
}

static ProbeCallback registered_probe = NULL;
static void *registered_data = NULL;

void register_probe(ProbeCallback callback, void *data) {
    registered_probe = callback;
    registered_data = data;
}

int unregister_probe(ProbeCallback callback) {
    if (!callback || callback != registered_probe) return 0;
    register_probe(NULL, NULL);
    return 1;
}

float invoke_probe(void) {
    return call_probe(registered_probe, registered_data);
}

double probe_variadic(float fixed, int mode, ...) {
    if (mode == 0) return fixed;
    va_list args;
    va_start(args, mode);
    double from_register = va_arg(args, double);
    int small_integer = va_arg(args, int);
    double from_stack = va_arg(args, double);
    const char *text = va_arg(args, const char *);
    uint64_t wide = va_arg(args, uint64_t);
    void *null_ptr = va_arg(args, void *);
    int bool_arg = va_arg(args, int);
    va_end(args);
    if (fixed != 1.5f || from_register != 2.25 || small_integer != -7 || from_stack != 3.5 ||
        !text || text[0] != 'T' || wide != UINT64_MAX || null_ptr || bool_arg != 1)
        return -999.0;
    return fixed + from_register + from_stack;
}

WideRecord read_variadic_wide(int mode, ...) {
    va_list args;
    va_start(args, mode);
    double first = va_arg(args, double);
    uint64_t count = va_arg(args, uint64_t);
    double last = va_arg(args, double);
    va_end(args);
    if (mode != 1 || first != 2.25 || last != 3.5) return (WideRecord){0};
    WideRecord result = read_wide();
    result.count = count;
    return result;
}

int32_t probe_counter;
const int16_t probe_readonly = -703;
uint64_t probe_mask = UINT64_MAX;
float probe_fraction = 1.25f;
double probe_ratio = -2.5;
bool probe_ready = true;
const char *probe_message = "Thava";

void change_probe_counter(int32_t count) {
    probe_counter = count;
}

PackedProbe read_packed_probe(void) {
    return (PackedProbe){7, UINT64_MAX, -1025};
}

int check_packed_probe(PackedProbe probe) {
    return probe.tag == 7 && probe.serial == UINT64_MAX && probe.delta == -4;
}

Sample read_sample(void) {
    return (Sample){{1.5f, -2.75f}, {.integer = 42}, {1, -7, 2049}, {3.25f, -4.5f, 6.0f}};
}

int check_sample(Sample sample) {
    return sample.point.x == 7.0f && sample.point.y == -8.5f &&
           sample.reading.real == 2.0f && sample.flags.on == 1 &&
           sample.flags.mood == -11 && sample.flags.count == 3021 &&
           sample.values[0] == 3.25f && sample.values[2] == 6.0f;
}

Reading flip_reading(Reading reading) {
    return (Reading){.integer = -reading.integer};
}

Flags check_flags(Flags flags) {
    flags.count += 1;
    return flags;
}

Batch read_batch(void) {
    Batch batch = {0};
    batch.positions[1] = (Coordinates){2.25f, -7.5f};
    batch.positions[11] = (Coordinates){11.5f, 25.75f};
    batch.marker = 731;
    return batch;
}

int check_batch(float scale, Batch batch, int marker) {
    if (scale != 0.5f || batch.marker != marker ||
        batch.positions[1].x != 2.25f || batch.positions[11].y != 25.75f)
        return 0;
    volatile float *element = &batch.positions[1].x;
    *element = -100.0f;
    return 1;
}

int check_array_parameter(const char text[4]) {
    return text[0] == 'T' && text[1] == 'H' && text[2] == 'V' && text[3] == '\0';
}
