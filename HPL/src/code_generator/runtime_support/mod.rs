pub(super) mod ui_runtime;

pub(super) const HPL_RUNTIME_C: &str = r#"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void hpl_trap(void);

typedef struct {
    uint8_t *ptr;
    int32_t len;
} HplBuffer;

typedef struct {
    size_t refcount;
    size_t len;
    char data[];
} HplDynString;

typedef struct {
    const char *data;
    HplDynString *owner;
} HplString;

static size_t hpl_live_buffer_bytes = 0;
static size_t hpl_live_text_bytes = 0;
static const size_t HPL_MAX_BUFFER_BYTES = 1048576u;
static const size_t HPL_MAX_TEXT_BYTES = 16u * 1024u * 1024u;
static const size_t HPL_MAX_INPUT_LINE = 16384u;

void hpl_buffer_new(HplBuffer *out, int32_t len) {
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

int32_t hpl_buffer_len(const HplBuffer *buf) {
    return buf->len;
}

uint8_t hpl_buffer_get(const HplBuffer *buf, int32_t index) {
    if (index < 0 || index >= buf->len) {
        hpl_trap();
    }
    return buf->ptr[(size_t)index];
}

void hpl_buffer_set(HplBuffer *buf, int32_t index, uint8_t value) {
    if (index < 0 || index >= buf->len) {
        hpl_trap();
    }
    buf->ptr[(size_t)index] = value;
}

void hpl_buffer_copy(HplBuffer *out, const HplBuffer *src) {
    hpl_buffer_new(out, src->len);
    if (src->len > 0) {
        memcpy(out->ptr, src->ptr, (size_t)src->len);
    }
}

void hpl_buffer_free(HplBuffer *buf) {
    if (buf && buf->ptr) {
        size_t size = (size_t)buf->len;
        if (hpl_live_buffer_bytes >= size) {
            hpl_live_buffer_bytes -= size;
        } else {
            hpl_live_buffer_bytes = 0u;
        }
        free(buf->ptr);
        buf->ptr = NULL;
        buf->len = 0;
    }
}

void hpl_string_retain(HplString *str) {
    if (str && str->owner) {
        str->owner->refcount++;
    }
}

void hpl_string_release(HplString *str) {
    if (str && str->owner) {
        HplDynString *owner = str->owner;
        str->owner = NULL;
        str->data = NULL;
        if (owner->refcount > 1u) {
            owner->refcount--;
        } else {
            if (hpl_live_text_bytes >= owner->len) {
                hpl_live_text_bytes -= owner->len;
            } else {
                hpl_live_text_bytes = 0u;
            }
            free(owner);
        }
    }
}

void hpl_getline(HplString *out) {
    fflush(stdout);
    char temp[16385];
    size_t len = 0u;
    int ch = getchar();
    if (ch == EOF) {
        hpl_trap();
    }
    while (ch != EOF && ch != '\n') {
        if (ch == '\0' || len >= HPL_MAX_INPUT_LINE) {
            hpl_trap();
        }
        temp[len++] = (char)ch;
        ch = getchar();
    }
    if (len > 0u && temp[len - 1u] == '\r') {
        len--;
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
        memcpy(dyn->data, temp, len);
    }
    dyn->data[len] = '\0';
    hpl_live_text_bytes += len;
    out->data = dyn->data;
    out->owner = dyn;
}

int64_t hpl_parse_signed(const char *s, int64_t min_val, int64_t max_val) {
    if (!s || *s == '\0') {
        hpl_trap();
    }
    int neg = 0;
    size_t i = 0u;
    if (s[0] == '-') {
        neg = 1;
        i = 1u;
    } else if (s[0] == '+') {
        i = 1u;
    }
    if (s[i] == '\0') {
        hpl_trap();
    }
    uint64_t limit = neg ? ((uint64_t)INT64_MAX + 1u) : (uint64_t)INT64_MAX;
    uint64_t acc = 0u;
    for (; s[i] != '\0'; i++) {
        if (s[i] < '0' || s[i] > '9') {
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
        value = (acc == ((uint64_t)INT64_MAX + 1u)) ? INT64_MIN : -(int64_t)acc;
    } else {
        value = (int64_t)acc;
    }
    if (value < min_val || value > max_val) {
        hpl_trap();
    }
    return value;
}

uint64_t hpl_parse_unsigned(const char *s, uint64_t max_val) {
    if (!s || *s == '\0') {
        hpl_trap();
    }
    size_t i = (s[0] == '+') ? 1u : 0u;
    if (s[i] == '\0') {
        hpl_trap();
    }
    uint64_t acc = 0u;
    for (; s[i] != '\0'; i++) {
        if (s[i] < '0' || s[i] > '9') {
            hpl_trap();
        }
        uint64_t digit = (uint64_t)(s[i] - '0');
        if (acc > (max_val - digit) / 10u) {
            hpl_trap();
        }
        acc = acc * 10u + digit;
    }
    return acc;
}

void hpl_char_to_utf8(uint32_t cp, char *out) {
    if (cp <= 0x7Fu) {
        out[0] = (char)cp;
        out[1] = '\0';
    } else if (cp <= 0x7FFu) {
        out[0] = (char)(0xC0u | (cp >> 6u));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        out[2] = '\0';
    } else if (cp <= 0xFFFFu) {
        out[0] = (char)(0xE0u | (cp >> 12u));
        out[1] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        out[3] = '\0';
    } else if (cp <= 0x10FFFFu) {
        out[0] = (char)(0xF0u | (cp >> 18u));
        out[1] = (char)(0x80u | ((cp >> 12u) & 0x3Fu));
        out[2] = (char)(0x80u | ((cp >> 6u) & 0x3Fu));
        out[3] = (char)(0x80u | (cp & 0x3Fu));
        out[4] = '\0';
    } else {
        hpl_trap();
    }
}

int64_t hpl_f64_to_signed(double v, int64_t min_val, int64_t max_val) {
    if (isnan(v) || isinf(v)) {
        hpl_trap();
    }
    double t = trunc(v);
    if (t < -9223372036854775808.0 || t >= 9223372036854775808.0) {
        hpl_trap();
    }
    int64_t value = (int64_t)t;
    if (value < min_val || value > max_val) {
        hpl_trap();
    }
    return value;
}

uint64_t hpl_f64_to_unsigned(double v, uint64_t max_val) {
    if (isnan(v) || isinf(v)) {
        hpl_trap();
    }
    double t = trunc(v);
    if (t < 0.0 || t >= 18446744073709551616.0) {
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

void hpl_args_init(int32_t argc, char **argv) {
    hpl_saved_argc = (int)argc;
    hpl_saved_argv = argv;
}

static void hpl_alloc_dyn_string(HplString *out, const char *bytes, size_t len) {
    if (len > HPL_MAX_TEXT_BYTES - hpl_live_text_bytes) {
        hpl_trap();
    }
    HplDynString *dyn = (HplDynString *)malloc(sizeof(HplDynString) + len + 1u);
    if (!dyn) {
        hpl_trap();
    }
    dyn->refcount = 1u;
    dyn->len = len;
    if (len > 0u && bytes) {
        memcpy(dyn->data, bytes, len);
    }
    dyn->data[len] = '\0';
    hpl_live_text_bytes += len;
    out->data = dyn->data;
    out->owner = dyn;
}

int32_t hpl_str_len(const char *s) {
    if (!s) return 0;
    size_t len = strlen(s);
    if (len > (size_t)INT32_MAX) {
        hpl_trap();
    }
    return (int32_t)len;
}

uint8_t hpl_str_byte_at(const char *s, int32_t index) {
    if (!s || index < 0) {
        hpl_trap();
    }
    size_t len = strlen(s);
    if ((size_t)index >= len) {
        hpl_trap();
    }
    return (uint8_t)s[(size_t)index];
}

void hpl_str_slice(HplString *out, const char *s, int32_t start, int32_t end) {
    if (!s || start < 0 || end < start) {
        hpl_trap();
    }
    size_t len = strlen(s);
    if ((size_t)end > len) {
        hpl_trap();
    }
    if ((size_t)start < len && (((uint8_t)s[(size_t)start] & 0xC0u) == 0x80u)) {
        hpl_trap();
    }
    if ((size_t)end < len && (((uint8_t)s[(size_t)end] & 0xC0u) == 0x80u)) {
        hpl_trap();
    }
    hpl_alloc_dyn_string(out, s + (size_t)start, (size_t)(end - start));
}

void hpl_str_concat(HplString *out, const char *a, const char *b) {
    size_t la = a ? strlen(a) : 0u;
    size_t lb = b ? strlen(b) : 0u;
    if (la > HPL_MAX_TEXT_BYTES || lb > HPL_MAX_TEXT_BYTES - la) {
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
    if (la > 0u) memcpy(dyn->data, a, la);
    if (lb > 0u) memcpy(dyn->data + la, b, lb);
    dyn->data[total] = '\0';
    hpl_live_text_bytes += total;
    out->data = dyn->data;
    out->owner = dyn;
}

void hpl_int_to_str(HplString *out, int32_t value) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%d", (int)value);
    if (n < 0) {
        hpl_trap();
    }
    hpl_alloc_dyn_string(out, buf, (size_t)n);
}

int32_t hpl_arg_count(void) {
    return (int32_t)hpl_saved_argc;
}

void hpl_arg_get(HplString *out, int32_t index) {
    if (!hpl_saved_argv || index < 0 || (int)index >= hpl_saved_argc) {
        hpl_trap();
    }
    const char *arg = hpl_saved_argv[(size_t)index];
    hpl_alloc_dyn_string(out, arg, strlen(arg));
}

int32_t hpl_file_exists(const char *path) {
    if (!path || *path == '\0') return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

void hpl_file_read(HplString *out, const char *path) {
    if (!path || *path == '\0') {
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
    if (raw_size < 0 || (size_t)raw_size > HPL_MAX_TEXT_BYTES - hpl_live_text_bytes) {
        fclose(f);
        hpl_trap();
    }
    rewind(f);
    size_t len = (size_t)raw_size;
    HplDynString *dyn = (HplDynString *)malloc(sizeof(HplDynString) + len + 1u);
    if (!dyn) {
        fclose(f);
        hpl_trap();
    }
    size_t got = (len > 0u) ? fread(dyn->data, 1u, len, f) : 0u;
    fclose(f);
    if (got != len) {
        free(dyn);
        hpl_trap();
    }
    dyn->refcount = 1u;
    dyn->len = len;
    dyn->data[len] = '\0';
    hpl_live_text_bytes += len;
    out->data = dyn->data;
    out->owner = dyn;
}

int32_t hpl_file_write(const char *path, const char *content) {
    if (!path || *path == '\0') return 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    size_t len = content ? strlen(content) : 0u;
    size_t wrote = (len > 0u) ? fwrite(content, 1u, len, f) : 0u;
    int closed = fclose(f);
    return (wrote == len && closed == 0) ? 1 : 0;
}

int32_t hpl_sys_exec(const char *cmd) {
    if (!cmd) return -1;
    return (int32_t)system(cmd);
}

typedef struct {
    void *data;
    int32_t len;
    int32_t cap;
} HplList;

static size_t hpl_live_list_bytes = 0;
static const size_t HPL_MAX_LIST_BYTES = 16u * 1024u * 1024u;

void hpl_list_new(HplList *out) {
    out->data = NULL;
    out->len = 0;
    out->cap = 0;
}

int32_t hpl_list_len(const HplList *list) {
    return list ? list->len : 0;
}

void *hpl_list_push_slot(HplList *list, uint64_t elem_size) {
    if (!list || elem_size == 0u) {
        hpl_trap();
    }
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

void *hpl_list_elem_ptr(const HplList *list, int32_t index, uint64_t elem_size) {
    if (!list || index < 0 || index >= list->len) {
        hpl_trap();
    }
    return (char *)list->data + ((size_t)index * (size_t)elem_size);
}

void *hpl_list_pop_ptr(HplList *list, uint64_t elem_size) {
    if (!list || list->len <= 0) {
        hpl_trap();
    }
    list->len -= 1;
    return (char *)list->data + ((size_t)list->len * (size_t)elem_size);
}

void hpl_list_free(HplList *list, uint64_t elem_size) {
    if (!list) {
        return;
    }
    if (list->data) {
        size_t bytes = (size_t)list->cap * (size_t)elem_size;
        if (bytes <= hpl_live_list_bytes) {
            hpl_live_list_bytes -= bytes;
        } else {
            hpl_live_list_bytes = 0;
        }
        free(list->data);
    }
    list->data = NULL;
    list->len = 0;
    list->cap = 0;
}
"#;
