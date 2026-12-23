#include <stdio.h>
#include <stdlib.h>

extern int __real_main(int argc, char **argv);

// ====== validate_accounting ======

static int validate_accounting(void) {
    VOIDC_HEAP_STATS start;
    VOIDC_HEAP_STATS current;
    voidc_heap_stats(&start);

    void *small = malloc(37);
    if (!small) {
        return 0;
    }
    voidc_heap_stats(&current);
    if (current.LiveBytes != start.LiveBytes + 37
        || current.Allocations != start.Allocations + 1
    ) {
        free(small);
        return 0;
    }

    void *shrunk = realloc(small, 17);
    if (!shrunk) {
        free(small);
        return 0;
    }
    voidc_heap_stats(&current);
    if (current.LiveBytes != start.LiveBytes + 17) {
        free(shrunk);
        return 0;
    }

    size_t cached = current.MappedBytes;
    void *grown = realloc(shrunk, 65537);
    if (!grown) {
        free(shrunk);
        return 0;
    }
    voidc_heap_stats(&current);
    if (current.LiveBytes != start.LiveBytes + 65537
        || current.MappedBytes <= cached
    ) {
        free(grown);
        return 0;
    }

    free(grown);
    voidc_heap_stats(&current);
    return current.LiveBytes == start.LiveBytes
        && current.MappedBytes == cached
        && current.UnmapErrors == 0
        && current.Allocations - start.Allocations == current.Releases - start.Releases;
}

// ====== __wrap_main ======

int __wrap_main(int argc, char **argv) {
    if (!validate_accounting()) {
        return 110;
    }

    VOIDC_HEAP_STATS start;
    VOIDC_HEAP_STATS end;
    voidc_heap_stats(&start);
    int status = __real_main(argc, argv);
    voidc_heap_stats(&end);
    printf(
        "HPL_HEAP alloc=%lu free=%lu live=%lu peak=%lu mapped=%lu errors=%lu\n",
        end.Allocations - start.Allocations,
        end.Releases - start.Releases,
        end.LiveBytes,
        end.PeakBytes,
        end.MappedBytes,
        end.UnmapErrors
    );
    if (end.LiveBytes != start.LiveBytes
        || end.MappedBytes != start.MappedBytes
        || end.UnmapErrors != 0
        || end.Allocations - start.Allocations != end.Releases - start.Releases
    ) {
        return 111;
    }
    return status;
}
