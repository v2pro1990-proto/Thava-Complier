
typedef __UINT64_TYPE__ U64;
typedef __INT64_TYPE__ I64;
typedef __UINTPTR_TYPE__ Ptr;
typedef __SIZE_TYPE__ Size;
typedef unsigned char Byte;

#if defined(__x86_64__)
#define ABI __attribute__((ms_abi))
enum { rd = 0, wr = 1, cl = 3, op = 257 };
#elif defined(__i386__)
#define ABI
enum { rd = 3, wr = 4, cl = 6, op = 5 };
#else
#define ABI
enum { rd = 63, wr = 64, cl = 57, op = 56 };
#endif

typedef struct { U64 size; Byte data[]; } Bytes;
typedef void *(ABI *Allocate)(Size, Ptr);
typedef void *(ABI *Open)(const char *, const char *);
typedef Size (ABI *Transfer)(void *, Size, Size, void *);
typedef int (ABI *FileStatus)(void *);
typedef struct {
    U64 operation, first, second, third, allocate, image, result;
    U64 open, read, write, error, close;
} Request;

enum { SizeOf, Index, Join, Slice, Encode, Decode, Read, Write };
enum { Success, InvalidArgument, OutOfMemory, InvalidText, IoError };
enum { max_size = 0x7fffffff };

static long syscall3(long number, long a, long b, long c) {
    long result;
#if defined(__x86_64__)
    __asm__ volatile("syscall" : "=a"(result) : "a"(number), "D"(a), "S"(b), "d"(c)
                     : "rcx", "r11", "memory");
#elif defined(__i386__)
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(a), "c"(b), "d"(c) : "memory");
#else
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    register long x8 __asm__("x8") = number;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    result = x0;
#endif
    return result;
}

static long sys_open(const char *path, int writing) {
    // O_WRONLY | O_CREAT | O_TRUNC, with owner-only permissions for a new file.
    const long flags = writing ? 577 : 0;
    long fd;
    do {
#if defined(__i386__)
        fd = syscall3(op, (long)path, flags, 0600);
#else
#if defined(__x86_64__)
        register long r10 __asm__("r10") = 0600;
        __asm__ volatile("syscall" : "=a"(fd) : "a"((long)op), "D"(-100L), "S"((long)path),
                         "d"(flags), "r"(r10) : "rcx", "r11", "memory");
#else
        register long x0 __asm__("x0") = -100;
        register long x1 __asm__("x1") = (long)path;
        register long x2 __asm__("x2") = flags;
        register long x3 __asm__("x3") = 0600;
        register long x8 __asm__("x8") = op;
        __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x8) : "memory");
        fd = x0;
#endif
#endif
    } while (fd == -4);
    return fd;
}

static void copy(Byte *out, const Byte *in, Size n) {
    while (n--) *out++ = *in++;
}

static void *allocate(const Request *r, Size n) {
    return ((Allocate)(Ptr)r->allocate)(n, (Ptr)r->image);
}

static Bytes *new_bytes(const Request *r, U64 n) {
    if (n > max_size) return 0;
    Bytes *buffer = allocate(r, sizeof(Bytes) + (Size)n);
    if (buffer) buffer->size = n;
    return buffer;
}

static int valid_utf8(const Byte *s, Size length) {
    for (Size i = 0; i < length;) {
        const unsigned lead = s[i++];
        if (!lead) return 0; // Thava strings currently use a NUL terminator.
        if (lead < 0x80) continue;
        unsigned remaining, min = 0x80, max = 0xbf;
        if (lead >= 0xc2 && lead <= 0xdf) remaining = 1;
        else if (lead >= 0xe0 && lead <= 0xef) {
            remaining = 2;
            if (lead == 0xe0) min = 0xa0;
            if (lead == 0xed) max = 0x9f;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            remaining = 3;
            if (lead == 0xf0) min = 0x90;
            if (lead == 0xf4) max = 0x8f;
        } else return 0;
        if (remaining > length - i || s[i] < min || s[i] > max) return 0;
        ++i;
        while (--remaining) {
            if (s[i] < 0x80 || s[i] > 0xbf) return 0;
            ++i;
        }
    }
    return 1;
}

static long file_transfer(const Request *r, Ptr handle, Byte *data, Size size, int writing) {
    if (r->open) {
        const Transfer transfer = (Transfer)(Ptr)(writing ? r->write : r->read);
        const Size count = transfer(data, 1, size, (void *)handle);
        return !count && ((FileStatus)(Ptr)r->error)((void *)handle) ? -1 : (long)count;
    }
    long count;
    do {
        count = syscall3(writing ? wr : rd, (long)handle, (long)data, (long)size);
    } while (count == -4);
    return count;
}

static int files(Request *r, int writing) {
    const char *path = (const char *)(Ptr)r->first;
    const Ptr handle = r->open ? (Ptr)((Open)(Ptr)r->open)(path, writing ? "wb" : "rb")
                               : (Ptr)sys_open(path, writing);
    if (r->open ? !handle : (long)handle < 0) return IoError;
    int status = Success;

    if (writing) {
        const Bytes *value = (const Bytes *)(Ptr)r->second;
        for (Size pos = 0; pos < value->size;) {
            const long count = file_transfer(r, handle, (Byte *)value->data + pos, (Size)value->size - pos, 1);
            if (count <= 0) { status = IoError; break; }
            pos += (Size)count;
        }
        r->result = value->size;
    } else {
        Byte chunk[1024];
        Bytes *value = 0;
        Size size = 0, capacity = 0;
        for (;;) {
            const long count = file_transfer(r, handle, chunk, sizeof(chunk), 0);
            if (count < 0) { status = IoError; break; }
            if (!count) break;
            if ((Size)count > max_size - size) { status = OutOfMemory; break; }
            const Size target = size + (Size)count;
            if (target > capacity) {
                Size next = capacity ? capacity + capacity / 2 : sizeof(chunk);
                if (next < target || next > max_size) next = target;
                Bytes *more = new_bytes(r, next);
                if (!more) { status = OutOfMemory; break; }
                if (size) copy(more->data, value->data, size);
                value = more;
                capacity = next;
            }
            copy(value->data + size, chunk, (Size)count);
            size = target;
        }
        if (status == Success) {
            if (!value) value = new_bytes(r, 0);
            if (!value) status = OutOfMemory;
            else {
                value->size = size;
                r->result = (Ptr)value;
            }
        }
    }
    const int closed = r->open ? ((FileStatus)(Ptr)r->close)((void *)handle)
                               : (int)syscall3(cl, (long)handle, 0, 0);
    return status == Success && closed ? IoError : status;
}

int ABI thava_bytes_execute(Request *r) {
    if (r->operation == Read || r->operation == Write)
        return files(r, r->operation == Write);
    const Bytes *left = (const Bytes *)(Ptr)r->first;
    const Bytes *right = (const Bytes *)(Ptr)r->second;
    const I64 start = (I64)r->second, end = (I64)r->third;
    Bytes *out;
    switch (r->operation) {
    case SizeOf:
        r->result = left->size;
        return Success;
    case Index:
        if (start < 0 || (U64)start >= left->size) return InvalidArgument;
        r->result = left->data[(Size)start];
        return Success;
    case Join:
        out = new_bytes(r, left->size + right->size);
        if (!out) return OutOfMemory;
        copy(out->data, left->data, (Size)left->size);
        copy(out->data + (Size)left->size, right->data, (Size)right->size);
        break;
    case Slice:
        if (start < 0 || end < start || (U64)end > left->size) return InvalidArgument;
        out = new_bytes(r, (U64)(end - start));
        if (!out) return OutOfMemory;
        copy(out->data, left->data + (Size)start, (Size)(end - start));
        break;
    case Encode: {
        const Byte *text = (const Byte *)(Ptr)r->first;
        Size length = 0;
        while (text[length]) ++length;
        if (!valid_utf8(text, length)) return InvalidText;
        out = new_bytes(r, length);
        if (!out) return OutOfMemory;
        copy(out->data, text, length);
        break;
    }
    case Decode: {
        if (!valid_utf8(left->data, (Size)left->size)) return InvalidText;
        Byte *text = allocate(r, (Size)left->size + 1);
        if (!text) return OutOfMemory;
        copy(text, left->data, (Size)left->size);
        text[(Size)left->size] = 0;
        r->result = (Ptr)text;
        return Success;
    }
    default:
        return InvalidArgument;
    }
    r->result = (Ptr)out;
    return Success;
}
