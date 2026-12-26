// Real-time handoff prototype: how AI/UI edits reach the audio thread
// without locks, allocations or zipper noise.
//
//  * Scalar params: std::atomic<float> targets (what JUCE's APVTS does), read
//    once per block, smoothed per sample in the log domain for Hz params.
//  * Structural edits (mod matrix, 512 KB wavetables): built on the AI thread,
//    sent as pointers through a lock-free SPSC queue, swapped in by the audio
//    thread, and the OLD object is sent back through a second SPSC queue so it
//    is freed on the AI thread, never in the audio callback.
//
// Checks: allocations inside the audio callback (must be 0), callback timing
// vs the 128-frame @ 48 kHz deadline, per-sample smoothing bound, ordering /
// no loss in the queue, and (with -fsanitize=thread / address) races & leaks.
#define _USE_MATH_DEFINES  // M_PI on MSVC
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <thread>
#include <vector>

// ------------------------------------------------ allocation tripwire
static std::atomic<long> g_audioAllocs{0};
#if defined(__SANITIZE_THREAD__)
#define RT_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define RT_TSAN 1
#endif
#endif
#if RT_TSAN
// TSan's runtime owns operator new: count through its allocator hook instead (sees malloc too).
#include <pthread.h>
#include <sanitizer/allocator_interface.h>
// A pthread key, not a thread_local: on macOS a thread's first touch of one calls malloc, whose hook
// this is, so it would recurse for ever.
static const pthread_key_t g_inAudio = [] { pthread_key_t k{}; pthread_key_create(&k, nullptr); return k; }();
static void setInAudio(bool on) { pthread_setspecific(g_inAudio, on ? &g_inAudio : nullptr); }
static void onMalloc(const volatile void*, std::size_t) {
    if (pthread_getspecific(g_inAudio)) g_audioAllocs.fetch_add(1, std::memory_order_relaxed);
}
static void onFree(const volatile void*) {}
static const int g_hooks = __sanitizer_install_malloc_and_free_hooks(onMalloc, onFree);
#else
static thread_local bool g_inAudio = false;
static void setInAudio(bool on) { g_inAudio = on; }
void* operator new(std::size_t n) {
    if (g_inAudio) g_audioAllocs.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
#endif

// ------------------------------------------------ SPSC queue
template <typename T, size_t N>
class Spsc {
    static_assert((N & (N - 1)) == 0, "N must be a power of two");
    std::array<T, N> buf_{};
    alignas(64) std::atomic<size_t> head_{0};  // written by consumer
    alignas(64) std::atomic<size_t> tail_{0};  // written by producer
public:
    bool push(const T& v) {
        size_t t = tail_.load(std::memory_order_relaxed);
        if (t - head_.load(std::memory_order_acquire) == N) return false;
        buf_[t & (N - 1)] = v;
        tail_.store(t + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& out) {
        size_t h = head_.load(std::memory_order_relaxed);
        if (h == tail_.load(std::memory_order_acquire)) return false;
        out = buf_[h & (N - 1)];
        head_.store(h + 1, std::memory_order_release);
        return true;
    }
};

// ------------------------------------------------ engine-side data
constexpr int kSR = 48000, kBlock = 128, kTable = 2048, kFrames = 64, kRoutes = 16;
struct Route { int src; int dst; float amount; };
struct ModMatrix { std::array<Route, kRoutes> r{}; int n = 0; long seq = 0; };
struct Wavetable { std::vector<float> data; long seq = 0;
    explicit Wavetable(long s, float harm) : data(size_t(kTable) * kFrames), seq(s) {
        for (int f = 0; f < kFrames; ++f) for (int i = 0; i < kTable; ++i) {
            double x = double(i) / kTable;
            data[size_t(f) * kTable + i] = float(std::sin(2 * M_PI * x) + harm * f / kFrames * std::sin(6 * M_PI * x)) * 0.5f;
        }
    }
};
struct Msg { int kind; void* ptr; };  // 0 = ModMatrix, 1 = Wavetable

enum P { CUTOFF, RES, LEVEL, WTPOS, LFO_RATE, NPARAMS };
std::array<std::atomic<float>, NPARAMS> g_target;
Spsc<Msg, 64> g_toAudio, g_toGarbage;

struct AudioState {
    ModMatrix* mm = nullptr; Wavetable* wt = nullptr;
    double phase = 0, lfoPhase = 0; float lp1 = 0, lp2 = 0;
    float logCut = std::log2(8000.f), level = 0.5f, wtpos = 0.f;
    long lastMmSeq = -1, lastWtSeq = -1, orderErrors = 0, swaps = 0, garbageFull = 0;
    double maxLogStep = 0; float out = 0;
};

static void audioCallback(AudioState& s, float* buf) {
    setInAudio(true);
    Msg m;
    while (g_toAudio.pop(m)) {  // swap in new structures, send old ones back
        if (m.kind == 0) { auto* n = (ModMatrix*)m.ptr; if (n->seq <= s.lastMmSeq) ++s.orderErrors; s.lastMmSeq = n->seq;
            if (s.mm && !g_toGarbage.push({0, s.mm})) ++s.garbageFull; s.mm = n; }
        else { auto* n = (Wavetable*)m.ptr; if (n->seq <= s.lastWtSeq) ++s.orderErrors; s.lastWtSeq = n->seq;
            if (s.wt && !g_toGarbage.push({1, s.wt})) ++s.garbageFull; s.wt = n; }
        ++s.swaps;
    }
    const float tgtLogCut = std::log2(std::clamp(g_target[CUTOFF].load(std::memory_order_relaxed), 20.f, 20000.f));
    const float tgtLevel = g_target[LEVEL].load(std::memory_order_relaxed);
    const float tgtPos = g_target[WTPOS].load(std::memory_order_relaxed);
    const float lfoRate = g_target[LFO_RATE].load(std::memory_order_relaxed);
    const float res = g_target[RES].load(std::memory_order_relaxed);
    const float a = 1.f - std::exp(-1.f / (0.020f * kSR));  // 20 ms smoothing
    const float f0 = 110.f;
    for (int i = 0; i < kBlock; ++i) {
        float prev = s.logCut;
        s.logCut += a * (tgtLogCut - s.logCut);
        s.maxLogStep = std::max<double>(s.maxLogStep, std::fabs(s.logCut - prev));
        s.level += a * (tgtLevel - s.level);
        s.wtpos += a * (tgtPos - s.wtpos);
        float lfo = float(std::sin(2 * M_PI * s.lfoPhase));
        s.lfoPhase += lfoRate / kSR; if (s.lfoPhase >= 1) s.lfoPhase -= 1;
        float modCut = 0, modPos = 0;
        if (s.mm) for (int r = 0; r < s.mm->n; ++r) {
            const Route& rt = s.mm->r[r];
            if (rt.dst == CUTOFF) modCut += rt.amount * lfo * 6.6f;  // octaves
            if (rt.dst == WTPOS) modPos += rt.amount * lfo;
        }
        float sample = 0;
        if (s.wt) {
            float pos = std::clamp(s.wtpos + modPos, 0.f, 1.f) * (kFrames - 1);
            int fi = std::min(int(pos), kFrames - 2); float ff = pos - fi;
            double ph = s.phase * kTable; int j = int(ph) & (kTable - 1); int j1 = (j + 1) & (kTable - 1); float jf = float(ph - std::floor(ph));
            const float* t0 = &s.wt->data[size_t(fi) * kTable];
            const float* t1 = t0 + kTable;
            float v0 = t0[j] + (t0[j1] - t0[j]) * jf, v1 = t1[j] + (t1[j1] - t1[j]) * jf;
            sample = v0 + (v1 - v0) * ff;
        }
        s.phase += f0 / kSR; if (s.phase >= 1) s.phase -= 1;
        float fc = std::exp2(std::clamp(s.logCut + modCut, 4.3f, 14.2f));
        float g = 1.f - std::exp(-2.f * float(M_PI) * fc / kSR);
        float fb = res * 0.9f;
        s.lp1 += g * (sample - fb * s.lp2 - s.lp1);
        s.lp2 += g * (s.lp1 - s.lp2);
        buf[i] = s.lp2 * s.level;
    }
    s.out = buf[kBlock - 1];
    setInAudio(false);
}

int main(int argc, char** argv) {
    const bool paced = argc > 1 && std::strcmp(argv[1], "paced") == 0;
    const double seconds = argc > 2 ? std::atof(argv[2]) : 3.0;
    const long blocks = long(seconds * kSR / kBlock);
    g_target[CUTOFF] = 8000; g_target[RES] = 0.2f; g_target[LEVEL] = 0.5f; g_target[WTPOS] = 0; g_target[LFO_RATE] = 1;

    std::atomic<bool> stop{false};
    std::atomic<long> paramWrites{0}, structSent{0}, structDropped{0}, freed{0};

    // AI / message thread: hammers params and swaps structures.
    std::thread ai([&] {
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> u(0, 1);
        long seq = 0;
        auto drain = [&] { Msg m; while (g_toGarbage.pop(m)) { if (m.kind == 0) delete (ModMatrix*)m.ptr; else delete (Wavetable*)m.ptr; ++freed; } };
        while (!stop.load()) {
            for (int k = 0; k < 50; ++k) {
                g_target[CUTOFF].store(u(rng) < 0.5f ? 100.f : 10000.f, std::memory_order_relaxed);  // worst-case jumps
                g_target[WTPOS].store(u(rng), std::memory_order_relaxed);
                g_target[LEVEL].store(u(rng), std::memory_order_relaxed);
                paramWrites += 3;
            }
            ++seq;
            auto* mm = new ModMatrix; mm->seq = seq; mm->n = 2;
            mm->r[0] = {0, CUTOFF, u(rng) - 0.5f}; mm->r[1] = {0, WTPOS, u(rng) * 0.3f};
            if (g_toAudio.push({0, mm})) ++structSent; else { delete mm; ++structDropped; }
            if (seq % 10 == 0) {
                auto* wt = new Wavetable(seq, u(rng));
                if (g_toAudio.push({1, wt})) ++structSent; else { delete wt; ++structDropped; }
            }
            drain();
            std::this_thread::sleep_for(std::chrono::microseconds(paced ? 500 : 50));
        }
        drain();
    });

    AudioState st;
    std::vector<float> buf(kBlock);
    std::vector<double> times; times.reserve(blocks);
    const auto period = std::chrono::nanoseconds(long(1e9 * kBlock / kSR));
    auto next = std::chrono::steady_clock::now();
    for (long b = 0; b < blocks; ++b) {
        auto t0 = std::chrono::steady_clock::now();
        audioCallback(st, buf.data());
        auto t1 = std::chrono::steady_clock::now();
        times.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        if (paced) { next += period; std::this_thread::sleep_until(next); }
    }
    stop = true; ai.join();
    // final cleanup of objects the audio thread still owns
    Msg m; while (g_toAudio.pop(m)) { if (m.kind == 0) delete (ModMatrix*)m.ptr; else delete (Wavetable*)m.ptr; }
    delete st.mm; delete st.wt;

    std::sort(times.begin(), times.end());
    const double budget = 1e6 * kBlock / kSR;
    long misses = std::count_if(times.begin(), times.end(), [&](double t) { return t > budget; });
    std::printf("{\"mode\":\"%s\",\"blocks\":%ld,\"budget_us\":%.1f,\"median_us\":%.2f,\"p99_us\":%.2f,\"p999_us\":%.2f,"
                "\"max_us\":%.2f,\"deadline_misses\":%ld,\"audio_thread_allocs\":%ld,\"param_writes\":%ld,"
                "\"structs_sent\":%ld,\"structs_dropped_queue_full\":%ld,\"swaps\":%ld,\"freed_off_audio_thread\":%ld,"
                "\"order_errors\":%ld,\"garbage_queue_full\":%ld,\"max_log2_cutoff_step_per_sample\":%.5f,\"out\":%.4f}\n",
                paced ? "paced" : "flat-out", blocks, budget, times[times.size() / 2], times[size_t(times.size() * 0.99)],
                times[size_t(times.size() * 0.999)], times.back(), misses, g_audioAllocs.load(), paramWrites.load(),
                structSent.load(), structDropped.load(), st.swaps, freed.load(), st.orderErrors, st.garbageFull, st.maxLogStep, st.out);
    bool ok = g_audioAllocs.load() == 0 && st.orderErrors == 0 && st.garbageFull == 0;
    return ok ? 0 : 1;
}
