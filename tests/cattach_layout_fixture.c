#include "cattach_layout_fixture.h"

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
