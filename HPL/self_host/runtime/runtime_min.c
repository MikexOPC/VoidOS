#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hpl_argc = 0;
static char **hpl_argv = NULL;

void hpl_trap(void) {
    exit(1);
}

void hpl_args_init(int32_t argc, char **argv) {
    hpl_argc = (int)argc;
    hpl_argv = argv;
}

int32_t hpl_arg_count(void) {
    return (int32_t)hpl_argc;
}

const char *hpl_arg_get(int32_t index) {
    if (!hpl_argv || index < 0 || (int)index >= hpl_argc) {
        hpl_trap();
    }
    return hpl_argv[(size_t)index];
}

int32_t hpl_str_len(const char *s) {
    return s ? (int32_t)strlen(s) : 0;
}

int32_t hpl_str_byte_at(const char *s, int32_t idx) {
    if (!s || idx < 0) hpl_trap();
    size_t len = strlen(s);
    if ((size_t)idx >= len) hpl_trap();
    return (int32_t)(uint8_t)s[(size_t)idx];
}

const char *hpl_str_slice(const char *s, int32_t start, int32_t end) {
    if (!s || start < 0 || end < start) hpl_trap();
    size_t len = strlen(s);
    if ((size_t)end > len) hpl_trap();
    size_t out_len = (size_t)(end - start);
    char *buf = (char *)malloc(out_len + 1u);
    if (!buf) hpl_trap();
    if (out_len > 0u) memcpy(buf, s + (size_t)start, out_len);
    buf[out_len] = '\0';
    return buf;
}

const char *hpl_str_concat(const char *a, const char *b) {
    size_t la = a ? strlen(a) : 0u;
    size_t lb = b ? strlen(b) : 0u;
    char *buf = (char *)malloc(la + lb + 1u);
    if (!buf) hpl_trap();
    if (la > 0u) memcpy(buf, a, la);
    if (lb > 0u) memcpy(buf + la, b, lb);
    buf[la + lb] = '\0';
    return buf;
}

const char *hpl_int_to_str(int32_t val) {
    char *buf = (char *)malloc(32u);
    if (!buf) hpl_trap();
    snprintf(buf, 32u, "%d", (int)val);
    return buf;
}

int32_t hpl_str_eq(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    return strcmp(a, b) == 0 ? 1 : 0;
}

int32_t hpl_file_exists(const char *path) {
    if (!path || *path == '\0') return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

const char *hpl_file_read(const char *path) {
    if (!path || *path == '\0') hpl_trap();
    FILE *f = fopen(path, "rb");
    if (!f) hpl_trap();
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); hpl_trap(); }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); hpl_trap(); }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); hpl_trap(); }
    size_t got = (sz > 0) ? fread(buf, 1u, (size_t)sz, f) : 0u;
    fclose(f);
    if (got != (size_t)sz) { free(buf); hpl_trap(); }
    buf[(size_t)sz] = '\0';
    return buf;
}

int32_t hpl_file_write(const char *path, const char *content) {
    if (!path || *path == '\0') return 0;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    size_t len = content ? strlen(content) : 0u;
    size_t wrote = (len > 0u) ? fwrite(content, 1u, len, f) : 0u;
    return (wrote == len && fclose(f) == 0) ? 1 : 0;
}

int32_t hpl_sys_exec(const char *cmd) {
    return cmd ? (int32_t)system(cmd) : -1;
}

const char *hpl_getline(void) {
    size_t cap = 64u;
    size_t len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) hpl_trap();
    int ch;
    while ((ch = fgetc(stdin)) != EOF && ch != '\n') {
        if (ch == '\r') continue;
        if (len + 1u >= cap) {
            if (cap > (16u * 1024u * 1024u) / 2u) { free(buf); hpl_trap(); }
            cap *= 2u;
            char *grown = (char *)realloc(buf, cap);
            if (!grown) { free(buf); hpl_trap(); }
            buf = grown;
        }
        buf[len++] = (char)ch;
    }
    buf[len] = '\0';
    return buf;
}

int64_t hpl_parse_signed(const char *s, int64_t min_val, int64_t max_val) {
    if (!s || *s == '\0') hpl_trap();
    size_t i = 0u;
    int neg = 0;
    if (s[0] == '-') {
        neg = 1;
        i = 1u;
    } else if (s[0] == '+') {
        i = 1u;
    }
    if (s[i] == '\0') hpl_trap();
    uint64_t acc = 0u;
    uint64_t limit = neg ? ((uint64_t)(-(min_val + 1)) + 1u) : (uint64_t)max_val;
    for (; s[i] != '\0'; i++) {
        char c = s[i];
        if (c < '0' || c > '9') hpl_trap();
        uint64_t d = (uint64_t)(c - '0');
        if (acc > (limit - d) / 10u) hpl_trap();
        acc = acc * 10u + d;
    }
    if (neg) {
        if (acc == ((uint64_t)(-(min_val + 1)) + 1u)) return min_val;
        return -(int64_t)acc;
    }
    int64_t val = (int64_t)acc;
    if (val < min_val || val > max_val) hpl_trap();
    return val;
}

uint64_t hpl_parse_unsigned(const char *s, uint64_t max_val) {
    if (!s || *s == '\0') hpl_trap();
    size_t i = 0u;
    if (s[0] == '+') i = 1u;
    if (s[i] == '\0') hpl_trap();
    uint64_t acc = 0u;
    for (; s[i] != '\0'; i++) {
        char c = s[i];
        if (c < '0' || c > '9') hpl_trap();
        uint64_t d = (uint64_t)(c - '0');
        if (acc > (max_val - d) / 10u) hpl_trap();
        acc = acc * 10u + d;
    }
    return acc;
}

const char *hpl_char_to_utf8(int32_t codepoint) {
    char *buf = (char *)malloc(5u);
    if (!buf) hpl_trap();
    uint32_t cp = (uint32_t)codepoint;
    if (cp <= 0x7Fu) {
        buf[0] = (char)cp;
        buf[1] = '\0';
    } else if (cp <= 0x7FFu) {
        buf[0] = (char)(0xC0u | (cp >> 6));
        buf[1] = (char)(0x80u | (cp & 0x3Fu));
        buf[2] = '\0';
    } else if (cp <= 0xFFFFu) {
        buf[0] = (char)(0xE0u | (cp >> 12));
        buf[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        buf[2] = (char)(0x80u | (cp & 0x3Fu));
        buf[3] = '\0';
    } else if (cp <= 0x10FFFFu) {
        buf[0] = (char)(0xF0u | (cp >> 18));
        buf[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        buf[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        buf[3] = (char)(0x80u | (cp & 0x3Fu));
        buf[4] = '\0';
    } else {
        free(buf);
        hpl_trap();
    }
    return buf;
}

void hpl_check_index(int32_t idx, int32_t len) {
    if (idx < 0 || idx >= len) hpl_trap();
}

typedef struct {
    uint8_t *data;
    int32_t len;
} HplBuffer;

static size_t hpl_live_buffer_bytes = 0;
static const size_t HPL_MAX_BUFFER_BYTES = 1048576u;

void hpl_buffer_new(HplBuffer *out, int32_t len) {
    if (!out || len < 0) hpl_trap();
    size_t size = (size_t)len;
    if (size > HPL_MAX_BUFFER_BYTES - hpl_live_buffer_bytes) hpl_trap();
    uint8_t *mem = NULL;
    if (size > 0u) {
        mem = (uint8_t *)calloc(size, 1u);
        if (!mem) hpl_trap();
    }
    hpl_live_buffer_bytes += size;
    out->data = mem;
    out->len = len;
}

int32_t hpl_buffer_len(const HplBuffer *buf) {
    return buf ? buf->len : 0;
}

int32_t hpl_buffer_get(const HplBuffer *buf, int32_t idx) {
    if (!buf || idx < 0 || idx >= buf->len) hpl_trap();
    return (int32_t)buf->data[(size_t)idx];
}

void hpl_buffer_set(HplBuffer *buf, int32_t idx, int32_t val) {
    if (!buf || idx < 0 || idx >= buf->len) hpl_trap();
    buf->data[(size_t)idx] = (uint8_t)(val & 255);
}

void hpl_buffer_copy(HplBuffer *out, const HplBuffer *src) {
    if (!out || !src) hpl_trap();
    hpl_buffer_new(out, src->len);
    if (src->len > 0 && src->data) {
        memcpy(out->data, src->data, (size_t)src->len);
    }
}

void hpl_buffer_free(HplBuffer *buf) {
    if (!buf) return;
    if (buf->data && buf->len > 0) {
        size_t size = (size_t)buf->len;
        hpl_live_buffer_bytes = (size <= hpl_live_buffer_bytes) ? (hpl_live_buffer_bytes - size) : 0u;
        free(buf->data);
    }
    buf->data = NULL;
    buf->len = 0;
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
    if (!list || elem_size == 0u) hpl_trap();
    if (list->len >= list->cap) {
        int32_t new_cap = (list->cap == 0) ? 8 : (list->cap > INT32_MAX / 2 ? 0 : list->cap * 2);
        if (new_cap <= list->cap) hpl_trap();
        size_t old_bytes = (size_t)list->cap * (size_t)elem_size;
        if ((size_t)new_cap > HPL_MAX_LIST_BYTES / (size_t)elem_size) hpl_trap();
        size_t new_bytes = (size_t)new_cap * (size_t)elem_size;
        size_t added = new_bytes - old_bytes;
        if (added > HPL_MAX_LIST_BYTES - hpl_live_list_bytes) hpl_trap();
        void *grown = realloc(list->data, new_bytes);
        if (!grown) hpl_trap();
        hpl_live_list_bytes += added;
        list->data = grown;
        list->cap = new_cap;
    }
    char *slot = (char *)list->data + ((size_t)list->len * (size_t)elem_size);
    list->len += 1;
    return slot;
}

void *hpl_list_elem_ptr(const HplList *list, int32_t index, uint64_t elem_size) {
    if (!list || index < 0 || index >= list->len) hpl_trap();
    return (char *)list->data + ((size_t)index * (size_t)elem_size);
}

void *hpl_list_pop_ptr(HplList *list, uint64_t elem_size) {
    if (!list || list->len <= 0) hpl_trap();
    list->len -= 1;
    return (char *)list->data + ((size_t)list->len * (size_t)elem_size);
}

void hpl_list_free(HplList *list, uint64_t elem_size) {
    if (!list) return;
    if (list->data && list->cap > 0 && elem_size > 0u) {
        size_t bytes = (size_t)list->cap * (size_t)elem_size;
        hpl_live_list_bytes = (bytes <= hpl_live_list_bytes) ? (hpl_live_list_bytes - bytes) : 0u;
        free(list->data);
    }
    list->data = NULL;
    list->len = 0;
    list->cap = 0;
}
