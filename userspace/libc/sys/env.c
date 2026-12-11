#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    char *Name;
    char *Value;
} ENV_ENTRY;

static ENV_ENTRY *g_env = NULL;
static size_t g_env_count = 0U;
static size_t g_env_cap = 0U;
static pthread_mutex_t g_env_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_cwd[256] = "/";

// ====== dup_str_private ======

static char *dup_str_private(const char *s) {
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1U);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, s, len + 1U);
    return copy;
}

// ====== getenv ======

char *getenv(const char *name) {
    if (!name
        || name[0] == '\0'
    ) {
        return NULL;
    }
    pthread_mutex_lock(&g_env_lock);
    char *found = NULL;
    for (size_t i = 0U; i < g_env_count; ++i) {
        if (strcmp(g_env[i].Name, name) == 0) {
            found = g_env[i].Value;
            break;
        }
    }
    pthread_mutex_unlock(&g_env_lock);
    return found;
}

// ====== setenv ======

int setenv(const char *name, const char *value, int overwrite) {
    if (!name
        || name[0] == '\0'
        || strchr(name, '=') != NULL
        || !value
    ) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&g_env_lock);
    for (size_t i = 0U; i < g_env_count; ++i) {
        if (strcmp(g_env[i].Name, name) == 0) {
            if (!overwrite) {
                pthread_mutex_unlock(&g_env_lock);
                return 0;
            }
            char *fresh_val = dup_str_private(value);
            if (!fresh_val) {
                pthread_mutex_unlock(&g_env_lock);
                errno = ENOMEM;
                return -1;
            }
            free(g_env[i].Value);
            g_env[i].Value = fresh_val;
            pthread_mutex_unlock(&g_env_lock);
            return 0;
        }
    }

    if (g_env_count == g_env_cap) {
        size_t next_cap = g_env_cap ? (g_env_cap * 2U) : 16U;
        ENV_ENTRY *fresh = (ENV_ENTRY *)realloc(g_env, next_cap * sizeof(ENV_ENTRY));
        if (!fresh) {
            pthread_mutex_unlock(&g_env_lock);
            errno = ENOMEM;
            return -1;
        }
        g_env = fresh;
        g_env_cap = next_cap;
    }

    char *k = dup_str_private(name);
    char *v = dup_str_private(value);
    if (!k || !v) {
        free(k);
        free(v);
        pthread_mutex_unlock(&g_env_lock);
        errno = ENOMEM;
        return -1;
    }
    g_env[g_env_count].Name = k;
    g_env[g_env_count].Value = v;
    ++g_env_count;
    pthread_mutex_unlock(&g_env_lock);
    return 0;
}

// ====== unsetenv ======

int unsetenv(const char *name) {
    if (!name
        || name[0] == '\0'
        || strchr(name, '=') != NULL
    ) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&g_env_lock);
    for (size_t i = 0U; i < g_env_count; ++i) {
        if (strcmp(g_env[i].Name, name) == 0) {
            free(g_env[i].Name);
            free(g_env[i].Value);
            g_env[i] = g_env[g_env_count - 1U];
            --g_env_count;
            break;
        }
    }
    pthread_mutex_unlock(&g_env_lock);
    return 0;
}

// ====== getcwd / chdir ======

char *getcwd(char *buf, size_t size) {
    if (!buf
        || size == 0U
    ) {
        errno = EINVAL;
        return NULL;
    }
    pthread_mutex_lock(&g_env_lock);
    size_t len = strlen(g_cwd);
    if (len + 1U > size) {
        pthread_mutex_unlock(&g_env_lock);
        errno = ERANGE;
        return NULL;
    }
    memcpy(buf, g_cwd, len + 1U);
    pthread_mutex_unlock(&g_env_lock);
    return buf;
}

int chdir(const char *path) {
    if (!path
        || path[0] != '/'
    ) {
        errno = EINVAL;
        return -1;
    }
    size_t len = strlen(path);
    if (len >= sizeof(g_cwd)) {
        errno = EINVAL;
        return -1;
    }
    if (len > 1U) {
        struct stat st;
        if (stat(path, &st) != 0
            || !S_ISDIR(st.st_mode)
        ) {
            errno = ENOENT;
            return -1;
        }
    }
    pthread_mutex_lock(&g_env_lock);
    memcpy(g_cwd, path, len + 1U);
    pthread_mutex_unlock(&g_env_lock);
    return 0;
}
