#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#define VOIDC_STL_HOST_TEST 1
#define VOIDC_STD_NS void_std

#include "userspace/libc/include/c++/utility"
#include "userspace/libc/include/c++/memory"
#include "userspace/libc/include/c++/vector"
#include "userspace/libc/include/c++/string"
#include "userspace/libc/include/c++/functional"
#include "userspace/libc/include/c++/atomic"
#include "userspace/libc/include/c++/algorithm"
#include "userspace/libc/include/c++/unordered_map"

namespace {

int g_live_objects = 0;

struct TrackedObj {
    int Value;

    TrackedObj() : Value(0) {
        ++g_live_objects;
    }

    explicit TrackedObj(int v) : Value(v) {
        ++g_live_objects;
    }

    TrackedObj(const TrackedObj &o) : Value(o.Value) {
        ++g_live_objects;
    }

    TrackedObj(TrackedObj &&o) noexcept : Value(o.Value) {
        o.Value = -1;
        ++g_live_objects;
    }

    TrackedObj &operator=(const TrackedObj &o) {
        Value = o.Value;
        return *this;
    }

    TrackedObj &operator=(TrackedObj &&o) noexcept {
        Value = o.Value;
        o.Value = -1;
        return *this;
    }

    ~TrackedObj() {
        --g_live_objects;
    }
};

struct BaseNode {
    virtual ~BaseNode() {
        --g_live_objects;
    }

    BaseNode() {
        ++g_live_objects;
    }

    virtual int kind() const {
        return 1;
    }
};

struct DerivedNode final : public BaseNode {
    int Tag;

    explicit DerivedNode(int t) : Tag(t) {}

    int kind() const override {
        return 2;
    }
};

// ====== test_smart_pointers ======

void test_smart_pointers() {
    assert(g_live_objects == 0);
    {
        auto u1 = void_std::make_unique<DerivedNode>(42);
        assert(u1 && u1->Tag == 42 && u1->kind() == 2);
        void_std::unique_ptr<BaseNode> base = void_std::move(u1);
        assert(!u1 && base && base->kind() == 2);
        assert(g_live_objects == 1);
    }
    assert(g_live_objects == 0);

    {
        void_std::unique_ptr<TrackedObj[]> arr(new TrackedObj[5]);
        assert(g_live_objects == 5);
        arr[3].Value = 99;
        assert(arr[3].Value == 99);
    }
    assert(g_live_objects == 0);

    {
        auto s1 = void_std::make_shared<DerivedNode>(77);
        assert(s1.use_count() == 1L);
        void_std::shared_ptr<BaseNode> s2 = s1;
        assert(s1.use_count() == 2L && s2.use_count() == 2L);
        assert(s2->kind() == 2);
        s1.reset();
        assert(!s1 && s2.use_count() == 1L);
        assert(g_live_objects == 1);
    }
    assert(g_live_objects == 0);
}

// ====== test_vector ======

void test_vector() {
    assert(g_live_objects == 0);
    {
        void_std::vector<TrackedObj> v;
        assert(v.empty());
        for (int i = 0; i < 64; ++i) {
            v.emplace_back(i);
        }
        assert(v.size() == 64U);
        assert(g_live_objects == 64);

        // Self-aliasing push_back during reallocation.
        v.reserve(64U);
        v.push_back(v[0]);
        assert(v.size() == 65U);
        assert(v.back().Value == 0);

        // Erase middle element.
        auto it = v.erase(v.begin() + 10);
        assert(it->Value == 11);
        assert(v.size() == 64U);

        // Copy & move semantics.
        void_std::vector<TrackedObj> copy(v);
        assert(copy.size() == 64U && copy[0].Value == 0);
        void_std::vector<TrackedObj> moved(void_std::move(copy));
        assert(copy.empty() && moved.size() == 64U);

        moved.resize(10U);
        assert(moved.size() == 10U);
        moved.clear();
        assert(moved.empty());
    }
    assert(g_live_objects == 0);
}

// ====== test_string ======

void test_string() {
    // SSO path (<= 23 bytes).
    void_std::string s("voidos");
    assert(s.size() == 6U);
    assert(s.capacity() == void_std::string::SSO_CAP);
    assert(s == "voidos");

    // Self-append inside SSO, then growing onto heap.
    s += s;
    assert(s == "voidosvoidos");
    s += s;
    assert(s == "voidosvoidosvoidosvoidos");
    assert(s.size() == 24U);
    assert(s.capacity() >= 24U);

    // Self-append on heap.
    s += s;
    assert(s.size() == 48U);
    assert(s.find("osvo") == 4U);
    assert(s.find('z') == void_std::string::npos);
    assert(s.substr(6U, 6U) == "voidos");

    // operator+ and vector<string>.
    void_std::string full = void_std::string("hello") + " " + void_std::string("world");
    assert(full == "hello world");

    void_std::vector<void_std::string> names;
    for (int i = 0; i < 100; ++i) {
        names.emplace_back("widget_item_long_name_exceeding_sso");
    }
    assert(names.size() == 100U);
    assert(names[99] == "widget_item_long_name_exceeding_sso");
}

// ====== test_function_and_atomic ======

void test_function_and_atomic() {
    assert(g_live_objects == 0);
    {
        TrackedObj cap(10);
        void_std::function<int(int)> fn = [cap](int x) {
            return cap.Value + x;
        };
        assert(static_cast<bool>(fn));
        assert(fn(5) == 15);
        void_std::function<int(int)> copy = fn;
        assert(copy(7) == 17);
        void_std::function<int(int)> moved = void_std::move(copy);
        assert(!copy && moved(3) == 13);
        moved = nullptr;
        assert(!moved);
    }
    assert(g_live_objects == 0);

    void_std::atomic<uint32_t> a32(10U);
    assert(a32.load() == 10U);
    assert(a32.fetch_add(5U) == 10U);
    assert(a32.load() == 15U);
    uint32_t exp = 15U;
    assert(a32.compare_exchange_strong(exp, 20U));
    assert(a32.load() == 20U);
    exp = 99U;
    assert(!a32.compare_exchange_strong(exp, 30U));
    assert(exp == 20U);

    void_std::atomic<uint64_t> a64(100ULL);
    assert(++a64 == 101ULL);
    assert(--a64 == 100ULL);
}

// ====== test_algorithm_and_map ======

void test_algorithm_and_map() {
    assert(void_std::min(3, 7) == 3);
    assert(void_std::max(3, 7) == 7);
    assert(void_std::clamp(15, 0, 10) == 10);
    assert(void_std::clamp(-5, 0, 10) == 0);

    void_std::vector<int> nums;
    int raw[8] = {42, 7, 19, 3, 99, 7, 1, 25};
    for (int i = 0; i < 8; ++i) {
        nums.push_back(raw[i]);
    }
    void_std::sort(nums.begin(), nums.end());
    for (size_t i = 1U; i < nums.size(); ++i) {
        assert(nums[i - 1U] <= nums[i]);
    }
    assert(nums[0] == 1 && nums[7] == 99);
    auto lb = void_std::lower_bound(nums.begin(), nums.end(), 19);
    assert(lb != nums.end() && *lb == 19);
    auto new_end = void_std::remove_if(nums.begin(), nums.end(), [](int x) {
        return x == 7;
    });
    assert(static_cast<size_t>(new_end - nums.begin()) == 6U);

    assert(g_live_objects == 0);
    {
        void_std::unordered_map<void_std::string, TrackedObj> map;
        char kbuf[32];
        for (int i = 0; i < 200; ++i) {
            snprintf(kbuf, sizeof(kbuf), "key_%d", i);
            map.insert_or_assign(void_std::string(kbuf), TrackedObj(i * 3));
        }
        assert(map.size() == 200U);
        assert(g_live_objects == 200);
        assert(map.contains(void_std::string("key_123")));
        assert(map.find(void_std::string("key_123"))->second.Value == 369);

        // Erase half (creates tombstones), then reinsert new keys.
        for (int i = 0; i < 100; ++i) {
            snprintf(kbuf, sizeof(kbuf), "key_%d", i);
            assert(map.erase(void_std::string(kbuf)) == 1U);
        }
        assert(map.size() == 100U);
        assert(g_live_objects == 100);
        assert(!map.contains(void_std::string("key_0")));
        assert(map.contains(void_std::string("key_199")));

        for (int i = 200; i < 260; ++i) {
            snprintf(kbuf, sizeof(kbuf), "key_%d", i);
            map[void_std::string(kbuf)] = TrackedObj(i);
        }
        assert(map.size() == 160U);
        assert(g_live_objects == 160);

        size_t iter_count = 0U;
        for (auto it = map.begin(); it != map.end(); ++it) {
            ++iter_count;
        }
        assert(iter_count == 160U);

        void_std::unordered_map<void_std::string, TrackedObj> copy(map);
        assert(copy.size() == 160U);
        void_std::unordered_map<void_std::string, TrackedObj> moved(void_std::move(copy));
        assert(copy.empty() && moved.size() == 160U);
    }
    assert(g_live_objects == 0);
}

} // namespace

// ====== main ======

int main() {
    test_smart_pointers();
    test_vector();
    test_string();
    test_function_and_atomic();
    test_algorithm_and_map();
    puts("USERSPACE_LIBC_STL_HOST_OK");
    return 0;
}
