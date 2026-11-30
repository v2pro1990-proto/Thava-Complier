#if defined(THAVA_MESSAGEBOX_NATIVE)
static long messagebox_io(long number, long fd, void *buffer, unsigned long size) {
#if defined(__x86_64__)
    long result;
    __asm__ volatile("syscall" : "=a"(result) : "a"(number), "D"(fd), "S"(buffer), "d"(size)
                     : "rcx", "r11", "memory");
    return result;
#elif defined(__i386__)
    long result;
    __asm__ volatile("int $0x80" : "=a"(result) : "a"(number), "b"(fd), "c"(buffer), "d"(size) : "memory");
    return result;
#else
    register long x0 __asm__("x0") = fd;
    register void *x1 __asm__("x1") = buffer;
    register unsigned long x2 __asm__("x2") = size;
    register long x8 __asm__("x8") = number;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory");
    return x0;
#endif
}
#if defined(__x86_64__)
#define MESSAGEBOX_CALL __attribute__((ms_abi))
enum { messagebox_read = 0, messagebox_write = 1 };
#elif defined(__i386__)
#define MESSAGEBOX_CALL
enum { messagebox_read = 3, messagebox_write = 4 };
#else
#define MESSAGEBOX_CALL
enum { messagebox_read = 63, messagebox_write = 64 };
#endif

static int messagebox_byte(void) {
    unsigned char ch;
    long count;
    do { count = messagebox_io(messagebox_read, 0, &ch, 1); } while (count == -4);
    return count == 1 ? ch : -1;
}

static void messagebox_print(const char *text) {
    unsigned long length = 0;
    while (text[length]) ++length;
    while (length) {
        const long count = messagebox_io(messagebox_write, 1, (void *)text, length);
        if (count == -4) continue;
        if (count <= 0) break;
        text += count;
        length -= (unsigned long)count;
    }
}
#else
#define MESSAGEBOX_CALL
static int messagebox_byte(void) { return std::cin.get(); }
static void messagebox_print(const char *text) { std::cout << text << std::flush; }
#endif

static int messagebox_equal(const char *text, const char *expected) {
    while (*text && *expected) {
        const int ch = (unsigned char)*text++;
        if ((ch >= 'A' && ch <= 'Z' ? ch + 'a' - 'A' : ch) != *expected++) return 0;
    }
    return *text == *expected;
}

static unsigned messagebox_button_group(const char *buttons) {
    if (messagebox_equal(buttons, "okcancel") || messagebox_equal(buttons, "ok/cancel")) return 1;
    if (messagebox_equal(buttons, "yesnocancel") || messagebox_equal(buttons, "yes/no/cancel")) return 3;
    if (messagebox_equal(buttons, "yesno") || messagebox_equal(buttons, "yes/no")) return 4;
    if (messagebox_equal(buttons, "retrycancel") || messagebox_equal(buttons, "retry/cancel")) return 5;
    return 0;
}

// Read only one line, so subsequent input statements still receive their data.
static int messagebox_response(char *choice, unsigned capacity) {
    unsigned length = 0;
    unsigned trailing = 0;
    int overflow = 0;
    int ch;
    while ((ch = messagebox_byte()) >= 0 && ch != '\n') {
        if (ch == ' ' || ch == '\t' || ch == '\r') {
            if (length) trailing = 1;
        } else if (length + 1 < capacity && !trailing) {
            choice[length++] = (char)ch;
        } else {
            overflow = 1;
        }
    }
    choice[length] = 0;
    if (ch < 0 && !length) return 0;
    return overflow ? -1 : 1;
}

static int messagebox_choice(unsigned buttons, const char *choice) {
    if (buttons == 1 && (messagebox_equal(choice, "o") || messagebox_equal(choice, "ok"))) return 1;
    if ((buttons == 3 || buttons == 4) && (messagebox_equal(choice, "y") || messagebox_equal(choice, "yes"))) return 6;
    if ((buttons == 3 || buttons == 4) && (messagebox_equal(choice, "n") || messagebox_equal(choice, "no"))) return 7;
    if (buttons == 5 && (messagebox_equal(choice, "r") || messagebox_equal(choice, "retry"))) return 4;
    if ((buttons == 1 || buttons == 3 || buttons == 5) &&
        (messagebox_equal(choice, "c") || messagebox_equal(choice, "cancel"))) return 2;
    return 0;
}

int MESSAGEBOX_CALL thava_linux_messagebox(
    const char *title, const char *text, unsigned buttons, const char *button_name) {
    if (button_name) buttons = messagebox_button_group(button_name);
    buttons &= 0xf;
    const char *prompt;
    switch (buttons) {
    case 1: prompt = "[OK/Cancel] (o/c): "; break;
    case 3: prompt = "[Yes/No/Cancel] (y/n/c): "; break;
    case 4: prompt = "[Yes/No] (y/n): "; break;
    case 5: prompt = "[Retry/Cancel] (r/c): "; break;
    default: buttons = 0; prompt = "[OK] (Enter): "; break;
    }
    messagebox_print("\n[ ");
    messagebox_print(title);
    messagebox_print(" ]\n");
    messagebox_print(text);
    messagebox_print("\n");
    for (;;) {
        char choice[8];
        messagebox_print(prompt);
        const int status = messagebox_response(choice, sizeof(choice));
        if (!status) return 0;
        if (!buttons) return 1;
        if (status > 0) {
            const int result = messagebox_choice(buttons, choice);
            if (result) return result;
        }
    }
}

#undef MESSAGEBOX_CALL
