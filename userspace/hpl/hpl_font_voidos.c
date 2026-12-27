#include <stdio.h>
#include <stdlib.h>
#include "hpl_ttf.h"

_Noreturn extern void hpl_trap(void);

// ====== sort_intersections ======

static void sort_intersections(
    void *base, size_t count, size_t width,
    int (*compare)(const void *, const void *)
) {
    if (!base
        || !compare
        || count > HPL_TTF_MAX_EDGES
        || width != sizeof(float)
    ) {
        hpl_trap();
    }

    float *values = base;
    for (size_t gap = count / 2; gap; gap /= 2) {
        for (size_t i = gap; i < count; ++i) {
            float value = values[i];
            size_t j = i;
            while (j >= gap && compare(&values[j - gap], &value) > 0) {
                values[j] = values[j - gap];
                j -= gap;
            }
            values[j] = value;
        }
    }
}

#define qsort sort_intersections
#include "hpl_ttf.c"
#undef qsort

static HplTtfFont font;
static uint8_t   *bytes;
static int        bytes_owned;
static int        font_ready;

// ====== hpl_font_open_shm ======

const HplTtfFont *hpl_font_open_shm(const uint8_t *data, size_t size) {
    if (font_ready) {
        return &font;
    }
    if (!data
        || size == 0u
        || size > HPL_TTF_MAX_FILE_BYTES
        || !hpl_ttf_load(&font, data, size)
    ) {
        return NULL;
    }
    bytes = NULL;
    bytes_owned = 0;
    font_ready = 1;
    return &font;
}

// ====== hpl_font_open ======

const HplTtfFont *hpl_font_open(void) {
    if (font_ready) {
        return &font;
    }

    FILE *file = fopen("/bin/default.ttf", "rb");
    if (!file) {
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long length = ftell(file);
    if (length <= 0
        || length > HPL_TTF_MAX_FILE_BYTES
        || fseek(file, 0, SEEK_SET) != 0
    ) {
        fclose(file);
        return NULL;
    }

    size_t size = (size_t)length;
    uint8_t *data = malloc(size);
    if (!data
        || fread(data, 1, size, file) != size
        || !hpl_ttf_load(&font, data, size)
    ) {
        fclose(file);
        free(data);
        return NULL;
    }
    fclose(file);
    bytes = data;
    bytes_owned = 1;
    font_ready = 1;
    return &font;
}

// ====== hpl_font_close ======

void hpl_font_close(void) {
    if (bytes_owned) {
        free(bytes);
    }
    bytes = NULL;
    bytes_owned = 0;
    font_ready = 0;
    font = (HplTtfFont){0};
}
