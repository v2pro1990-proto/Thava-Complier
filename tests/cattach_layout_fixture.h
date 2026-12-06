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

__declspec(dllexport) Sample read_sample(void);
__declspec(dllexport) int check_sample(Sample sample);
__declspec(dllexport) Reading flip_reading(Reading reading);
__declspec(dllexport) Flags check_flags(Flags flags);
