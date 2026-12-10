#pragma once

#if defined(__GNUC__) && defined(__i386__)
#define WIN_CALL __attribute__((stdcall))
#elif defined(__GNUC__) && defined(__x86_64__) && !defined(_WIN32)
#define WIN_CALL __attribute__((ms_abi))
#elif defined(_MSC_VER)
#define WIN_CALL __stdcall
#else
#define WIN_CALL
#endif
#if defined(__GNUC__) && defined(__x86_64__) && !defined(_WIN32)
#define DIALOG_CALL __attribute__((ms_abi))
#else
#define DIALOG_CALL
#endif
#ifndef DIALOG_LINKAGE
#define DIALOG_LINKAGE static inline
#endif

#ifdef __cplusplus
typedef decltype(sizeof(0)) MessageBoxSize;
#else
typedef __SIZE_TYPE__ MessageBoxSize;
#endif
typedef unsigned short MessageBoxChar;
#ifdef __cplusplus
typedef decltype(static_cast<char *>(0) - static_cast<char *>(0)) MessageBoxResult;
#else
typedef __PTRDIFF_TYPE__ MessageBoxResult;
#endif
typedef MessageBoxResult (WIN_CALL *MessageBoxHook)(int, MessageBoxSize, MessageBoxResult);

typedef struct {
    int (WIN_CALL *ansi)(void *, const char *, const char *, unsigned);
    int (WIN_CALL *wide)(void *, const MessageBoxChar *, const MessageBoxChar *, unsigned);
    int (WIN_CALL *convert)(unsigned, unsigned, const char *, int, MessageBoxChar *, int);
    void *(DIALOG_CALL *allocate)(MessageBoxSize);
    void (DIALOG_CALL *release)(void *);
    void *(WIN_CALL *set_hook)(int, MessageBoxHook, void *, unsigned);
    int (WIN_CALL *unhook)(void *);
    unsigned (WIN_CALL *thread_id)(void);
    MessageBoxHook hook;
} ThavaMessageBoxApi;

typedef struct {
    int (WIN_CALL *class_name)(void *, MessageBoxChar *, int);
    void *(WIN_CALL *load_icon)(void *, const MessageBoxChar *);
    int (WIN_CALL *get_style)(void *, int);
    int (WIN_CALL *set_style)(void *, int, int);
    MessageBoxResult (WIN_CALL *send)(void *, unsigned, MessageBoxSize, MessageBoxResult);
    int (WIN_CALL *position)(void *, void *, int, int, int, int, unsigned);
    MessageBoxResult (WIN_CALL *next)(void *, int, MessageBoxSize, MessageBoxResult);
} ThavaMessageBoxHookApi;

DIALOG_LINKAGE int DIALOG_CALL thava_message_box(const ThavaMessageBoxApi *api,
    const char *title, const char *text, unsigned flags, unsigned options) {
    const int unicode = options & 1;
    if (options & 4) flags |= 0x40000; // MB_TOPMOST
    MessageBoxChar *wide_title = 0;
    MessageBoxChar *wide_text = 0;
    int result = 0;
    if (unicode) {
        const int title_size = api->convert(65001, 0, title, -1, 0, 0);
        const int text_size = api->convert(65001, 0, text, -1, 0, 0);
        if (!title_size || !text_size) return 0;
        wide_title = (MessageBoxChar *)api->allocate((MessageBoxSize)title_size * sizeof(MessageBoxChar));
        wide_text = (MessageBoxChar *)api->allocate((MessageBoxSize)text_size * sizeof(MessageBoxChar));
        if (!wide_title || !wide_text ||
            !api->convert(65001, 0, title, -1, wide_title, title_size) ||
            !api->convert(65001, 0, text, -1, wide_text, text_size)) {
            api->release(wide_text);
            api->release(wide_title);
            return 0;
        }
    }
    // WH_CBT is scoped to the thread for the duration of the modal call.
    void *hook = (options & 2) ? api->set_hook(5, api->hook, 0, api->thread_id()) : 0;
    if (unicode) result = api->wide(0, wide_text, wide_title, flags);
    else result = api->ansi(0, text, title, flags);
    if (hook) api->unhook(hook);
    if (unicode) {
        api->release(wide_text);
        api->release(wide_title);
    }
    return result;
}

DIALOG_LINKAGE MessageBoxResult DIALOG_CALL thava_message_box_icon(
    int code, MessageBoxSize wparam, MessageBoxResult lparam, const ThavaMessageBoxHookApi *api) {
    if (code == 5) { // HCBT_ACTIVATE
        void *window = (void *)wparam;
        MessageBoxChar name[8];
        if (api->class_name(window, name, 8) == 6 &&
            name[0] == '#' && name[1] == '3' && name[2] == '2' &&
            name[3] == '7' && name[4] == '7' && name[5] == '0') {
            void *icon = api->load_icon(0, (const MessageBoxChar *)32512); // IDI_APPLICATION
            if (icon) {
                const int style = api->get_style(window, -20); // GWL_EXSTYLE
                api->set_style(window, -20, style & ~1); // WS_EX_DLGMODALFRAME
                api->send(window, 0x80, 0, (MessageBoxResult)icon); // WM_SETICON, ICON_SMALL
                api->position(window, 0, 0, 0, 0, 0, 0x37); // SWP_FRAMECHANGED, preserve size and position
            }
        }
    }
    return api->next(0, code, wparam, lparam);
}

#undef DIALOG_LINKAGE
#undef DIALOG_CALL
#undef WIN_CALL
