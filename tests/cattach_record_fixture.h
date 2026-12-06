#include <stdbool.h>

typedef struct Pair {
    float x, y;
} Pair;

typedef struct ByteValue {
    unsigned char value;
} ByteValue;

typedef struct Wide {
    unsigned int id;
    int width;
    int height;
    short bias;
    bool ready;
    unsigned char tag;
    int format;
} Wide;

__declspec(dllexport) Pair make_pair(float x, float y);
__declspec(dllexport) float pair_total(Pair value);
__declspec(dllexport) ByteValue make_byte(unsigned char n);
__declspec(dllexport) int read_byte(ByteValue value);
__declspec(dllexport) Wide make_wide(float a, int b, double c, int d, int e);
__declspec(dllexport) double mix_records(float a, Wide first, int b, double c, int d, Wide second);
