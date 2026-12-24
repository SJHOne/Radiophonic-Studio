#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace tape
{
constexpr double pi = 3.14159265358979323846;
constexpr double density = 6400.0;      // tape samples per inch: 96 kHz at 15 ips
constexpr int pageSize = 8192;          // 1.28 inches

inline int64_t inches (double in) { return (int64_t) std::llround (in * density); }

/** A short stretch of recorded tape. Shared by every edit that includes it, and copied on first write. */
struct Page
{
    std::atomic<int> refs { 1 };
    std::array<float, pageSize> data;
};

/** Counted reference. Copying or destroying these is for control threads; the audio thread uses PagePool. */
class PageRef
{
public:
    PageRef() = default;
    explicit PageRef (Page* adopted) : page (adopted) {}
    PageRef (const PageRef& o) : page (o.page) { if (page) page->refs.fetch_add (1, std::memory_order_relaxed); }
    PageRef (PageRef&& o) noexcept : page (o.page) { o.page = nullptr; }
    PageRef& operator= (PageRef o) noexcept { std::swap (page, o.page); return *this; }
    ~PageRef() { if (page && page->refs.fetch_sub (1, std::memory_order_acq_rel) == 1) delete page; }

    Page* page = nullptr;
};

/** Erased tape: one silent page shared by all blank tape, so a full blank reel costs almost nothing. */
inline const PageRef& blankPage()
{
    static const PageRef blank = [] { auto* p = new Page; p->data.fill (0.0f); return PageRef (p); }();
    return blank;
}

/** Single-producer, single-consumer queue of pages. */
class PageQueue
{
public:
    explicit PageQueue (size_t capacity) : slots (capacity + 1) {}
    bool push (Page* p)
    {
        const auto w = tail.load (std::memory_order_relaxed), next = (w + 1) % slots.size();
        if (next == head.load (std::memory_order_acquire)) return false;
        slots[w] = p;
        tail.store (next, std::memory_order_release);
        return true;
    }
    Page* pop()
    {
        const auto r = head.load (std::memory_order_relaxed);
        if (r == tail.load (std::memory_order_acquire)) return nullptr;
        auto* p = slots[r];
        head.store ((r + 1) % slots.size(), std::memory_order_release);
        return p;
    }
private:
    std::vector<Page*> slots;
    std::atomic<size_t> head { 0 }, tail { 0 };
};

/** Gives the audio thread ready-made pages and takes back dead ones, so it never allocates or frees.
    One control thread must call service() regularly while recording. */
class PagePool
{
public:
    explicit PagePool (size_t pages = 256) : fresh (pages), dead (pages * 2) { service(); }
    ~PagePool()
    {
        while (auto* p = fresh.pop()) delete p;
        while (auto* p = dead.pop()) delete p;
    }
    PagePool (const PagePool&) = delete;
    PagePool& operator= (const PagePool&) = delete;

    /** Control thread. */
    void service()
    {
        while (auto* p = dead.pop()) { p->refs.store (1); if (! fresh.push (p)) delete p; }
        for (;;)
        {
            auto* p = new Page;
            p->data.fill (0.0f);     // touch the memory now, not on the audio thread
            if (! fresh.push (p)) { delete p; break; }
        }
    }

    /** Audio thread. Makes a page safe to write; false if the pool has run dry. */
    bool makeWritable (PageRef& ref)
    {
        if (ref.page->refs.load (std::memory_order_acquire) == 1) return true;
        auto* copy = fresh.pop();
        if (copy == nullptr) { missed.fetch_add (1, std::memory_order_relaxed); return false; }
        copy->data = ref.page->data;
        release (ref.page);
        ref.page = copy;
        return true;
    }

    /** Audio thread. */
    void release (Page* p)
    {
        if (p->refs.fetch_sub (1, std::memory_order_acq_rel) == 1 && ! dead.push (p))
            missed.fetch_add (1, std::memory_order_relaxed);     // leaked rather than freed here
    }

    std::atomic<int> missed { 0 };       // lost writes; should stay zero

private:
    PageQueue fresh, dead;
};
}
