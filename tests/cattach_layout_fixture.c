#include "cattach_layout_fixture.h"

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
