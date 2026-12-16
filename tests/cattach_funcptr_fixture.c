#ifndef THAVA_FUNCPTR_REFERENCE
#define THAVA_FUNCPTR_BUILD
#endif
#include "cattach_funcptr_fixture.h"

#ifdef THAVA_FUNCPTR_REFERENCE

#include <inttypes.h>
#include <stdio.h>

int main(void) {
    const FnResult before = {10000000000, 2.25, 7};
    const FnResult after = get_record()(before, 3);
    printf("%.10g\n", get_mixed(1)(1, 1.5f, 2.25, 4, 3.5f, 6));
    printf("%" PRId64 "\n%.10g\n%d\n", after.large, after.real, after.tail);
    printf("%" PRIu64 "\n", get_text()("abc", NULL));
    printf("%d\n%d\n", get_address() != NULL, get_fetch_count());
    return 0;
}

#else

#include <string.h>

static int32_t fetch_count;

static double mixed(int32_t a, float b, double c, int32_t d, float e, int32_t f) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f;
}

static FnResult transform(FnResult source, int32_t delta) {
    source.large += delta;
    source.real *= delta;
    source.tail -= delta;
    return source;
}

static uint64_t text_value(const char *text, const void *context) {
    return context ? 0 : UINT64_MAX - (uint64_t)strlen(text);
}

static void generic(void) {}

MixedFn get_mixed(int32_t available) {
    ++fetch_count;
    return available ? mixed : 0;
}

RecordFn get_record(void) { return transform; }
TextFn get_text(void) { return text_value; }
GenericFn get_address(void) { return generic; }
int32_t get_fetch_count(void) { return fetch_count; }

#endif
