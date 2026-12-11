#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <condition_variable>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <exception>
#include <fcntl.h>
#include <functional>
#include <locale.h>
#include <math.h>
#include <memory>
#include <mutex>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <string.h>
#include <sys/futex.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <typeinfo>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>
#include <voidos/gui.hpp>

namespace {

// ====== GlobalInitProbe ======

struct GlobalInitProbe {
    uint32_t Magic;

    GlobalInitProbe() : Magic(0xC0DE1717U) {}

    ~GlobalInitProbe() {
        Magic = 0U;
    }
};

GlobalInitProbe global_probe;

thread_local uint32_t g_tl_init_val = 42U;
thread_local uint32_t g_tl_zero_val = 0U;

// ====== Shape (polymorphic vtable check) ======

class Shape {
public:
    virtual ~Shape() = default;
    virtual uint64_t area() const = 0;
};

class RectShape final : public Shape {
public:
    RectShape(uint64_t w, uint64_t h) : width_(w), height_(h) {}

    uint64_t area() const override {
        return width_ * height_;
    }

private:
    uint64_t width_;
    uint64_t height_;
};

class CircleShape final : public Shape {
public:
    explicit CircleShape(uint64_t r) : radius_(r) {}

    uint64_t area() const override {
        return 3ULL * radius_ * radius_;
    }

private:
    uint64_t radius_;
};

class Named {
public:
    virtual ~Named() = default;
    virtual const char *label() const = 0;
};

class LabelledBox final : public Shape, public Named {
public:
    LabelledBox(uint64_t w, uint64_t h, const char *name)
        : width_(w), height_(h), name_(name) {}

    uint64_t area() const override {
        return width_ * height_;
    }

    const char *label() const override {
        return name_;
    }

private:
    uint64_t width_;
    uint64_t height_;
    const char *name_;
};

// ====== exception handling test helpers ======

class VoidError final : public std::exception {
public:
    explicit VoidError(const char *msg) noexcept : msg_(msg) {}

    const char *what() const noexcept override {
        return msg_;
    }

private:
    const char *msg_;
};

struct RaiiUnwindGuard {
    int *DestroyedCount;

    explicit RaiiUnwindGuard(int *counter) noexcept : DestroyedCount(counter) {}

    ~RaiiUnwindGuard() noexcept {
        ++(*DestroyedCount);
    }
};

__attribute__((noinline)) void eh_leaf() {
    throw VoidError("void_eh_ok");
}

__attribute__((noinline)) void eh_middle(int *destroyed) {
    RaiiUnwindGuard guard(destroyed);
    eh_leaf();
}

__attribute__((noinline)) void eh_rethrow_layer(int *destroyed) {
    RaiiUnwindGuard guard(destroyed);
    try {
        eh_middle(destroyed);
    } catch (...) {
        throw;
    }
}

volatile sig_atomic_t g_sigusr1_seen = 0;

void sigusr1_handler(int sig) {
    if (sig == SIGUSR1) {
        g_sigusr1_seen = 1;
    }
}

// ====== write_str ======

void write_str(const char *s) {
    (void)write(STDOUT_FILENO, s, strlen(s));
}

// ====== multithread worker ======

struct WorkerCtx {
    pthread_mutex_t *Lock;
    volatile uint32_t *Counter;
    uint64_t ObservedFs;
    uint32_t Iterations;
};

void *thread_worker(void *raw) {
    WorkerCtx *w = static_cast<WorkerCtx *>(raw);
    uint64_t tls_self = 0ULL;
    __asm__ volatile("mov %%fs:0, %0" : "=r"(tls_self));
    w->ObservedFs = tls_self;
    for (uint32_t i = 0U; i < w->Iterations; ++i) {
        (void)pthread_mutex_lock(w->Lock);
        *w->Counter = *w->Counter + 1U;
        (void)pthread_mutex_unlock(w->Lock);
    }
    return reinterpret_cast<void *>(0x1234ULL);
}

} // namespace

// ====== main ======

extern "C" int main() {
    // 1. Verify .init_array global C++ constructor ran.
    if (global_probe.Magic != 0xC0DE1717U) {
        write_str("CPP17_FAIL_INIT_ARRAY\n");
        return 1;
    }

    // 2. Verify operator new/delete and virtual dispatch (PIE vtable relocations).
    Shape *box = new RectShape(16U, 24U);
    uint64_t area = box->area();
    delete box;
    if (area != 384U) {
        write_str("CPP17_FAIL_VTABLE\n");
        return 2;
    }

    // 3. Verify large new[]/delete[] (direct mmap + munmap) and buffer content.
    constexpr size_t COUNT = 10000U;
    uint32_t *arr = new uint32_t[COUNT];
    uint64_t sum = 0U;
    for (size_t i = 0U; i < COUNT; ++i) {
        arr[i] = static_cast<uint32_t>(i + 1U);
    }
    for (size_t i = 0U; i < COUNT; ++i) {
        sum += arr[i];
    }
    delete[] arr;
    if (sum != 50005000ULL) {
        write_str("CPP17_FAIL_HEAP\n");
        return 3;
    }

    // 4. Verify mmap + mprotect (RW -> RO ok, W^X RWX rejected) + munmap.
    void *page = mmap(nullptr, 4096U, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) {
        write_str("CPP17_FAIL_MMAP\n");
        return 4;
    }
    uint8_t *bytes = static_cast<uint8_t *>(page);
    if (bytes[0] != 0U
        || bytes[4095] != 0U
    ) {
        write_str("CPP17_FAIL_ZERO\n");
        return 5;
    }
    bytes[0] = 0x42U;
    if (mprotect(page, 4096U, PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
        write_str("CPP17_FAIL_WX\n");
        return 6;
    }
    if (mprotect(page, 4096U, PROT_READ) != 0) {
        write_str("CPP17_FAIL_MPROTECT\n");
        return 7;
    }
    if (bytes[0] != 0x42U) {
        write_str("CPP17_FAIL_READBACK\n");
        return 8;
    }
    if (munmap(page, 4096U) != 0) {
        write_str("CPP17_FAIL_MUNMAP\n");
        return 9;
    }

    // 5. Verify POSIX stdio (snprintf), clock_gettime, and VFS read (/HELLO.TXT).
    struct timespec ts = {0, 0};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0
        || ts.tv_nsec < 0
        || ts.tv_nsec >= 1000000000LL
    ) {
        write_str("CPP17_FAIL_CLOCK\n");
        return 10;
    }
    int fd = open("/HELLO.TXT", O_RDONLY);
    if (fd <= 0) {
        write_str("CPP17_FAIL_OPEN\n");
        return 11;
    }
    char fbuf[32];
    memset(fbuf, 0, sizeof(fbuf));
    ssize_t nread = read(fd, fbuf, 21U);
    (void)close(fd);
    if (nread != 21
        || fbuf[0] != 'V'
    ) {
        write_str("CPP17_FAIL_READ\n");
        return 12;
    }
    // Sandboxed child (FS_WRITE revoked) must be rejected on O_CREAT with errno == EACCES.
    errno = 0;
    if (open("/NOPE.TXT", O_CREAT | O_RDWR) >= 0
        || errno != EACCES
    ) {
        write_str("CPP17_FAIL_SANDBOX_FS\n");
        return 16;
    }

    // 6. Verify C++17 GUI SDK (DisplayInfo + RAII Surface SHM + clipped Canvas + alpha blend).
    voidos::DisplayInfo dinfo = {};
    if (!voidos::query_display(dinfo)
        || dinfo.Width == 0U
        || dinfo.Height == 0U
    ) {
        write_str("CPP17_FAIL_DISPLAY\n");
        return 13;
    }
    {
        voidos::Surface surf;
        if (!surf.create(64U, 64U)
            || !surf.valid()
        ) {
            write_str("CPP17_FAIL_SURFACE\n");
            return 14;
        }
        voidos::Canvas canvas(surf);
        canvas.clear(voidos::Color::rgba(0x10, 0x20, 0x30));
        canvas.fill_rounded_rect({4, 4, 56, 56}, 8, voidos::Color::rgba(0x40, 0x80, 0xC0));
        canvas.fill_rect({-20, -20, 40, 40}, voidos::Color::rgba(0xFF, 0x00, 0x00, 128));
        canvas.stroke_rect({0, 0, 64, 64}, 2, voidos::Color::rgba(0xFF, 0xFF, 0xFF));
        if (surf.pixels()[0] != 0xFFFFFFFFU) {
            write_str("CPP17_FAIL_CANVAS\n");
            return 15;
        }
        // ~Surface() unmaps SHM automatically here.
    }

    // 7. Verify futex_wait (mismatch -> EAGAIN, timeout -> ETIMEDOUT), futex_wake, and poll().
    volatile uint32_t futex_word = 7U;
    errno = 0;
    if (futex_wait(&futex_word, 99U, 10ULL) != -1
        || errno != EAGAIN
    ) {
        write_str("CPP17_FAIL_FUTEX_EAGAIN\n");
        return 17;
    }
    errno = 0;
    if (futex_wait(&futex_word, 7U, 15ULL) != -1
        || errno != ETIMEDOUT
    ) {
        write_str("CPP17_FAIL_FUTEX_TIMEOUT\n");
        return 18;
    }
    if (futex_wake(&futex_word, 1U) != 0) {
        write_str("CPP17_FAIL_FUTEX_WAKE\n");
        return 19;
    }
    struct pollfd pfd = {STDOUT_FILENO, POLLOUT, 0};
    if (poll(&pfd, 1U, 0) != 1
        || (pfd.revents & POLLOUT) == 0
    ) {
        write_str("CPP17_FAIL_POLL\n");
        return 20;
    }

    // 8. Verify 2 real Ring 3 threads sharing CR3 + pthread_mutex (futex) + distinct TLS (MSR_FS_BASE).
    pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
    volatile uint32_t shared_counter = 0U;
    WorkerCtx w1 = {&mtx, &shared_counter, 0ULL, 250U};
    WorkerCtx w2 = {&mtx, &shared_counter, 0ULL, 250U};
    pthread_t t1 = 0ULL;
    pthread_t t2 = 0ULL;
    if (pthread_create(&t1, nullptr, thread_worker, &w1) != 0
        || pthread_create(&t2, nullptr, thread_worker, &w2) != 0
    ) {
        write_str("CPP17_FAIL_PTHREAD_CREATE\n");
        return 21;
    }
    void *r1 = nullptr;
    void *r2 = nullptr;
    if (pthread_join(t1, &r1) != 0
        || pthread_join(t2, &r2) != 0
    ) {
        write_str("CPP17_FAIL_PTHREAD_JOIN\n");
        return 22;
    }
    if (shared_counter != 500U
        || r1 != reinterpret_cast<void *>(0x1234ULL)
        || r2 != reinterpret_cast<void *>(0x1234ULL)
        || w1.ObservedFs == 0ULL
        || w2.ObservedFs == 0ULL
        || w1.ObservedFs == w2.ObservedFs
    ) {
        write_str("CPP17_FAIL_PTHREAD_DATA\n");
        return 23;
    }

    // 9. Verify getpid(), stat(), opendir/readdir/closedir, and pipe() + poll(POLLIN/POLLHUP).
    pid_t my_pid = getpid();
    if (my_pid <= 0) {
        write_str("CPP17_FAIL_GETPID\n");
        return 24;
    }
    struct stat st = {};
    if (stat("/HELLO.TXT", &st) != 0
        || !S_ISREG(st.st_mode)
        || st.st_size != 21ULL
    ) {
        write_str("CPP17_FAIL_STAT\n");
        return 25;
    }
    DIR *dir = opendir("/");
    if (!dir) {
        write_str("CPP17_FAIL_OPENDIR\n");
        return 26;
    }
    bool found_hello = false;
    while (struct dirent *ent = readdir(dir)) {
        if (strcmp(ent->d_name, "HELLO.TXT") == 0
            && ent->d_type == DT_REG
        ) {
            found_hello = true;
            break;
        }
    }
    (void)closedir(dir);
    if (!found_hello) {
        write_str("CPP17_FAIL_READDIR\n");
        return 27;
    }
    int pfds[2] = {-1, -1};
    if (pipe(pfds) != 0) {
        write_str("CPP17_FAIL_PIPE\n");
        return 28;
    }
    struct pollfd pipe_pfd = {pfds[0], POLLIN, 0};
    if (poll(&pipe_pfd, 1U, 0) != 0) {
        write_str("CPP17_FAIL_PIPE_EMPTY\n");
        return 29;
    }
    if (write(pfds[1], "PING", 4U) != 4) {
        write_str("CPP17_FAIL_PIPE_WRITE\n");
        return 30;
    }
    if (poll(&pipe_pfd, 1U, 0) != 1
        || (pipe_pfd.revents & POLLIN) == 0
    ) {
        write_str("CPP17_FAIL_PIPE_POLLIN\n");
        return 31;
    }
    char pbuf[8] = {};
    if (read(pfds[0], pbuf, 4U) != 4
        || memcmp(pbuf, "PING", 4U) != 0
    ) {
        write_str("CPP17_FAIL_PIPE_READ\n");
        return 32;
    }
    if (close(pfds[1]) != 0) {
        write_str("CPP17_FAIL_PIPE_CLOSE_W\n");
        return 33;
    }
    if (poll(&pipe_pfd, 1U, 0) != 1
        || (pipe_pfd.revents & POLLHUP) == 0
    ) {
        write_str("CPP17_FAIL_PIPE_POLLHUP\n");
        return 34;
    }
    if (read(pfds[0], pbuf, 4U) != 0
        || close(pfds[0]) != 0
    ) {
        write_str("CPP17_FAIL_PIPE_EOF\n");
        return 35;
    }

    // 10. Verify real C++17 RTTI: typeid(), downcast, bad cast, and MI cross-cast.
    Shape *rtti_box = new RectShape(5U, 6U);
    if (typeid(*rtti_box) != typeid(RectShape)
        || typeid(*rtti_box) == typeid(CircleShape)
    ) {
        delete rtti_box;
        write_str("CPP17_FAIL_TYPEID\n");
        return 36;
    }
    RectShape *as_rect = dynamic_cast<RectShape *>(rtti_box);
    CircleShape *as_circle = dynamic_cast<CircleShape *>(rtti_box);
    if (as_rect == nullptr
        || as_rect->area() != 30U
        || as_circle != nullptr
    ) {
        delete rtti_box;
        write_str("CPP17_FAIL_DYNCAST_SI\n");
        return 37;
    }
    delete rtti_box;

    Shape *mi_shape = new LabelledBox(7U, 8U, "void_widget");
    Named *mi_named = dynamic_cast<Named *>(mi_shape);
    LabelledBox *mi_back = mi_named ? dynamic_cast<LabelledBox *>(mi_named) : nullptr;
    if (mi_named == nullptr
        || strcmp(mi_named->label(), "void_widget") != 0
        || mi_back == nullptr
        || mi_back->area() != 56U
    ) {
        delete mi_shape;
        write_str("CPP17_FAIL_DYNCAST_MI\n");
        return 38;
    }
    delete mi_shape;

    // 11. Verify freestanding C++17 STL: vector<string>, unique_ptr, shared_ptr, function, atomic, mutex.
    std::vector<std::string> items;
    items.emplace_back("window");
    items.emplace_back("button_with_long_label_for_heap_path");
    if (items.size() != 2U
        || items[0] != "window"
        || items[1].find("heap_path") == std::string::npos
    ) {
        write_str("CPP17_FAIL_STL_VEC_STR\n");
        return 39;
    }
    auto uptr = std::make_unique<RectShape>(4U, 9U);
    auto sptr = std::make_shared<RectShape>(3U, 7U);
    auto sptr2 = sptr;
    std::function<uint64_t(uint64_t)> cb = [base = uptr->area()](uint64_t x) {
        return base + x;
    };
    if (sptr.use_count() != 2L
        || cb(sptr2->area()) != 57ULL
    ) {
        write_str("CPP17_FAIL_STL_PTR_FN\n");
        return 40;
    }
    std::mutex stl_mtx;
    std::atomic<uint32_t> stl_atom(0U);
    {
        std::lock_guard<std::mutex> guard(stl_mtx);
        stl_atom.fetch_add(7U);
    }
    if (stl_atom.load() != 7U) {
        write_str("CPP17_FAIL_STL_SYNC\n");
        return 41;
    }

    // 12. Verify std::sort, std::unordered_map, std::thread, and std::condition_variable live in Ring 3.
    std::vector<int> vals;
    vals.push_back(30);
    vals.push_back(10);
    vals.push_back(20);
    std::sort(vals.begin(), vals.end());
    std::unordered_map<std::string, int> kv;
    kv[std::string("min")] = vals[0];
    kv[std::string("max")] = vals[2];
    if (kv[std::string("min")] != 10
        || kv[std::string("max")] != 30
    ) {
        write_str("CPP17_FAIL_STL_MAP\n");
        return 42;
    }
    std::mutex cv_mtx;
    std::condition_variable cv;
    bool job_ready = false;
    int job_result = 0;
    std::thread worker([&]() {
        std::unique_lock<std::mutex> lk(cv_mtx);
        cv.wait(lk, [&]() { return job_ready; });
        job_result = kv[std::string("min")] + kv[std::string("max")];
    });
    {
        std::lock_guard<std::mutex> lk(cv_mtx);
        job_ready = true;
    }
    cv.notify_one();
    worker.join();
    if (job_result != 40) {
        write_str("CPP17_FAIL_STD_THREAD_CV\n");
        return 43;
    }

    // 13. Verify real C++17 exceptions: multi-frame DWARF unwind, RAII destructors, catch(...)+rethrow, polymorphic catch.
    int eh_destroyed = 0;
    bool eh_caught = false;
    try {
        eh_rethrow_layer(&eh_destroyed);
    } catch (const std::exception &e) {
        if (strcmp(e.what(), "void_eh_ok") == 0) {
            eh_caught = true;
        }
    }
    if (!eh_caught
        || eh_destroyed != 2
    ) {
        write_str("CPP17_FAIL_EXCEPTIONS\n");
        return 44;
    }

    // 14. Verify per-thread TLS errno and concurrent multi-thread C++17 exceptions on SMP.
    errno = EPERM;
    std::atomic<uint32_t> mt_eh_ok(0U);
    auto eh_worker = [&](int my_errno) {
        errno = my_errno;
        int local_destroyed = 0;
        for (int i = 0; i < 20; ++i) {
            try {
                eh_rethrow_layer(&local_destroyed);
            } catch (const std::exception &e) {
                if (strcmp(e.what(), "void_eh_ok") == 0) {
                    mt_eh_ok.fetch_add(1U);
                }
            }
        }
        if (errno != my_errno
            || local_destroyed != 40
        ) {
            mt_eh_ok.store(0U);
        }
    };
    std::thread eht1([&]() { eh_worker(EINVAL); });
    std::thread eht2([&]() { eh_worker(ENOMEM); });
    eht1.join();
    eht2.join();
    if (errno != EPERM
        || mt_eh_ok.load() != 40U
    ) {
        write_str("CPP17_FAIL_MT_EH_TLS\n");
        return 45;
    }

    // 15. Verify CLOCK_REALTIME (RTC), blocking nanosleep(), and blocking cross-thread poll() on pipe.
    struct timespec rt = {0, 0};
    if (clock_gettime(CLOCK_REALTIME, &rt) != 0
        || rt.tv_sec < 1700000000LL
    ) {
        write_str("CPP17_FAIL_REALTIME\n");
        return 46;
    }
    struct timespec t_before = {0, 0};
    struct timespec t_after = {0, 0};
    struct timespec sleep_req = {0, 15000000LL};
    (void)clock_gettime(CLOCK_MONOTONIC, &t_before);
    if (nanosleep(&sleep_req, nullptr) != 0) {
        write_str("CPP17_FAIL_NANOSLEEP\n");
        return 47;
    }
    (void)clock_gettime(CLOCK_MONOTONIC, &t_after);
    int64_t elapsed_ms = (t_after.tv_sec - t_before.tv_sec) * 1000LL
        + (t_after.tv_nsec - t_before.tv_nsec) / 1000000LL;
    if (elapsed_ms < 10LL) {
        write_str("CPP17_FAIL_SLEEP_ELAPSED\n");
        return 48;
    }
    int wpipe[2] = {-1, -1};
    if (pipe(wpipe) != 0) {
        write_str("CPP17_FAIL_WPIPE\n");
        return 49;
    }
    std::thread waker([&]() {
        struct timespec wreq = {0, 15000000LL};
        (void)nanosleep(&wreq, nullptr);
        (void)write(wpipe[1], "WAKE", 4U);
    });
    struct pollfd wpfd = {wpipe[0], POLLIN, 0};
    int wready = poll(&wpfd, 1U, 1000);
    waker.join();
    char wbuf[8] = {};
    if (wready != 1
        || (wpfd.revents & POLLIN) == 0
        || read(wpipe[0], wbuf, 4U) != 4
        || memcmp(wbuf, "WAKE", 4U) != 0
    ) {
        (void)close(wpipe[0]);
        (void)close(wpipe[1]);
        write_str("CPP17_FAIL_BLOCKING_POLL\n");
        return 50;
    }
    (void)close(wpipe[0]);
    (void)close(wpipe[1]);

    // 16. Verify lseek (SET/CUR/END), fstat, dup, and fcntl(O_NONBLOCK) on open VFS FD.
    int sfd = open("/HELLO.TXT", O_RDONLY);
    if (sfd <= 0) {
        write_str("CPP17_FAIL_SEEK_OPEN\n");
        return 51;
    }
    struct stat fst = {};
    if (fstat(sfd, &fst) != 0
        || !S_ISREG(fst.st_mode)
        || fst.st_size != 21ULL
    ) {
        (void)close(sfd);
        write_str("CPP17_FAIL_FSTAT\n");
        return 52;
    }
    if (lseek(sfd, 0, SEEK_END) != 21
        || lseek(sfd, -4, SEEK_CUR) != 17
        || lseek(sfd, 0, SEEK_SET) != 0
    ) {
        (void)close(sfd);
        write_str("CPP17_FAIL_LSEEK\n");
        return 53;
    }
    if (fcntl(sfd, F_SETFL, O_NONBLOCK) != 0
        || (fcntl(sfd, F_GETFL) & O_NONBLOCK) == 0
    ) {
        (void)close(sfd);
        write_str("CPP17_FAIL_FCNTL\n");
        return 54;
    }
    int dup_fd = dup(sfd);
    char dbuf[8] = {};
    if (dup_fd <= 0
        || dup_fd == sfd
        || read(dup_fd, dbuf, 4U) != 4
        || dbuf[0] != 'V'
    ) {
        if (dup_fd > 0) {
            (void)close(dup_fd);
        }
        (void)close(sfd);
        write_str("CPP17_FAIL_DUP\n");
        return 55;
    }
    (void)close(dup_fd);
    (void)close(sfd);

    // 17. Verify native C++17 thread_local (.tdata + .tbss via ELF PT_TLS Variant II) across threads.
    if (g_tl_init_val != 42U
        || g_tl_zero_val != 0U
    ) {
        write_str("CPP17_FAIL_TLS_MAIN_INIT\n");
        return 56;
    }
    g_tl_init_val = 100U;
    g_tl_zero_val = 77U;
    std::atomic<uint32_t> tls_threads_ok(0U);
    auto tls_worker = [&](uint32_t tag) {
        if (g_tl_init_val == 42U
            && g_tl_zero_val == 0U
        ) {
            g_tl_init_val += tag;
            g_tl_zero_val = tag * 10U;
            std::this_thread::yield();
            if (g_tl_init_val == 42U + tag
                && g_tl_zero_val == tag * 10U
            ) {
                tls_threads_ok.fetch_add(1U);
            }
        }
    };
    std::thread tlt1([&]() { tls_worker(3U); });
    std::thread tlt2([&]() { tls_worker(5U); });
    tlt1.join();
    tlt2.join();
    if (tls_threads_ok.load() != 2U
        || g_tl_init_val != 100U
        || g_tl_zero_val != 77U
    ) {
        write_str("CPP17_FAIL_TLS_MT\n");
        return 57;
    }

    // 18. Verify FILE* buffered I/O, libm math.h, and setenv/getenv/getcwd.
    FILE *fp = fopen("/HELLO.TXT", "r");
    if (!fp) {
        write_str("CPP17_FAIL_FOPEN\n");
        return 58;
    }
    char line[64] = {};
    if (fseek(fp, 0L, SEEK_END) != 0
        || ftell(fp) != 21L
    ) {
        (void)fclose(fp);
        write_str("CPP17_FAIL_FSEEK\n");
        return 59;
    }
    rewind(fp);
    if (!fgets(line, static_cast<int>(sizeof(line)), fp)
        || line[0] != 'V'
    ) {
        (void)fclose(fp);
        write_str("CPP17_FAIL_FGETS\n");
        return 60;
    }
    (void)fclose(fp);

    if (fabs(sin(M_PI / 6.0) - 0.5) > 1e-9
        || fabs(cos(M_PI / 3.0) - 0.5) > 1e-9
        || fabs(pow(2.0, 10.0) - 1024.0) > 1e-9
        || fabs(sqrt(2.0) - M_SQRT2) > 1e-9
        || floor(-2.3) != -3.0
        || ceil(2.1) != 3.0
    ) {
        write_str("CPP17_FAIL_MATH\n");
        return 61;
    }

    char cwd_buf[64] = {};
    if (setenv("QT_QUICK_BACKEND", "software", 1) != 0
        || !getenv("QT_QUICK_BACKEND")
        || strcmp(getenv("QT_QUICK_BACKEND"), "software") != 0
        || !getcwd(cwd_buf, sizeof(cwd_buf))
        || strcmp(cwd_buf, "/") != 0
    ) {
        write_str("CPP17_FAIL_ENV_CWD\n");
        return 62;
    }
    (void)unsetenv("QT_QUICK_BACKEND");

    // 19. Verify POSIX socket API, inet_pton/inet_ntop, getaddrinfo (numeric), and byte-order helpers.
    struct in_addr ip4 = {};
    char ip_str[INET_ADDRSTRLEN] = {};
    if (inet_pton(AF_INET, "192.168.1.42", &ip4) != 1
        || !inet_ntop(AF_INET, &ip4, ip_str, sizeof(ip_str))
        || strcmp(ip_str, "192.168.1.42") != 0
        || inet_pton(AF_INET, "256.1.1.1", &ip4) != 0
        || inet_pton(AF_INET, "01.2.3.4", &ip4) != 0
        || ntohs(htons(8080U)) != 8080U
    ) {
        write_str("CPP17_FAIL_INET\n");
        return 63;
    }
    struct addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_NUMERICHOST;
    struct addrinfo *ai = nullptr;
    if (getaddrinfo("127.0.0.1", "8080", &hints, &ai) != 0
        || !ai
        || !ai->ai_addr
    ) {
        write_str("CPP17_FAIL_GETADDRINFO\n");
        return 64;
    }
    int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock < 0
        || bind(sock, ai->ai_addr, ai->ai_addrlen) != 0
        || close(sock) != 0
    ) {
        freeaddrinfo(ai);
        write_str("CPP17_FAIL_SOCKET\n");
        return 65;
    }
    freeaddrinfo(ai);

    // 20. Verify POSIX signal/raise, setlocale/localeconv, and honest static dlopen/dlerror.
    if (signal(SIGUSR1, sigusr1_handler) == SIG_ERR
        || raise(SIGUSR1) != 0
        || g_sigusr1_seen != 1
    ) {
        write_str("CPP17_FAIL_SIGNAL\n");
        return 66;
    }
    if (!setlocale(LC_ALL, "C")
        || setlocale(LC_ALL, "xx_UNSUPPORTED") != nullptr
        || strcmp(localeconv()->decimal_point, ".") != 0
    ) {
        write_str("CPP17_FAIL_LOCALE\n");
        return 67;
    }
    if (dlopen("libnone.so", RTLD_NOW) != nullptr
        || dlerror() == nullptr
    ) {
        write_str("CPP17_FAIL_DLFCN\n");
        return 68;
    }

    char msg[128];
    (void)snprintf(
        msg,
        sizeof(msg),
        "CPP17_RING3_OK (%ux%u, mt=%u, pid=%lld, rtti=1, stl=2, eh=2, bpoll=1, fdops=1, tls=1, qt60=3)\n",
        dinfo.Width,
        dinfo.Height,
        shared_counter,
        static_cast<long long>(my_pid)
    );
    write_str(msg);
    return 0;
}
