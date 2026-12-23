#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <voidos/syscall.h>

#define VOIDC_FILE_BUF_SIZE 4096U

struct voidc_file {
    int       Fd;
    int       Eof;
    int       Err;
    int       Owned;
    uint8_t  *Buf;
    size_t    BufPos;
    size_t    BufLen;
    int       WriteDirty;
};

static struct voidc_file g_stdin_file  = { STDIN_FILENO,  0, 0, 0, NULL, 0U, 0U, 0 };
static struct voidc_file g_stdout_file = { STDOUT_FILENO, 0, 0, 0, NULL, 0U, 0U, 0 };
static struct voidc_file g_stderr_file = { STDERR_FILENO, 0, 0, 0, NULL, 0U, 0U, 0 };

FILE *stdin  = &g_stdin_file;
FILE *stdout = &g_stdout_file;
FILE *stderr = &g_stderr_file;

// ====== stream_write ======

static ssize_t stream_write(FILE *stream, const void *data, size_t count) {
    if (!stream->Owned) {
        return write(stream->Fd, data, count);
    }

    size_t chunk = count > 256U ? 256U : count;
    int64_t result = void_syscall(SYS_WRITE_FILE, (uint32_t)stream->Fd, (uintptr_t)data, chunk);
    if (result <= 0
        || (uint64_t)result > chunk
    ) {
        errno = result == -6 ? EAGAIN : EIO;
        return -1;
    }
    return (ssize_t)result;
}

// ====== fopen ======

FILE *fopen(const char *path, const char *mode) {
    if (!path
        || !mode
        || mode[0] == '\0'
    ) {
        errno = EINVAL;
        return NULL;
    }

    int flags = O_RDONLY;
    int has_plus = (strchr(mode, '+') != NULL);
    if (mode[0] == 'r') {
        flags = has_plus ? O_RDWR : O_RDONLY;
    } else if (mode[0] == 'w') {
        flags = (has_plus ? O_RDWR : O_WRONLY) | O_CREAT | O_TRUNC;
    } else if (mode[0] == 'a') {
        flags = (has_plus ? O_RDWR : O_WRONLY) | O_CREAT;
    } else {
        errno = EINVAL;
        return NULL;
    }

    int fd = open(path, flags);
    if (fd < 0) {
        return NULL;
    }
    if (mode[0] == 'a') {
        (void)lseek(fd, 0, SEEK_END);
    }

    FILE *f = (FILE *)calloc(1U, sizeof(FILE));
    if (!f) {
        (void)close(fd);
        errno = ENOMEM;
        return NULL;
    }
    f->Buf = (uint8_t *)malloc(VOIDC_FILE_BUF_SIZE);
    if (!f->Buf) {
        free(f);
        (void)close(fd);
        errno = ENOMEM;
        return NULL;
    }
    f->Fd = fd;
    f->Owned = 1;
    return f;
}

// ====== fflush ======

int fflush(FILE *stream) {
    if (!stream) {
        return 0;
    }
    if (stream->WriteDirty
        && stream->Buf
        && stream->BufLen > 0U
    ) {
        size_t sent = 0U;
        while (sent < stream->BufLen) {
            ssize_t n = stream_write(stream, stream->Buf + sent, stream->BufLen - sent);
            if (n <= 0) {
                if (sent > 0) {
                    stream->BufLen -= sent;
                    memmove(stream->Buf, stream->Buf + sent, stream->BufLen);
                    stream->BufPos = 0;
                }
                stream->Err = 1;
                return EOF;
            }
            sent += (size_t)n;
        }
        stream->BufLen = 0U;
        stream->BufPos = 0U;
        stream->WriteDirty = 0;
    }
    return 0;
}

// ====== fclose ======

int fclose(FILE *stream) {
    if (!stream) {
        errno = EINVAL;
        return EOF;
    }
    int rc = fflush(stream);
    if (stream->Owned) {
        if (close(stream->Fd) != 0) {
            rc = EOF;
        }
        free(stream->Buf);
        free(stream);
    }
    return rc;
}

// ====== fread ======

size_t fread(void *ptr, size_t size, size_t nmemb, FILE *stream) {
    if (!ptr
        || !stream
        || size == 0U
        || nmemb == 0U
    ) {
        return 0U;
    }
    if (nmemb > ((size_t)-1) / size) {
        stream->Err = 1;
        return 0U;
    }
    if (stream->WriteDirty) {
        (void)fflush(stream);
    }

    size_t total = size * nmemb;
    uint8_t *dst = (uint8_t *)ptr;
    size_t done = 0U;

    while (done < total) {
        if (stream->Buf
            && stream->BufPos < stream->BufLen
        ) {
            size_t avail = stream->BufLen - stream->BufPos;
            size_t take = (total - done < avail) ? (total - done) : avail;
            memcpy(dst + done, stream->Buf + stream->BufPos, take);
            stream->BufPos += take;
            done += take;
            continue;
        }

        if (stream->Buf
            && (total - done) < VOIDC_FILE_BUF_SIZE
        ) {
            ssize_t n = read(stream->Fd, stream->Buf, VOIDC_FILE_BUF_SIZE);
            if (n < 0) {
                stream->Err = 1;
                break;
            }
            if (n == 0) {
                stream->Eof = 1;
                break;
            }
            stream->BufPos = 0U;
            stream->BufLen = (size_t)n;
        } else {
            ssize_t n = read(stream->Fd, dst + done, total - done);
            if (n < 0) {
                stream->Err = 1;
                break;
            }
            if (n == 0) {
                stream->Eof = 1;
                break;
            }
            done += (size_t)n;
        }
    }
    return done / size;
}

// ====== fwrite ======

size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream) {
    if (!ptr
        || !stream
        || size == 0U
        || nmemb == 0U
    ) {
        return 0U;
    }
    if (nmemb > ((size_t)-1) / size) {
        stream->Err = 1;
        return 0U;
    }
    size_t total = size * nmemb;
    const uint8_t *src = (const uint8_t *)ptr;
    size_t done = 0U;

    if (!stream->Buf) {
        while (done < total) {
            ssize_t n = stream_write(stream, src + done, total - done);
            if (n <= 0) {
                stream->Err = 1;
                break;
            }
            done += (size_t)n;
        }
        return done / size;
    }

    if (!stream->WriteDirty && stream->BufLen > 0U) {
        stream->BufPos = 0U;
        stream->BufLen = 0U;
    }

    while (done < total) {
        size_t space = VOIDC_FILE_BUF_SIZE - stream->BufLen;
        size_t take = (total - done < space) ? (total - done) : space;
        memcpy(stream->Buf + stream->BufLen, src + done, take);
        stream->BufLen += take;
        stream->WriteDirty = 1;
        done += take;
        if (stream->BufLen == VOIDC_FILE_BUF_SIZE) {
            if (fflush(stream) != 0) {
                break;
            }
        }
    }
    return done / size;
}

// ====== fseek / ftell / rewind ======

int fseek(FILE *stream, long offset, int whence) {
    if (!stream) {
        errno = EINVAL;
        return -1;
    }
    if (stream->WriteDirty) {
        if (fflush(stream) != 0) {
            return -1;
        }
    } else if (whence == SEEK_CUR
        && stream->BufPos < stream->BufLen
    ) {
        offset -= (long)(stream->BufLen - stream->BufPos);
    }
    stream->BufPos = 0U;
    stream->BufLen = 0U;
    stream->Eof = 0;
    return (lseek(stream->Fd, (off_t)offset, whence) < 0) ? -1 : 0;
}

long ftell(FILE *stream) {
    if (!stream) {
        errno = EINVAL;
        return -1L;
    }
    off_t pos = lseek(stream->Fd, 0, SEEK_CUR);
    if (pos < 0) {
        return -1L;
    }
    if (stream->WriteDirty) {
        return (long)pos + (long)stream->BufLen;
    }
    return (long)pos - (long)(stream->BufLen - stream->BufPos);
}

void rewind(FILE *stream) {
    if (stream) {
        (void)fseek(stream, 0L, SEEK_SET);
        stream->Err = 0;
    }
}

// ====== fgets / fputc / fputs / vfprintf / fprintf ======

char *fgets(char *s, int size, FILE *stream) {
    if (!s
        || size <= 0
        || !stream
    ) {
        return NULL;
    }
    int i = 0;
    while (i + 1 < size) {
        char ch = 0;
        if (fread(&ch, 1U, 1U, stream) != 1U) {
            if (i == 0) {
                return NULL;
            }
            break;
        }
        s[i++] = ch;
        if (ch == '\n') {
            break;
        }
    }
    s[i] = '\0';
    return s;
}

int fputc(int c, FILE *stream) {
    unsigned char ch = (unsigned char)c;
    return (fwrite(&ch, 1U, 1U, stream) == 1U) ? (int)ch : EOF;
}

int fputs(const char *s, FILE *stream) {
    if (!s
        || !stream
    ) {
        return EOF;
    }
    size_t len = strlen(s);
    return (fwrite(s, 1U, len, stream) == len) ? 0 : EOF;
}

int vfprintf(FILE *stream, const char *fmt, va_list args) {
    if (!stream
        || !fmt
    ) {
        return -1;
    }
    char stack_buf[512];
    int len = vsnprintf(stack_buf, sizeof(stack_buf), fmt, args);
    if (len <= 0) {
        return len;
    }
    size_t write_len = ((size_t)len < sizeof(stack_buf)) ? (size_t)len : (sizeof(stack_buf) - 1U);
    return (fwrite(stack_buf, 1U, write_len, stream) == write_len) ? (int)write_len : -1;
}

int fprintf(FILE *stream, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int res = vfprintf(stream, fmt, args);
    va_end(args);
    return res;
}

// ====== feof / ferror / clearerr / fileno ======

int feof(FILE *stream) {
    return stream ? stream->Eof : 0;
}

int ferror(FILE *stream) {
    return stream ? stream->Err : 0;
}

void clearerr(FILE *stream) {
    if (stream) {
        stream->Eof = 0;
        stream->Err = 0;
    }
}

int fileno(FILE *stream) {
    return stream ? stream->Fd : -1;
}
