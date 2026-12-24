#pragma once
#include "Pages.h"

namespace tape
{
/** Half the length of tape over which a cut at this angle runs, in tape samples.
    90 degrees is straight across; 45 on quarter-inch tape spreads the join over 0.25 inch. */
inline int64_t halfCut (double degrees, double tapeWidthInches = 0.25)
{
    if (degrees >= 90.0) return 0;
    return inches (0.5 * tapeWidthInches / std::tan (std::max (5.0, degrees) * pi / 180.0));
}

/** One uncut piece within a strip. Its slanted ends reach past its nominal start and end. */
struct Segment
{
    std::vector<PageRef> pages;
    int64_t origin = 0;               // position in pages of the segment's sample 0 (in recorded direction)
    int64_t length = 0;
    int64_t startHalf = 0, endHalf = 0;
    bool reversed = false;

    /** Position in pages of sample i, counted in playing direction; may reach into the slanted ends. */
    int64_t index (int64_t i) const { return origin + (reversed ? length - 1 - i : i); }
    bool holds (int64_t i) const { const auto k = index (i); return k >= 0 && k < (int64_t) pages.size() * pageSize; }
    float get (int64_t i) const
    {
        const auto k = index (i);
        return pages[(size_t) (k / pageSize)].page->data[(size_t) (k % pageSize)];
    }

    /** Share of the tape's width this segment occupies at sample i. */
    float weight (int64_t i) const
    {
        return ramp (i, startHalf) * ramp (length - 1 - i, endHalf);
    }

    /** Samples from..to, sharing pages with this one. */
    Segment part (int64_t from, int64_t to, int64_t newStartHalf, int64_t newEndHalf) const
    {
        Segment s;
        s.length = to - from; s.startHalf = newStartHalf; s.endHalf = newEndHalf; s.reversed = reversed;
        const int64_t limit = (int64_t) pages.size() * pageSize;
        int64_t lo = index (reversed ? to - 1 + newEndHalf : from - newStartHalf);
        int64_t hi = index (reversed ? from - newStartHalf : to - 1 + newEndHalf);
        lo = std::clamp<int64_t> (lo, 0, limit - 1);
        hi = std::clamp<int64_t> (hi, lo, limit - 1);
        s.pages.assign (pages.begin() + (ptrdiff_t) (lo / pageSize), pages.begin() + (ptrdiff_t) (hi / pageSize + 1));
        s.origin = index (reversed ? to - 1 : from) - lo / pageSize * pageSize;
        return s;
    }

private:
    static float ramp (int64_t fromEdge, int64_t half)
    {
        if (half == 0) return fromEdge >= 0 ? 1.0f : 0.0f;
        return std::clamp (((float) fromEdge + 0.5f + (float) half) / (2.0f * (float) half), 0.0f, 1.0f);
    }
};

/** A length of tape, measured in tape samples rather than time. Editing is for control threads and
    shares pages, so copies are cheap and make a natural undo history. */
class Strip
{
public:
    Strip() = default;

    static Strip blank (double lengthInches)
    {
        Strip s;
        Segment g;
        g.length = std::max<int64_t> (1, inches (lengthInches));
        g.pages.assign ((size_t) ((g.length + pageSize - 1) / pageSize), blankPage());
        s.append (std::move (g));
        return s;
    }

    static Strip fromSamples (const std::vector<float>& x)
    {
        Strip s;
        if (x.empty()) return s;
        Segment g;
        g.length = (int64_t) x.size();
        for (size_t at = 0; at < x.size(); at += pageSize)
        {
            auto* p = new Page;
            p->data.fill (0.0f);
            std::copy_n (x.begin() + (ptrdiff_t) at, std::min<size_t> (pageSize, x.size() - at), p->data.begin());
            g.pages.emplace_back (p);
        }
        s.append (std::move (g));
        return s;
    }

    int64_t length() const { return starts.empty() ? 0 : starts.back() + segments.back().length; }
    double lengthInches() const { return (double) length() / density; }
    size_t numSegments() const { return segments.size(); }
    bool isLoop() const { return loop; }
    /** The very same tape: pieces of the same pages, joined in the same way. Quick, as no sound is compared. */
    bool sharesAllWith (const Strip& o) const
    {
        return loop == o.loop && std::equal (segments.begin(), segments.end(), o.segments.begin(), o.segments.end(), [] (const Segment& a, const Segment& b)
        {
            return a.origin == b.origin && a.length == b.length && a.startHalf == b.startHalf && a.endHalf == b.endHalf && a.reversed == b.reversed
                && std::equal (a.pages.begin(), a.pages.end(), b.pages.begin(), b.pages.end(), [] (const PageRef& x, const PageRef& y) { return x.page == y.page; });
        });
    }

    /** Length up to the last page that has ever been recorded on; the rest is blank tape. */
    int64_t usedLength() const
    {
        const auto* blank = blankPage().page;
        for (size_t n = segments.size(); n-- > 0;)
        {
            const auto& g = segments[n];
            int64_t used = 0;
            for (int64_t i = 0; i < g.length; i = std::min (g.length, i + pageSize))
                if (g.pages[(size_t) (g.index (i) / pageSize)].page != blank) used = std::min (g.length, i + pageSize);
            if (g.length > 0 && g.pages[(size_t) (g.index (g.length - 1) / pageSize)].page != blank) used = g.length;
            if (used > 0) return starts[n] + used;
        }
        return 0;
    }

    /** Where the pieces meet. */
    const std::vector<int64_t>& joins() const { return starts; }

    // Editing -----------------------------------------------------------------------------------

    /** The tape between two cuts. The rest is untouched, as this strip keeps its own copy. */
    Strip piece (int64_t from, int64_t to, double startAngle = 45, double endAngle = 45) const
    {
        from = std::clamp<int64_t> (from, 0, length());
        to = std::clamp<int64_t> (to, from, length());
        Strip s;
        if (to == from) return s;
        if (loop)
        {
            // Unroll three laps, so that cuts at the join have tape on both sides.
            Strip laps;
            for (int lap = 0; lap < 3; ++lap)
                for (auto& g : segments) laps.append (g);
            return laps.piece (from + length(), to + length(), startAngle, endAngle);
        }
        // Exactly at an existing join, the pieces are parted there and keep the ends they were cut with.
        const auto atJoin = [this] (int64_t x) { return std::binary_search (starts.begin(), starts.end(), x); };
        const auto hs = from > 0 && ! atJoin (from) ? halfCut (startAngle) : (int64_t) -1;
        const auto he = to < length() && ! atJoin (to) ? halfCut (endAngle) : (int64_t) -1;

        // A cut running through an existing splice: rebuild that stretch as one segment first.
        const Strip* source = this;
        Strip healed;
        for (auto cut : { std::make_pair (from, hs), std::make_pair (to, he) })
            if (cut.second >= 0 && source->boundaryNear (cut.first, cut.second))
            {
                healed = source->heal (cut.first - cut.second, cut.first + cut.second + 1);
                source = &healed;
            }

        for (size_t n = 0; n < source->segments.size(); ++n)
        {
            const auto& g = source->segments[n];
            const auto a = std::max (from, source->starts[n]), b = std::min (to, source->starts[n] + g.length);
            if (a >= b) continue;
            const bool cutsStart = a == from && hs >= 0, cutsEnd = b == to && he >= 0;
            s.append (g.part (a - source->starts[n], b - source->starts[n],
                              cutsStart ? hs : a == source->starts[n] ? g.startHalf : 0,
                              cutsEnd ? he : b == source->starts[n] + g.length ? g.endHalf : 0));
        }
        return s;
    }

    /** Tapes joined end to end. */
    static Strip join (const Strip& a, const Strip& b)
    {
        Strip s;
        for (auto* from : { &a, &b })
            for (auto& g : from->segments) s.append (g);
        return s;
    }

    /** Joins the ends to make a loop. */
    Strip looped() const { Strip s (*this); s.loop = s.length() > 0; return s; }

    /** Turned end for end, so it plays backwards. */
    Strip turnedOver() const
    {
        Strip s;
        for (auto g = segments.rbegin(); g != segments.rend(); ++g)
        {
            Segment r (*g);
            r.reversed = ! r.reversed;
            std::swap (r.startHalf, r.endHalf);
            s.append (std::move (r));
        }
        s.loop = loop;
        return s;
    }

    // Reading and writing -----------------------------------------------------------------------

    /** Maps any position onto the tape: round and round for a loop. False when off the end. */
    bool locate (int64_t& x) const
    {
        const auto len = length();
        if (len == 0) return false;
        if (loop) { x %= len; if (x < 0) x += len; return true; }
        return x >= -maxHalf && x < len + maxHalf;
    }

    /** The page under x, to tell whether a stretch of tape has changed; null off the end. Only comparable while both tapes are kept. */
    const Page* pageAt (int64_t x, size_t& hint) const
    {
        if (! locate (x)) return nullptr;
        const auto n = find (x, hint); const auto i = x - starts[n];
        return segments[n].holds (i) ? segments[n].pages[(size_t) (segments[n].index (i) / pageSize)].page : nullptr;
    }

    /** hint remembers the last segment used, making steady movement quick. */
    float read (int64_t x, size_t& hint) const
    {
        if (! locate (x)) return 0.0f;
        const auto n = find (x, hint);
        const auto& g = segments[n];
        const auto i = x - starts[n];
        if (i >= maxHalf && i < g.length - maxHalf) return g.get (i);
        float sum = 0;
        visit (x, n, [&] (size_t k, int64_t at) { sum += segments[k].weight (at) * segments[k].get (at); });
        return sum;
    }

    /** Audio thread. Replaces the tape at x with f(what was there), on both sides of any splice. */
    template <typename F>
    void write (int64_t x, size_t& hint, PagePool& pool, F&& f)
    {
        if (! locate (x)) return;
        visit (x, find (x, hint), [&] (size_t k, int64_t at)
        {
            auto& g = segments[k];
            const auto i = g.index (at);
            auto& ref = g.pages[(size_t) (i / pageSize)];
            if (pool.makeWritable (ref))
            {
                auto& v = ref.page->data[(size_t) (i % pageSize)];
                v = f (v);
            }
        });
    }

    std::vector<float> samples() const
    {
        std::vector<float> out ((size_t) length());
        size_t hint = 0;
        for (size_t i = 0; i < out.size(); ++i) out[i] = read ((int64_t) i, hint);
        return out;
    }

    // Snapshots of a tape that the audio thread is using ------------------------------------------

    /** Control thread: a same-shaped strip with empty page slots. The shape never changes while in use. */
    std::unique_ptr<Strip> emptyCopy() const
    {
        auto s = std::make_unique<Strip>();
        s->starts = starts; s->loop = loop; s->maxHalf = maxHalf;
        for (auto& g : segments)
        {
            Segment e;
            e.origin = g.origin; e.length = g.length; e.startHalf = g.startHalf; e.endHalf = g.endHalf; e.reversed = g.reversed;
            e.pages.resize (g.pages.size());
            s->segments.push_back (std::move (e));
        }
        return s;
    }
    /** Audio thread: shares this strip's pages with an emptyCopy(). */
    void sharePagesWith (Strip& empty) const
    {
        for (size_t n = 0; n < segments.size(); ++n)
            for (size_t k = 0; k < segments[n].pages.size(); ++k)
            {
                auto* p = segments[n].pages[k].page;
                p->refs.fetch_add (1, std::memory_order_relaxed);
                empty.segments[n].pages[k].page = p;
            }
    }

private:
    void append (Segment g)
    {
        if (g.length <= 0) return;
        const auto at = length();
        maxHalf = std::max ({ maxHalf, g.startHalf, g.endHalf });
        segments.push_back (std::move (g));
        starts.push_back (at);
    }

    size_t find (int64_t x, size_t& hint) const
    {
        const auto last = segments.size() - 1;
        if (hint > last) hint = 0;
        if (x >= starts[hint] && (hint == last || x < starts[hint + 1])) return hint;
        if (hint < last && x >= starts[hint + 1] && (hint + 1 == last || x < starts[hint + 2])) return ++hint;
        const auto it = std::upper_bound (starts.begin(), starts.end(), x);
        return hint = it == starts.begin() ? 0 : (size_t) (it - starts.begin() - 1);
    }

    /** Calls f(segment, position in it) for every segment present at x, including across a loop's join. */
    template <typename F>
    void visit (int64_t x, size_t n, F&& f) const
    {
        const auto count = (int64_t) segments.size();
        const auto len = length();
        auto offer = [&] (int64_t k, int64_t shift)
        {
            const auto& g = segments[(size_t) k];
            const auto i = x - starts[(size_t) k] - shift;
            if (i >= -g.startHalf && i < g.length + g.endHalf && g.holds (i)) f ((size_t) k, i);
        };
        offer ((int64_t) n, 0);
        for (int dir : { -1, 1 })
        {
            int64_t k = (int64_t) n, shift = 0;
            for (;;)
            {
                k += dir;
                if (k < 0 || k >= count)
                {
                    if (! loop) break;
                    shift += dir * len;
                    k = dir < 0 ? count - 1 : 0;
                }
                const auto start = starts[(size_t) k] + shift;
                const auto gap = dir < 0 ? x - (start + segments[(size_t) k].length) : start - x;
                if (gap > maxHalf) break;
                offer (k, shift);
            }
        }
    }

    bool boundaryNear (int64_t x, int64_t half) const
    {
        for (size_t n = 0; n < segments.size(); ++n)
        {
            const auto end = starts[n] + segments[n].length;
            const bool joinedStart = n > 0, joinedEnd = n + 1 < segments.size();
            const auto reachS = half + maxHalf;
            if (joinedStart && std::abs (x - starts[n]) <= reachS && ! (starts[n] == x && half == 0 && segments[n].startHalf == 0)) return true;
            if (joinedEnd && std::abs (x - end) <= reachS && ! (end == x && half == 0 && segments[n].endHalf == 0)) return true;
        }
        return false;
    }

    /** Same tape, with the stretch around from..to copied into one unbroken segment. */
    Strip heal (int64_t from, int64_t to) const
    {
        const auto len = length();
        for (bool moved = true; moved;)
        {
            moved = false;
            for (size_t n = 0; n <= segments.size(); ++n)
            {
                const auto edge = n < segments.size() ? starts[n] : len;
                if (edge + maxHalf >= from && edge - maxHalf - 1 < from && from > 0) { from = edge - maxHalf - 1; moved = true; }
                if (edge - maxHalf <= to && edge + maxHalf + 1 > to && to < len)     { to = edge + maxHalf + 1; moved = true; }
            }
            from = std::max<int64_t> (from, 0);
            to = std::min (to, len);
        }
        std::vector<float> x;
        size_t hint = 0;
        for (auto i = from; i < to; ++i) x.push_back (read (i, hint));

        Strip s;
        auto copyRange = [&] (int64_t a, int64_t b)
        {
            for (size_t n = 0; n < segments.size(); ++n)
            {
                const auto& g = segments[n];
                const auto lo = std::max (a, starts[n]), hi = std::min (b, starts[n] + g.length);
                if (lo < hi)
                    s.append (g.part (lo - starts[n], hi - starts[n],
                                      lo == starts[n] ? g.startHalf : 0, hi == starts[n] + g.length ? g.endHalf : 0));
            }
        };
        copyRange (0, from);
        for (auto& g : fromSamples (x).segments) s.append (g);
        copyRange (to, len);
        return s;
    }

    std::vector<Segment> segments;
    std::vector<int64_t> starts;
    int64_t maxHalf = 0;
    bool loop = false;
};
}
