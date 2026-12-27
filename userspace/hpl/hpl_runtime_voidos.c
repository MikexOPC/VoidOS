#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <voidos/syscall.h>

_Noreturn extern void hpl_trap(void);

typedef struct {
    uint8_t *ptr;
    int32_t  len;
} HplBuffer;

typedef struct {
    size_t refcount;
    size_t len;
    char   data[];
} HplDynString;

typedef struct {
    const char   *data;
    HplDynString *owner;
} HplString;

#ifndef HPL_TEXT_FILES_ONLY
#define HPL_TEXT_FILES_ONLY 0
#endif

static const HplDynString *last_file_text;

static size_t hpl_live_buffer_bytes = 0;
static size_t hpl_live_text_bytes = 0;
static const size_t HPL_MAX_BUFFER_BYTES = 1048576u;
static const size_t HPL_MAX_TEXT_BYTES = 16u * 1024u * 1024u;
static const size_t HPL_MAX_INPUT_LINE = 16384u;

// ====== hpl_trap ======

__attribute__((weak, noreturn)) void hpl_trap(void) {
    exit(1);
    for (;;) {
    }
}

// ====== hpl_buffer_new ======

void hpl_buffer_new(HplBuffer *out, int32_t len) {
    if (!out) {
        hpl_trap();
    }
    if (len < 0) {
        hpl_trap();
    }
    size_t size = (size_t)len;
    if (size > HPL_MAX_BUFFER_BYTES - hpl_live_buffer_bytes) {
        hpl_trap();
    }
    uint8_t *mem = (uint8_t *)calloc(size == 0u ? 1u : size, 1u);
    if (!mem) {
        hpl_trap();
    }
    hpl_live_buffer_bytes += size;
    out->ptr = mem;
    out->len = len;
}

// ====== hpl_buffer_len ======

int32_t hpl_buffer_len(const HplBuffer *buf) {
    if (!buf) {
        hpl_trap();
    }
    return buf->len;
}

// ====== hpl_buffer_get ======

uint8_t hpl_buffer_get(const HplBuffer *buf, int32_t index) {
    if (!buf
        || !buf->ptr
    ) {
        hpl_trap();
    }
    if (index < 0
        || index >= buf->len
    ) {
        hpl_trap();
    }
    return buf->ptr[(size_t)index];
}

// ====== hpl_buffer_set ======

void hpl_buffer_set(HplBuffer *buf, int32_t index, uint8_t value) {
    if (!buf
        || !buf->ptr
    ) {
        hpl_trap();
    }
    if (index < 0
        || index >= buf->len
    ) {
        hpl_trap();
    }
    buf->ptr[(size_t)index] = value;
}

// ====== hpl_buffer_copy ======

void hpl_buffer_copy(HplBuffer *out, const HplBuffer *src) {
    if (!out
        || !src
        || !src->ptr
        || src == out
    ) {
        hpl_trap();
    }
    hpl_buffer_new(out, src->len);
    if (src->len > 0) {
        memcpy(out->ptr, src->ptr, (size_t)src->len);
    }
}

// ====== hpl_buffer_free ======

void hpl_buffer_free(HplBuffer *buf) {
    if (buf
        && buf->ptr
    ) {
        size_t size = (size_t)buf->len;
        if (size > hpl_live_buffer_bytes) {
            hpl_trap();
        }
        hpl_live_buffer_bytes -= size;
        free(buf->ptr);
        buf->ptr = NULL;
        buf->len = 0;
    }
}

// ====== hpl_string_retain ======

void hpl_string_retain(HplString *str) {
    if (str
        && str->owner
    ) {
        if (!str->owner->refcount
            || str->owner->refcount == SIZE_MAX
            || str->data != str->owner->data
        ) {
            hpl_trap();
        }
        str->owner->refcount++;
    }
}

// ====== hpl_string_release ======

void hpl_string_release(HplString *str) {
    if (str
        && str->owner
    ) {
        HplDynString *owner = str->owner;
        if (!owner->refcount
            || owner->len > hpl_live_text_bytes
            || str->data != owner->data
        ) {
            hpl_trap();
        }
        str->owner = NULL;
        str->data = NULL;
        if (owner->refcount > 1u) {
            owner->refcount--;
        }
        else {
            hpl_live_text_bytes -= owner->len;
            if (owner == last_file_text) {
                last_file_text = NULL;
            }
            free(owner);
        }
    }
}

enum {
    IPC_BYTES = 128,
    SYS_RECV = 4,
    SYS_CONSOLE_READ = 15,
    WOULD_BLOCK = -6,
    PEER_CLOSED = -7
};

static uint64_t endpoint;
static char     arguments[IPC_BYTES];
static char    *argument_vector[IPC_BYTES + 1];
static uint8_t  input[IPC_BYTES];
static size_t   position;
static size_t   available;

_Noreturn extern void _start(void);

// ====== hpl_console_entry ======

_Noreturn __attribute__((force_align_arg_pointer)) void hpl_console_entry(uint64_t initial) {
    const uint64_t connected = 1ULL << 63;
    if (initial & connected) {
        endpoint = initial & ~connected;
        if (!endpoint) {
            hpl_trap();
        }
    }
    _start();
}

// ====== receive_packet ======

static size_t receive_packet(void *buffer) {
    for (;;) {
        int64_t count = void_syscall(SYS_RECV, endpoint, (uintptr_t)buffer, IPC_BYTES);
        if (count == PEER_CLOSED) {
            return 0;
        }
        if (count > 0
            && count <= IPC_BYTES
        ) {
            return (size_t)count;
        }
        if (count != WOULD_BLOCK
            || void_syscall(SYS_SLEEP_MS, 1, 0, 0) < 0
        ) {
            hpl_trap();
        }
    }
}

// ====== read_byte ======

static int read_byte(void) {
    if (endpoint) {
        if (position == available) {
            available = receive_packet(input);
            position = 0;
            if (!available) {
                return -1;
            }
        }
        return input[position++];
    }

    uint8_t byte;
    for (;;) {
        int64_t count = void_syscall(SYS_CONSOLE_READ, (uintptr_t)&byte, 1, 0);
        if (count == 1) {
            return byte;
        }
        if (count != WOULD_BLOCK
            || void_syscall(SYS_SLEEP_MS, 10, 0, 0) < 0
        ) {
            hpl_trap();
        }
    }
}

// ====== hpl_alloc_dyn_string ======

static void hpl_alloc_dyn_string(HplString *out, const char *bytes, size_t len) {
    if (!out
        || !bytes
    ) {
        hpl_trap();
    }
    if (len > HPL_MAX_TEXT_BYTES - hpl_live_text_bytes) {
        hpl_trap();
    }
    HplDynString *dyn = (HplDynString *)malloc(sizeof(HplDynString) + len + 1u);
    if (!dyn) {
        hpl_trap();
    }
    dyn->refcount = 1u;
    dyn->len = len;
    if (len > 0u) {
        memcpy(dyn->data, bytes, len);
    }
    dyn->data[len] = '\0';
    hpl_live_text_bytes += len;
    out->data = dyn->data;
    out->owner = dyn;
}

// ====== valid_utf8 ======

static int valid_utf8(const char *text, size_t length) {
    const uint8_t *bytes = (const uint8_t *)text;
    size_t i = 0;
    while (i < length) {
        uint8_t first = bytes[i++];
        if (first < 0x80) {
            continue;
        }
        if (first < 0xc2
            || first > 0xf4
        ) {
            return 0;
        }
        size_t extra = first < 0xe0 ? 1 : (first < 0xf0 ? 2 : 3);
        if (extra > length - i) {
            return 0;
        }
        uint8_t second = bytes[i];
        if ((first == 0xe0 && second < 0xa0)
            || (first == 0xed && second >= 0xa0)
            || (first == 0xf0 && second < 0x90)
            || (first == 0xf4 && second >= 0x90)
        ) {
            return 0;
        }
        for (size_t j = 0; j < extra; ++j) {
            if ((bytes[i++] & 0xc0) != 0x80) {
                return 0;
            }
        }
    }
    return 1;
}

// ====== hpl_getline ======

void hpl_getline(HplString *out) {
    if (!out) {
        hpl_trap();
    }
    fflush(stdout);
    char temp[16385];
    size_t len = 0u;
    int ch = read_byte();
    if (ch == -1) {
        hpl_trap();
    }
    while (ch != -1 && ch != '\n') {
        if (ch == '\0'
            || len >= HPL_MAX_INPUT_LINE
        ) {
            hpl_trap();
        }
        temp[len++] = (char)ch;
        ch = read_byte();
    }
    if (len > 0u
        && temp[len - 1u] == '\r'
    ) {
        len--;
    }
    if (!valid_utf8(temp, len)) {
        hpl_trap();
    }
    hpl_alloc_dyn_string(out, temp, len);
}

// ====== hpl_parse_signed ======

int64_t hpl_parse_signed(const char *s, int64_t min_val, int64_t max_val) {
    if (!s
        || *s == '\0'
    ) {
        hpl_trap();
    }
    int neg = 0;
    size_t i = 0u;
    if (s[0] == '-') {
        neg = 1;
        i = 1u;
    }
    else if (s[0] == '+') {
        i = 1u;
    }
    if (s[i] == '\0') {
        hpl_trap();
    }
    uint64_t limit = neg ? ((uint64_t)INT64_MAX + 1u) : (uint64_t)INT64_MAX;
    uint64_t acc = 0u;
    for (; s[i] != '\0'; i++) {
        if (s[i] < '0'
            || s[i] > '9'
        ) {
            hpl_trap();
        }
        uint64_t digit = (uint64_t)(s[i] - '0');
        if (acc > (limit - digit) / 10u) {
            hpl_trap();
        }
        acc = acc * 10u + digit;
    }
    int64_t value;
    if (neg) {
        value = (acc == ((uint64_t)INT64_MAX + 1u)) ? (-INT64_MAX - 1L) : -(int64_t)acc;
    }
    else {
        value = (int64_t)acc;
    }
    if (value < min_val
        || value > max_val
    ) {
        hpl_trap();
    }
    return value;
}

// ====== hpl_parse_unsigned ======

uint64_t hpl_parse_unsigned(const char *s, uint64_t max_val) {
    if (!s
        || *s == '\0'
    ) {
        hpl_trap();
    }
    size_t i = (s[0] == '+') ? 1u : 0u;
    if (s[i] == '\0') {
        hpl_trap();
    }
    uint64_t acc = 0u;
    for (; s[i] != '\0'; i++) {
        if (s[i] < '0'
            || s[i] > '9'
        ) {
            hpl_trap();
        }
        uint64_t digit = (uint64_t)(s[i] - '0');
        if (digit > max_val
            || acc > (max_val - digit) / 10u
        ) {
            hpl_trap();
        }
        acc = acc * 10u + digit;
    }
    return acc;
}

// ====== hpl_char_to_utf8 ======

void hpl_char_to_utf8(uint32_t cp, char *out) {
    if (!out) {
        hpl_trap();
    }
    if (cp >= 0xD800u
        && cp <= 0xDFFFu
    ) {
        hpl_trap();
    }
    if (cp <= 0x7Fu) {
        out[0] = (char)cp;
        out[1] = '\0';
    }
    else if (cp <= 0x7FFu) {
        out[0] = (char)(0xC0u | (cp >> 6u));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        out[2] = '\0';
    }
    else if (cp <= 0xFFFFu) {
        out[0] = (char)(0xE0u | (cp >> 12u));
        out[1] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        out[3] = '\0';
    }
    else if (cp <= 0x10FFFFu) {
        out[0] = (char)(0xF0u | (cp >> 18u));
        out[1] = (char)(0x80u | ((cp >> 12u) & 0x3Fu));
        out[2] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
        out[3] = (char)(0x80u | (cp & 0x3Fu));
        out[4] = '\0';
    }
    else {
        hpl_trap();
    }
}

// ====== hpl_f64_to_signed ======

int64_t hpl_f64_to_signed(double v, int64_t min_val, int64_t max_val) {
    if (isnan(v)
        || isinf(v)
    ) {
        hpl_trap();
    }
    double t = trunc(v);
    if (t < -9223372036854775808.0
        || t >= 9223372036854775808.0
    ) {
        hpl_trap();
    }
    int64_t value = (int64_t)t;
    if (value < min_val
        || value > max_val
    ) {
        hpl_trap();
    }
    return value;
}

// ====== hpl_f64_to_unsigned ======

uint64_t hpl_f64_to_unsigned(double v, uint64_t max_val) {
    if (isnan(v)
        || isinf(v)
    ) {
        hpl_trap();
    }
    double t = trunc(v);
    if (t < 0.0
        || t >= 18446744073709551616.0
    ) {
        hpl_trap();
    }
    uint64_t value = (uint64_t)t;
    if (value > max_val) {
        hpl_trap();
    }
    return value;
}

static int hpl_saved_argc = 0;
static char **hpl_saved_argv = NULL;

// ====== hpl_args_init ======

void hpl_args_init(int32_t argc, char **argv) {
    if (argc < 0
        || (argc > 0
        && !argv)
    ) {
        hpl_trap();
    }
    if (endpoint) {
        size_t length = receive_packet(arguments);
        if (!length
            || !valid_utf8(arguments, length)
            || !arguments[0]
            || arguments[length - 1] != '\0'
        ) {
            hpl_trap();
        }
        argv = argument_vector;
        argc = 0;
        for (size_t i = 0; i < length; ++i) {
            if (i == 0
                || arguments[i - 1] == '\0'
            ) {
                argv[argc++] = arguments + i;
            }
        }
        argv[argc] = NULL;
    }
    hpl_saved_argc = (int)argc;
    hpl_saved_argv = argv;
}

// ====== text_length ======

static size_t text_length(const char *text) {
    if (last_file_text
        && text == last_file_text->data
    ) {
        return last_file_text->len;
    }
    return strlen(text);
}

// ====== hpl_str_len ======

int32_t hpl_str_len(const char *s) {
    if (!s) {
        return 0;
    }
    size_t len = text_length(s);
    if (len > (size_t)INT32_MAX) {
        hpl_trap();
    }
    return (int32_t)len;
}

// ====== hpl_str_byte_at ======

uint8_t hpl_str_byte_at(const char *s, int32_t index) {
    if (!s
        || index < 0
    ) {
        hpl_trap();
    }
    size_t len = text_length(s);
    if ((size_t)index >= len) {
        hpl_trap();
    }
    return (uint8_t)s[(size_t)index];
}

// ====== hpl_str_slice ======

void hpl_str_slice(HplString *out, const char *s, int32_t start, int32_t end) {
    if (!out) {
        hpl_trap();
    }
    if (!s
        || start < 0
        || end < start
    ) {
        hpl_trap();
    }
    size_t len = text_length(s);
    if ((size_t)end > len) {
        hpl_trap();
    }
    if ((size_t)start < len
        && (((uint8_t)s[(size_t)start] & 0xC0u) == 0x80u)
    ) {
        hpl_trap();
    }
    if ((size_t)end < len
        && (((uint8_t)s[(size_t)end] & 0xC0u) == 0x80u)
    ) {
        hpl_trap();
    }
    hpl_alloc_dyn_string(out, s + (size_t)start, (size_t)(end - start));
}

// ====== hpl_str_concat ======

void hpl_str_concat(HplString *out, const char *a, const char *b) {
    if (!out) {
        hpl_trap();
    }
    size_t la = a ? strlen(a) : 0u;
    size_t lb = b ? strlen(b) : 0u;
    if (la > HPL_MAX_TEXT_BYTES
        || lb > HPL_MAX_TEXT_BYTES - la
    ) {
        hpl_trap();
    }
    size_t total = la + lb;
    if (total > HPL_MAX_TEXT_BYTES - hpl_live_text_bytes) {
        hpl_trap();
    }
    HplDynString *dyn = (HplDynString *)malloc(sizeof(HplDynString) + total + 1u);
    if (!dyn) {
        hpl_trap();
    }
    dyn->refcount = 1u;
    dyn->len = total;
    if (la > 0u) {
        memcpy(dyn->data, a, la);
    }
    if (lb > 0u) {
        memcpy(dyn->data + la, b, lb);
    }
    dyn->data[total] = '\0';
    hpl_live_text_bytes += total;
    out->data = dyn->data;
    out->owner = dyn;
}

// ====== hpl_int_to_str ======

void hpl_int_to_str(HplString *out, int32_t value) {
    if (!out) {
        hpl_trap();
    }
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%d", (int)value);
    if (n < 0
        || (size_t)n >= sizeof(buf)
    ) {
        hpl_trap();
    }
    hpl_alloc_dyn_string(out, buf, (size_t)n);
}

// ====== hpl_arg_count ======

int32_t hpl_arg_count(void) {
    return (int32_t)hpl_saved_argc;
}

// ====== hpl_arg_get ======

void hpl_arg_get(HplString *out, int32_t index) {
    if (!out) {
        hpl_trap();
    }
    if (!hpl_saved_argv
        || index < 0
        || (int)index >= hpl_saved_argc
    ) {
        hpl_trap();
    }
    const char *arg = hpl_saved_argv[(size_t)index];
    if (!arg) {
        hpl_trap();
    }
    hpl_alloc_dyn_string(out, arg, strlen(arg));
}

// ====== hpl_file_exists ======

int32_t hpl_file_exists(const char *path) {
    if (!path
        || *path == '\0'
    ) {
        return 0;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        return 0;
    }
    return fclose(f) == 0;
}

// ====== hpl_file_read ======

void hpl_file_read(HplString *out, const char *path) {
    if (!out) {
        hpl_trap();
    }
    if (!path
        || *path == '\0'
    ) {
        hpl_trap();
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        hpl_trap();
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        hpl_trap();
    }
    long raw_size = ftell(f);
    if (raw_size < 0
        || (size_t)raw_size > HPL_MAX_TEXT_BYTES - hpl_live_text_bytes
    ) {
        fclose(f);
        hpl_trap();
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        hpl_trap();
    }
    size_t len = (size_t)raw_size;
    HplDynString *dyn = (HplDynString *)malloc(sizeof(HplDynString) + len + 1u);
    if (!dyn) {
        fclose(f);
        hpl_trap();
    }
    size_t got = (len > 0u) ? fread(dyn->data, 1u, len, f) : 0u;
    int closed = fclose(f);
    if (got != len
        || closed != 0
    ) {
        free(dyn);
        hpl_trap();
    }
    dyn->refcount = 1u;
    dyn->len = len;
    dyn->data[len] = '\0';
    hpl_live_text_bytes += len;
    if (!memchr(dyn->data, 0, len)) {
        last_file_text = dyn;
    }
    else if (HPL_TEXT_FILES_ONLY) {
        hpl_live_text_bytes -= len;
        free(dyn);
        printf("HPL: embedded NUL in text file\n");
        fflush(stdout);
        hpl_trap();
    }
    out->data = dyn->data;
    out->owner = dyn;
}

// ====== hpl_file_write ======

int32_t hpl_file_write(const char *path, const char *content) {
    if (!path
        || *path == '\0'
    ) {
        return 0;
    }
    if (!content) {
        return 0;
    }
    size_t len = strlen(content);
    FILE *f = fopen(path, "wb");
    if (!f) {
        return 0;
    }
    size_t wrote = (len > 0u) ? fwrite(content, 1u, len, f) : 0u;
    int closed = fclose(f);
    return (wrote == len && closed == 0) ? 1 : 0;
}

// ====== hpl_sys_exec ======

int32_t hpl_sys_exec(const char *cmd) {
    (void)cmd;
    return -1;
}

typedef struct {
    void   *data;
    int32_t len;
    int32_t cap;
} HplList;

_Static_assert(sizeof(HplBuffer) == 16 && __builtin_offsetof(HplBuffer, len) == 8, "Stage 0 buffer ABI");
_Static_assert(sizeof(HplString) == 16 && __builtin_offsetof(HplString, owner) == 8, "Stage 0 string ABI");
_Static_assert(sizeof(HplList) == 16 && __builtin_offsetof(HplList, cap) == 12, "Stage 0 list ABI");

static size_t hpl_live_list_bytes = 0;
static const size_t HPL_MAX_LIST_BYTES = 16u * 1024u * 1024u;

// ====== check_list ======

static void check_list(const HplList *list, uint64_t elem_size) {
    if (!list
        || !elem_size
        || list->len < 0
        || list->cap < list->len
        || (size_t)list->cap > HPL_MAX_LIST_BYTES / elem_size
        || (list->data == NULL) != (list->cap == 0)
    ) {
        hpl_trap();
    }
}

// ====== hpl_list_new ======

void hpl_list_new(HplList *out) {
    if (!out) {
        hpl_trap();
    }
    out->data = NULL;
    out->len = 0;
    out->cap = 0;
}

// ====== hpl_list_len ======

int32_t hpl_list_len(const HplList *list) {
    return list ? list->len : 0;
}

// ====== hpl_list_push_slot ======

void *hpl_list_push_slot(HplList *list, uint64_t elem_size) {
    check_list(list, elem_size);
    if (list->len >= list->cap) {
        int32_t new_cap = (list->cap == 0) ? 8 : (list->cap > INT32_MAX / 2 ? 0 : list->cap * 2);
        if (new_cap <= list->cap) {
            hpl_trap();
        }
        size_t old_bytes = (size_t)list->cap * (size_t)elem_size;
        if ((size_t)new_cap > HPL_MAX_LIST_BYTES / (size_t)elem_size) {
            hpl_trap();
        }
        size_t new_bytes = (size_t)new_cap * (size_t)elem_size;
        size_t added = new_bytes - old_bytes;
        if (added > HPL_MAX_LIST_BYTES - hpl_live_list_bytes) {
            hpl_trap();
        }
        void *grown = realloc(list->data, new_bytes);
        if (!grown) {
            hpl_trap();
        }
        hpl_live_list_bytes += added;
        list->data = grown;
        list->cap = new_cap;
    }
    char *slot = (char *)list->data + ((size_t)list->len * (size_t)elem_size);
    list->len += 1;
    return slot;
}

// ====== hpl_list_elem_ptr ======

void *hpl_list_elem_ptr(const HplList *list, int32_t index, uint64_t elem_size) {
    check_list(list, elem_size);
    if (index < 0
        || index >= list->len
    ) {
        hpl_trap();
    }
    return (char *)list->data + ((size_t)index * (size_t)elem_size);
}

// ====== hpl_list_pop_ptr ======

void *hpl_list_pop_ptr(HplList *list, uint64_t elem_size) {
    check_list(list, elem_size);
    if (list->len <= 0) {
        hpl_trap();
    }
    list->len -= 1;
    return (char *)list->data + ((size_t)list->len * (size_t)elem_size);
}

// ====== hpl_list_free ======

void hpl_list_free(HplList *list, uint64_t elem_size) {
    if (!list) {
        return;
    }
    check_list(list, elem_size);
    if (list->data) {
        size_t bytes = (size_t)list->cap * (size_t)elem_size;
        if (bytes > hpl_live_list_bytes) {
            hpl_trap();
        }
        hpl_live_list_bytes -= bytes;
        free(list->data);
    }
    list->data = NULL;
    list->len = 0;
    list->cap = 0;
}
