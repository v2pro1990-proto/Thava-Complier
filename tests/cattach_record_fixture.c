#include "cattach_record_fixture.h"

Pair make_pair(float x, float y) {
    return (Pair){x, y};
}

float pair_total(Pair value) {
    return value.x + value.y;
}

ByteValue make_byte(unsigned char n) {
    return (ByteValue){n};
}

int read_byte(ByteValue value) {
    return value.value;
}

Wide make_wide(float a, int b, double c, int d, int e) {
    return (Wide){4000000000U, (int)a + b, (int)c + d, -7, true, 200, e};
}

double mix_records(float a, Wide first, int b, double c, int d, Wide second) {
    first.width += 1;
    second.format += 2;
    return (double)a + first.width + b + c + d + second.format;
}
