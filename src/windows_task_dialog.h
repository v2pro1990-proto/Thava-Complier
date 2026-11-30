#pragma once

#if defined(__GNUC__) && defined(__i386__)
#define THAVA_WINDOWS_CALL __attribute__((stdcall))
#elif defined(__GNUC__) && defined(__x86_64__) && !defined(_WIN32)
#define THAVA_WINDOWS_CALL __attribute__((ms_abi))
#elif defined(_MSC_VER)
#define THAVA_WINDOWS_CALL __stdcall
#else
#define THAVA_WINDOWS_CALL
#endif

typedef unsigned short DialogChar;
#ifdef __cplusplus
typedef decltype(sizeof(0)) DialogSize;
#else
typedef __SIZE_TYPE__ DialogSize;
#endif

typedef int (THAVA_WINDOWS_CALL *ThavaTaskDialogCallback)(
    void *, unsigned, DialogSize, DialogSize, DialogSize);

#pragma pack(push, 1)
typedef struct ThavaTaskDialogConfig {
    unsigned size;
    void *parent;
    void *instance;
    unsigned flags;
    unsigned buttons;
    const DialogChar *title;
    const void *icon;
    const DialogChar *instruction;
    const DialogChar *content;
    unsigned custom_button_count;
    const void *custom_buttons;
    int default_button;
    unsigned radio_count;
    const void *radios;
    int default_radio;
    const DialogChar *verification;
    const DialogChar *expanded;
    const DialogChar *expand_label;
    const DialogChar *collapse_label;
    const void *footer_icon;
    const DialogChar *footer;
    ThavaTaskDialogCallback callback;
    DialogSize callback_data;
    unsigned width;
} ThavaTaskDialogConfig;
#pragma pack(pop)

#if defined(__GNUC__) && defined(__x86_64__) && !defined(_WIN32)
#define THAVA_DIALOG_ENTRY __attribute__((ms_abi))
#else
#define THAVA_DIALOG_ENTRY
#endif

typedef struct ThavaTaskDialogApi {
    int (THAVA_WINDOWS_CALL *convert)(unsigned, unsigned, const char *, int, DialogChar *, int);
    void *(THAVA_DIALOG_ENTRY *allocate)(DialogSize);
    void (THAVA_DIALOG_ENTRY *release)(void *);
    void *(THAVA_WINDOWS_CALL *load_icon)(void *, const DialogChar *);
    int (THAVA_WINDOWS_CALL *show)(const ThavaTaskDialogConfig *, int *, int *, int *);
    int (THAVA_WINDOWS_CALL *set_window_pos)(void *, void *, int, int, int, int, unsigned);
} ThavaTaskDialogApi;

#if defined(__aarch64__) && !defined(_WIN32)
__attribute__((used))
#endif
static int THAVA_WINDOWS_CALL thava_task_dialog_created(
    void *window, unsigned notification, DialogSize, DialogSize, DialogSize data);

#ifndef THAVA_DIALOG_LINKAGE
#define THAVA_DIALOG_LINKAGE static inline
#endif

THAVA_DIALOG_LINKAGE int THAVA_DIALOG_ENTRY thava_task_dialog(const ThavaTaskDialogApi *api,
                                                       const char *title, const char *text,
                                                       unsigned flags, unsigned codepage) {
    const int title_size = api->convert(codepage, 0, title, -1, 0, 0);
    const int text_size = api->convert(codepage, 0, text, -1, 0, 0);
    if (!title_size || !text_size) return 0;

    DialogChar *wide_title = (DialogChar *)api->allocate((DialogSize)title_size * sizeof(DialogChar));
    DialogChar *wide_text = (DialogChar *)api->allocate((DialogSize)text_size * sizeof(DialogChar));
    int button = 0;
    if (wide_title && wide_text &&
        api->convert(codepage, 0, title, -1, wide_title, title_size) &&
        api->convert(codepage, 0, text, -1, wide_text, text_size)) {
        ThavaTaskDialogConfig config;
        volatile unsigned char *bytes = (volatile unsigned char *)&config;
        for (DialogSize i = 0; i < sizeof(config); ++i) bytes[i] = 0;
        config.size = sizeof(config);
        config.title = wide_title;
        config.content = wide_text;
        // TDCBF values are masks. The input uses the classic MB_* groups.
        switch (flags & 0xf) {
        case 1: config.buttons = 0x9; break;  // OK, Cancel
        case 3: config.buttons = 0xe; break;  // Yes, No, Cancel
        case 4: config.buttons = 0x6; break;  // Yes, No
        case 5: config.buttons = 0x18; break; // Retry, Cancel
        default:
            config.buttons = 0x1;
            config.flags = 0x8; // TDF_ALLOW_DIALOG_CANCELLATION
            break;
        }
        switch (flags & 0xf0) {
        case 0x10: config.icon = (const void *)65534; break; // TD_ERROR_ICON
        case 0x20:
            config.flags |= 0x2; // TDF_USE_HICON_MAIN
            config.icon = api->load_icon(0, (const DialogChar *)32514); // IDI_QUESTION
            break;
        case 0x30: config.icon = (const void *)65535; break; // TD_WARNING_ICON
        case 0x40: config.icon = (const void *)65533; break; // TD_INFORMATION_ICON
        }
        if (flags & 0x40000) { // MB_TOPMOST
#if defined(__aarch64__) && !defined(_WIN32)
            // This native blob is copied to an arbitrary address in the output.
            __asm__("adr %0, thava_task_dialog_created" : "=r"(config.callback));
#else
            config.callback = &thava_task_dialog_created;
#endif
            config.callback_data = (DialogSize)api;
        }
        if (api->show(&config, &button, 0, 0) < 0) button = 0;
        else if (config.buttons == 0x1 && button == 2) button = 1;
    }
    api->release(wide_text);
    api->release(wide_title);
    return button;
}

static int THAVA_WINDOWS_CALL thava_task_dialog_created(
    void *window, unsigned notification, DialogSize wparam, DialogSize lparam, DialogSize data) {
    (void)wparam;
    (void)lparam;
    if (notification == 0) { // TDN_CREATED
        const ThavaTaskDialogApi *api = (const ThavaTaskDialogApi *)data;
        api->set_window_pos(window, (void *)(DialogSize)-1, 0, 0, 0, 0, 0x13);
    }
    return 0;
}

#undef THAVA_DIALOG_ENTRY
#undef THAVA_WINDOWS_CALL
#undef THAVA_DIALOG_LINKAGE
