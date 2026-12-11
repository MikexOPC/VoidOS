#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// ====== signal table ======

static sighandler_t g_sig_handlers[NSIG];
static sigset_t g_sig_mask = 0ULL;
static pthread_mutex_t g_sig_lock = PTHREAD_MUTEX_INITIALIZER;

// ====== signal / sigaction / raise ======

sighandler_t signal(int signum, sighandler_t handler) {
    if (signum <= 0
        || signum >= NSIG
        || signum == SIGKILL
    ) {
        errno = EINVAL;
        return SIG_ERR;
    }
    pthread_mutex_lock(&g_sig_lock);
    sighandler_t prev = g_sig_handlers[signum];
    g_sig_handlers[signum] = handler;
    pthread_mutex_unlock(&g_sig_lock);
    return prev;
}

int sigaction(int signum, const struct sigaction *act, struct sigaction *oldact) {
    if (signum <= 0
        || signum >= NSIG
        || signum == SIGKILL
    ) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&g_sig_lock);
    if (oldact) {
        oldact->sa_handler = g_sig_handlers[signum];
        oldact->sa_mask = 0ULL;
        oldact->sa_flags = 0;
    }
    if (act) {
        g_sig_handlers[signum] = act->sa_handler;
    }
    pthread_mutex_unlock(&g_sig_lock);
    return 0;
}

int raise(int sig) {
    if (sig <= 0
        || sig >= NSIG
    ) {
        errno = EINVAL;
        return -1;
    }
    pthread_mutex_lock(&g_sig_lock);
    int blocked = ((g_sig_mask & (1ULL << (unsigned)sig)) != 0ULL);
    sighandler_t fn = g_sig_handlers[sig];
    pthread_mutex_unlock(&g_sig_lock);

    if (blocked || fn == SIG_IGN) {
        return 0;
    }
    if (fn != SIG_DFL) {
        fn(sig);
        return 0;
    }
    if (sig == SIGABRT
        || sig == SIGILL
        || sig == SIGSEGV
        || sig == SIGFPE
        || sig == SIGTERM
        || sig == SIGINT
        || sig == SIGKILL
    ) {
        _exit(128 + sig);
    }
    return 0;
}

// ====== sigset operations ======

int sigemptyset(sigset_t *set) {
    if (!set) {
        errno = EINVAL;
        return -1;
    }
    *set = 0ULL;
    return 0;
}

int sigfillset(sigset_t *set) {
    if (!set) {
        errno = EINVAL;
        return -1;
    }
    *set = ~0ULL;
    return 0;
}

int sigaddset(sigset_t *set, int signum) {
    if (!set
        || signum <= 0
        || signum >= NSIG
    ) {
        errno = EINVAL;
        return -1;
    }
    *set |= (1ULL << (unsigned)signum);
    return 0;
}

int sigdelset(sigset_t *set, int signum) {
    if (!set
        || signum <= 0
        || signum >= NSIG
    ) {
        errno = EINVAL;
        return -1;
    }
    *set &= ~(1ULL << (unsigned)signum);
    return 0;
}

int sigismember(const sigset_t *set, int signum) {
    if (!set
        || signum <= 0
        || signum >= NSIG
    ) {
        errno = EINVAL;
        return -1;
    }
    return ((*set & (1ULL << (unsigned)signum)) != 0ULL) ? 1 : 0;
}

int sigprocmask(int how, const sigset_t *set, sigset_t *oldset) {
    pthread_mutex_lock(&g_sig_lock);
    if (oldset) {
        *oldset = g_sig_mask;
    }
    if (set) {
        if (how == SIG_BLOCK) {
            g_sig_mask |= *set;
        } else if (how == SIG_UNBLOCK) {
            g_sig_mask &= ~(*set);
        } else if (how == SIG_SETMASK) {
            g_sig_mask = *set;
        } else {
            pthread_mutex_unlock(&g_sig_lock);
            errno = EINVAL;
            return -1;
        }
        g_sig_mask &= ~(1ULL << SIGKILL);
    }
    pthread_mutex_unlock(&g_sig_lock);
    return 0;
}

// ====== locale (standard C / POSIX) ======

static char g_c_dot[] = ".";
static char g_c_empty[] = "";
static char g_c_locale_name[] = "C";

static struct lconv g_c_lconv = {
    g_c_dot,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    g_c_empty,
    CHAR_MAX,
    CHAR_MAX,
    CHAR_MAX,
    CHAR_MAX,
    CHAR_MAX,
    CHAR_MAX,
    CHAR_MAX,
    CHAR_MAX
};

char *setlocale(int category, const char *locale) {
    if (category < LC_ALL
        || category > LC_MESSAGES
    ) {
        return NULL;
    }
    if (!locale
        || locale[0] == '\0'
        || strcmp(locale, "C") == 0
        || strcmp(locale, "POSIX") == 0
        || strcmp(locale, "C.UTF-8") == 0
    ) {
        return g_c_locale_name;
    }
    return NULL;
}

struct lconv *localeconv(void) {
    return &g_c_lconv;
}

// ====== dlfcn (static build mode) ======

static int g_dl_self_token = 0;
static char g_dl_err_msg[] = "dynamic shared libraries are not supported in static VoidOS builds";
static char *g_dl_last_err = NULL;

void *dlopen(const char *filename, int flags) {
    (void)flags;
    if (!filename) {
        g_dl_last_err = NULL;
        return (void *)&g_dl_self_token;
    }
    g_dl_last_err = g_dl_err_msg;
    return NULL;
}

void *dlsym(void *handle, const char *symbol) {
    (void)handle;
    (void)symbol;
    g_dl_last_err = g_dl_err_msg;
    return NULL;
}

int dlclose(void *handle) {
    if (handle == (void *)&g_dl_self_token) {
        g_dl_last_err = NULL;
        return 0;
    }
    g_dl_last_err = g_dl_err_msg;
    return -1;
}

char *dlerror(void) {
    char *err = g_dl_last_err;
    g_dl_last_err = NULL;
    return err;
}
