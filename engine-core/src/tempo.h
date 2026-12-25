// Beats <-> seconds for songs whose tempo changes, and learning a DAW's tempo
// track. A DAW only tells a plugin the tempo at the playhead, never what comes
// later, so TempoFollower builds the map while the song plays.
#pragma once
#include <vector>

namespace asaph {

struct TempoPoint {
    double beat = 0, bpm = 72;
    bool glide = false;                                         // tempo slides here from the previous point
    bool operator==(const TempoPoint&) const = default;
};

class TempoMap {
public:
    TempoMap() : TempoMap(72.0) {}
    explicit TempoMap(double bpm) : TempoMap(std::vector<TempoPoint>{{0, bpm}}) {}
    explicit TempoMap(std::vector<TempoPoint> points);          // the first point also covers everything before it

    // Safe on the audio thread: no allocation, no locks.
    double seconds(double beat) const noexcept;
    double beats(double seconds) const noexcept;
    double bpm(double beat) const noexcept;

    const std::vector<TempoPoint>& points() const { return p_; }
    bool operator==(const TempoMap& o) const { return p_ == o.p_; }

private:
    size_t segment(double beat) const noexcept;
    double slope(size_t i) const noexcept;                      // bpm per beat inside segment i
    std::vector<TempoPoint> p_;
    std::vector<double> at_;                                    // seconds at each point
};

class TempoFollower {
public:
    static constexpr double kMinBpm = 20, kMaxBpm = 400;
    static constexpr size_t kMaxPoints = 4096;

    // One audio block as the DAW described it. True when the choir should be
    // planned again: the plan has drifted audibly, or a small change has settled.
    bool observe(double beat, double bpm, double blockSeconds, bool playing);

    bool known() const { return known_; }
    const TempoMap& map() const { return map_; }
    void planned() { planned_ = map_; }                         // map() has just been planned
    void load(std::vector<TempoPoint>);                         // from a saved session, already bounded

private:
    bool matches(double beat, double bpm, double window, double tolerance) const;
    void assign(double from, double seen, double bpm);

    TempoMap map_, planned_;
    bool known_ = false, last_ = false;
    double lastBeat_ = 0, lastBpm_ = 0, lastSeconds_ = 0, quiet_ = 0;
};

} // namespace asaph
