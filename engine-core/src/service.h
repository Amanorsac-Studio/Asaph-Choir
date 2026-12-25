// Background rendering: a worker pool that turns the latest plan into audio,
// phrase by phrase, newest edits first, with an in-memory cache.
#pragma once
#include <atomic>
#include <condition_variable>
#include <list>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "player.h"

namespace asaph {

class RenderService {
public:
    explicit RenderService(Player&, int threads = 0, size_t cacheBytes = 768u << 20);
    ~RenderService();

    void setPlan(Plan, double playheadSeconds = 0);
    // Both waits give up after this long without a single phrase finishing.
    bool waitIdle(int milliseconds);
    // Waits only for what sounds between two moments of the song.
    bool waitReady(double fromSeconds, double toSeconds, int milliseconds);

    struct PhraseState { int bus; double start, end; bool ready, heard; };   // heard: something of it can play already
    std::vector<PhraseState> phrases();
    int remaining();
    std::string trouble();                                       // why the real singers are not singing, or empty

    using Audio = std::shared_ptr<const dsp::StereoBuffer>;
    // Finished audio for every phrase of the current plan (null while rendering).
    std::vector<Audio> audio(Plan& planOut);

private:
    void work();
    void publishLocked();
    void trimLocked();
    Audio findLocked(std::uint64_t key);
    int remainingLocked() const;
    bool readyToWorkLocked() const;
    template <class Done> bool waitLocked(std::unique_lock<std::mutex>&, int milliseconds, Done);

    Player& player_;
    std::mutex m_;
    std::condition_variable wake_, idle_;
    bool stop_ = false;
    Plan plan_;
    // Real singers take a while, so one lead per part sings the whole song first (a rehearsal) and the
    // rest of the section joins afterwards. The lead's take is kept, so this costs nothing extra.
    struct Task { size_t phrase; bool rehearsal; };
    std::vector<Task> queue_;                                    // next at the back
    std::unordered_map<std::uint64_t, std::shared_ptr<std::atomic<bool>>> running_;  // raise to abandon
    std::string trouble_;
    std::uint64_t finished_ = 0;
    struct Entry { std::uint64_t key; Audio audio; size_t bytes; };
    std::list<Entry> lru_;                                       // most recent first
    std::unordered_map<std::uint64_t, std::list<Entry>::iterator> cache_;
    // The last finished take of each phrase in the plan. It keeps singing while
    // the same music is redone at a new tempo.
    std::unordered_map<std::uint64_t, Audio> takes_;
    size_t bytes_ = 0, maxBytes_;
    std::vector<std::thread> threads_;
};

} // namespace asaph
