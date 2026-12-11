#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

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

// ====== Shape (polymorphic vtable check) ======

class Shape {
public:
    virtual ~Shape() = default;
    virtual uint64_t area() const = 0;
};

class Rect final : public Shape {
public:
    Rect(uint64_t w, uint64_t h) : width_(w), height_(h) {}

    uint64_t area() const override {
        return width_ * height_;
    }

private:
    uint64_t width_;
    uint64_t height_;
};

// ====== write_str ======

void write_str(const char *s) {
    (void)write(STDOUT_FILENO, s, strlen(s));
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
    Shape *box = new Rect(16U, 24U);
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

    write_str("CPP17_RING3_OK\n");
    return 0;
}
