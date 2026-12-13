#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>

static void SDLCALL count_property(void *userdata, SDL_PropertiesID properties, const char *name) {
    (void)properties;
    if (name) ++*(int *)userdata;
}

int main(void) {
    const SDL_Rect a = {2, 3, 7, 9};
    const SDL_Rect b = {5, 7, 9, 8};
    SDL_Rect integer = {0};
    const SDL_FRect fa = {0.5f, 1.25f, 4.0f, 5.5f};
    const SDL_FRect fb = {2.25f, 5.25f, 5.0f, 4.0f};
    SDL_FRect real = {0};
    if (!SDL_GetRectIntersection(&a, &b, &integer) ||
        !SDL_GetRectIntersectionFloat(&fa, &fb, &real))
        return 1;
    printf("version %d\n", SDL_GetVersion());
    printf("rect %d %d %d %d\n", integer.x, integer.y, integer.w, integer.h);
    printf("frect %g %g %g %g\n", real.x, real.y, real.w, real.h);
    const float sine = SDL_sinf(0.5f);
    printf("sinf %d\n", sine > 0.47f && sine < 0.49f);

    const SDL_PropertiesID props = SDL_CreateProperties();
    if (!props || !SDL_SetNumberProperty(props, "first", INT64_C(4294967310)) ||
        !SDL_SetNumberProperty(props, "second", -7))
        return 1;
    int count = 0;
    if (!SDL_EnumerateProperties(props, count_property, &count))
        return 1;
    printf("properties %" PRId64 " %" PRId64 " %d\n",
           SDL_GetNumberProperty(props, "first", -1), SDL_GetNumberProperty(props, "second", -1), count);
    SDL_DestroyProperties(props);
    return 0;
}
