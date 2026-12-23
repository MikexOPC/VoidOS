#include "../../../userspace/libc/core/file.c"
#include <string.h>

static int     last_error;
static size_t  accepted;
static size_t  fail_at;
static uint8_t output[600];

// ====== __voidc_errno_location ======

int *__voidc_errno_location(void) {
    return &last_error;
}

// ====== void_syscall ======

int64_t void_syscall(uint64_t number, uint64_t fd, uint64_t address, uint64_t length) {
    if (number != SYS_WRITE_FILE
        || fd != 1
        || !address
        || !length
        || length > 256
        || length > sizeof(output) - accepted
    ) {
        return -1;
    }
    if (accepted == fail_at) {
        return -6;
    }
    if (length > fail_at - accepted) {
        length = fail_at - accepted;
    }
    memcpy(output + accepted, (const void *)(uintptr_t)address, length);
    accepted += length;
    return (int64_t)length;
}

// ====== write ======

ssize_t write(int fd, const void *bytes, size_t count) {
    (void)fd;
    (void)bytes;
    (void)count;
    return -1;
}

// ====== retry_flush ======

static int retry_flush(size_t boundary) {
    uint8_t buffer[600];
    for (size_t i = 0; i < sizeof(buffer); ++i) {
        buffer[i] = (uint8_t)(i % 251);
    }

    FILE stream = { 1, 0, 0, 1, buffer, 0, sizeof(buffer), 1 };
    accepted = 0;
    fail_at = boundary;
    last_error = 0;
    if (fflush(&stream) != EOF
        || last_error != EAGAIN
        || !stream.Err
        || !stream.WriteDirty
        || stream.BufLen != sizeof(buffer) - boundary
        || accepted != boundary
    ) {
        return 1;
    }

    fail_at = sizeof(output);
    if (fflush(&stream) != 0
        || stream.WriteDirty
        || stream.BufLen
        || accepted != sizeof(output)
    ) {
        return 2;
    }
    for (size_t i = 0; i < sizeof(output); ++i) {
        if (output[i] != (uint8_t)(i % 251)) {
            return 3;
        }
    }
    return 0;
}

// ====== main ======

int main(void) {
    for (size_t i = 0; i < sizeof(output); ++i) {
        int result = retry_flush(i);
        if (result) {
            return result;
        }
    }
    return 0;
}
