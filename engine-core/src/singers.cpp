#include "singers.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <thread>

#include <nlohmann/json.hpp>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#define ORT_API_MANUAL_INIT
#include <onnxruntime/onnxruntime_cxx_api.h>
#ifdef _WIN32
#include <onnxruntime/dml_provider_factory.h>
#endif

#include "ensemble/ensemble.h"
#include "g2p.h"
#include "renderer.h"

namespace asaph {
namespace {

using nlohmann::json;
constexpr size_t kMaxIndex = 1 << 20;                           // bytes of JSON
constexpr std::uint64_t kMaxFile = 4ULL << 30;
constexpr double kLineRest = 0.4;                               // silence before and after a phrase, seconds
constexpr int kChunk = 160, kChunkCpu = 96, kOverlap = 12;      // vocoder frames; 12 each side is inaudible (-96 dB)

constexpr int kChunkDriven = 384, kOverlapDriven = 32;          // the same for our own light last step

// Sounds the singers have not been taught yet, spelt with the ones they have.
const std::map<std::string, std::vector<std::string>> kStandIn = {
    {"ZH", {"SH"}}, {"IX", {"IY"}}, {"UX", {"UW"}}, {"EE", {"EY"}}, {"OO", {"OW"}}, {"KY", {"CH"}}, {"GY", {"JH"}},
    {"HY", {"SH"}}, {"NY", {"N", "Y"}}, {"TW", {"CH", "W"}}, {"DW", {"JH", "W"}}, {"KW", {"K", "W"}},
    {"HW", {"HH", "W"}}, {"NW", {"N", "W"}}};

// What the timing model is asked.
struct SingingLine {
    std::vector<std::int64_t> tokens, wordPhones, wordFrames, noteFrames, phoneMidi;
    std::vector<float> noteMidi;
    std::vector<char> noteRest;
    std::vector<int> wordOf;                                    // per phoneme
    std::int64_t frames = 0;
};

std::uint64_t damageCheck(const std::vector<char>& d) {         // same sum as make_voice_pack.py
    std::uint64_t a = 0, b = 0, h = 14695981039346656037ULL;
    for (size_t i = 0; i < d.size() / 8; ++i) {
        std::uint64_t w;
        std::memcpy(&w, d.data() + i * 8, 8);
        a += w;
        b += w * (2 * i + 1);
    }
    for (std::uint64_t v : {a, b, static_cast<std::uint64_t>(d.size())}) h = (h ^ v) * 1099511628211ULL;
    return h;
}

// Finished takes on disk. Losing one only costs time, so every error here is ignored.
class Takes {
public:
    void open(const std::filesystem::path& folder) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        struct Old { std::filesystem::file_time_type when; std::uintmax_t size; std::filesystem::path file; };
        std::vector<Old> all;
        std::uintmax_t total = 0;
        for (const auto& e : std::filesystem::directory_iterator(folder, ec)) {
            if (e.path().extension() != ".take") continue;
            all.push_back({e.last_write_time(ec), e.file_size(ec), e.path()});
            total += all.back().size;
        }
        std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.when < b.when; });
        for (size_t i = 0; i < all.size() && total > kMost; ++i)
            if (std::filesystem::remove(all[i].file, ec)) total -= all[i].size;
        folder_ = folder;
    }
    std::vector<float> find(std::uint64_t key) const {
        if (folder_.empty()) return {};
        std::error_code ec;
        const auto file = name(key);
        const auto size = std::filesystem::file_size(file, ec);
        if (ec || size < 16 || size > (64u << 20) || size % 4) return {};
        std::vector<char> data(static_cast<size_t>(size) - 8);
        std::uint64_t sum = 0;
        std::ifstream f(file, std::ios::binary);
        f.read(reinterpret_cast<char*>(&sum), 8);
        f.read(data.data(), static_cast<std::streamsize>(data.size()));
        if (!f || sum != check(data)) return {};
        std::vector<float> out(data.size() / 4);
        std::memcpy(out.data(), data.data(), data.size());
        for (float v : out) if (!std::isfinite(v)) return {};
        std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now(), ec);
        return out;
    }
    void keep(std::uint64_t key, const std::vector<float>& audio) const {
        if (folder_.empty() || audio.empty()) return;
        std::vector<char> data(audio.size() * 4);
        std::memcpy(data.data(), audio.data(), data.size());
        const auto sum = check(data);
        auto part = name(key);                                  // written aside first: a half file is never read
        part += "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + ".part";
        std::error_code ec;
        {
            std::ofstream f(part, std::ios::binary);
            f.write(reinterpret_cast<const char*>(&sum), 8);
            f.write(data.data(), static_cast<std::streamsize>(data.size()));
            f.close();
            if (!f) { std::filesystem::remove(part, ec); return; }
        }
        std::filesystem::rename(part, name(key), ec);
        if (ec) std::filesystem::remove(part, ec);
    }
private:
    static constexpr std::uintmax_t kMost = 2ULL << 30;
    static std::uint64_t check(const std::vector<char>& d) {
        auto padded = d;
        padded.resize((d.size() + 7) / 8 * 8);
        return damageCheck(padded) ^ d.size();
    }
    std::filesystem::path name(std::uint64_t key) const {
        char text[32];
        std::snprintf(text, sizeof text, "%016llx.take", static_cast<unsigned long long>(key));
        return folder_ / text;
    }
    std::filesystem::path folder_;
};

// Durations to whole frames, rounding the running total so errors never add up.
std::vector<std::int64_t> toFrames(const std::vector<double>& seconds, double frame) {
    std::vector<std::int64_t> out;
    double t = 0;
    std::int64_t before = 0;
    for (double s : seconds) {
        const auto now = static_cast<std::int64_t>(std::nearbyint((t += s) / frame));
        out.push_back(now - before);
        before = now;
    }
    return out;
}

class Noise {                                                   // repeatable Gaussian noise
public:
    explicit Noise(std::uint64_t seed) : rng_(seed) {}
    std::vector<float> take(size_t n) {
        std::vector<float> out(n);
        for (auto& v : out)
            v = static_cast<float>(std::sqrt(-2 * std::log(1 - rng_.uniform(0, 1))) * std::cos(2 * std::numbers::pi * rng_.uniform(0, 1)));
        return out;
    }
private:
    dsp::Rng rng_;
};

std::vector<float> resample(const std::vector<float>& x, double from, double to) {
    if (from == to) return x;
    constexpr int kZeros = 24;
    const double step = from / to, cut = std::min(1.0, to / from) * 0.95, reach = kZeros / cut;
    std::vector<float> out(static_cast<size_t>(static_cast<double>(x.size()) / step));
    // The filter, tabulated finely enough to be read with linear interpolation.
    constexpr int kFine = 512;
    std::vector<float> table(kZeros * kFine + 2);
    for (size_t i = 0; i < table.size(); ++i) {
        const double z = static_cast<double>(i) / kFine, p = std::numbers::pi * z;
        const double w = z < kZeros ? 0.5 + 0.5 * std::cos(p / kZeros) : 0;
        table[i] = static_cast<float>((i ? std::sin(p) / p : 1.0) * w * cut);
    }
    for (size_t i = 0; i < out.size(); ++i) {
        const double at = static_cast<double>(i) * step;
        const auto lo = std::max<std::int64_t>(0, static_cast<std::int64_t>(std::ceil(at - reach)));
        const auto hi = std::min<std::int64_t>(static_cast<std::int64_t>(x.size()) - 1, static_cast<std::int64_t>(at + reach));
        double sum = 0;
        for (auto k = lo; k <= hi; ++k) {
            const double z = std::abs(static_cast<double>(k) - at) * cut * kFine;
            const auto n = static_cast<size_t>(z);
            const double f = z - static_cast<double>(n);
            sum += x[static_cast<size_t>(k)] * (table[n] * (1 - f) + table[n + 1] * f);
        }
        out[i] = static_cast<float>(sum);
    }
    return out;
}

const OrtApi* loadRuntime(const std::filesystem::path& file, std::string& why) {
    // Loaded by full path, never by name: Windows ships an old copy of its own. It stays loaded for
    // good, because its threads cannot be shut down safely while a DAW unloads a plugin.
    using Base = const OrtApiBase*(ORT_API_CALL*)();
#ifdef _WIN32
    LoadLibraryExW((file.parent_path() / L"DirectML.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    const auto lib = LoadLibraryExW(file.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    const auto base = lib ? reinterpret_cast<Base>(reinterpret_cast<void*>(GetProcAddress(lib, "OrtGetApiBase"))) : nullptr;
#else
    void* lib = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    const auto base = lib ? reinterpret_cast<Base>(dlsym(lib, "OrtGetApiBase")) : nullptr;
#endif
    const OrtApi* api = base ? base()->GetApi(ORT_API_VERSION) : nullptr;
    if (!api) why = "The voice engine could not start. Please run the Asaph Choir installer again.";
    return api;
}

struct Blob { std::uint64_t offset = 0, size = 0, hash = 0; };

class Pack final : public Singers {
public:
    std::filesystem::path file, runtime;
    std::uint64_t data = 0, id_ = 0;
    std::string name_;
    double rate = 44100, depth = 0.6;
    int hop = 512, bins = 128, hidden = 384, steps = 20, melodyNoise = 64;
    bool driven = false;                                        // the last step is our own light one, handed the pitch
    std::map<std::string, std::int64_t> phonemes;
    std::vector<double> gain;
    std::array<std::vector<int>, kNumBuses> cast;
    std::map<std::string, Blob> blobs;

    void keepTakesIn(const std::filesystem::path& folder) override {
        takes_.open(folder);
        log_ = folder / "voices log.txt";
        std::error_code ec;
        if (std::filesystem::file_size(log_, ec) > (256u << 10) && !ec) std::filesystem::remove(log_, ec);
        note("--- opened " + name_);
    }
    std::uint64_t id() const override { return id_; }
    const std::string& name() const override { return name_; }
    int count(int bus) const override { return static_cast<int>(cast.at(static_cast<size_t>(bus)).size()); }
    std::string runsOn() const override {
        switch (device_.load()) { case 1: return "processor"; case 2: return "graphics card"; default: return {}; }
    }

    std::vector<float> sing(const std::vector<SungNote>& notes, int bus, int who, const Performance& how,
                            double sampleRate, const std::atomic<bool>& stop) override {
        if (notes.empty() || count(bus) == 0) return {};
        const int person = cast[static_cast<size_t>(bus)][static_cast<size_t>(who % count(bus))];
        const auto key = keyOf(notes, person, how);
        if (const auto kept = takes_.find(key); !kept.empty()) return resample(kept, rate, sampleRate);
        std::lock_guard l(m_);
        if (stop) return {};
        if (!broken_.empty()) throw std::runtime_error(broken_);
        const auto began = Clock::now();
        try {
            load();
            std::vector<float> audio;
            try {
                audio = perform(notes, person, how, stop);
            } catch (const std::exception&) {                   // a graphics card that gave up: carry on without it
                if (device_ != 2) throw;
                note("the graphics card stopped; using the processor");
                voice_.reset();
                noCard_ = true;
                load();
                audio = perform(notes, person, how, stop);
            }
            if (stop) return {};
            // From the model's timing to renderVoice()'s: less silence before, at the caller's rate.
            const auto skip = static_cast<size_t>((kLineRest - kPreroll) * rate);
            audio.erase(audio.begin(), audio.begin() + static_cast<std::ptrdiff_t>(std::min(skip, audio.size())));
            takes_.keep(key, audio);
            float peak = 0;
            for (float v : audio) peak = std::max(peak, std::abs(v));
            note("sang " + std::to_string(static_cast<double>(audio.size()) / rate) + " s in " + since(began) + " (" + spent_ + ")" + ", peak " + std::to_string(peak));
            return resample(audio, rate, sampleRate);
        } catch (const std::exception& e) {
            note(std::string("failed: ") + e.what());
            broken_ = e.what();                                 // say it once; do not reload half a gigabyte per phrase
            throw std::runtime_error(broken_);
        }
    }

private:
    Takes takes_;
    std::filesystem::path log_;
    using Clock = std::chrono::steady_clock;
    static std::string since(Clock::time_point t) {
        char s[32];
        std::snprintf(s, sizeof s, "%.1f s", std::chrono::duration<double>(Clock::now() - t).count());
        return s;
    }
    // For finding out what went wrong on someone's PC: times and errors only, never words or names.
    void note(const std::string& text) const {
        if (log_.empty()) return;
        std::ofstream f(log_, std::ios::app);
        f << std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count() << "  " << text << "\n";
    }
    std::mutex m_;
    std::string broken_, spent_;                                // spent_: how long each step of the last line took
    bool noCard_ = false;
    std::atomic<int> device_{0};
    std::unique_ptr<Ort::Env> env_;
    std::unique_ptr<Ort::Session> words_, timing_, melody_, sound_, voice_;
    std::vector<float> looks_;
    std::unique_ptr<Ort::MemoryInfo> cpu_;                      // no runtime object may exist before the runtime does

    std::uint64_t keyOf(const std::vector<SungNote>& notes, int person, const Performance& how) const {
        std::uint64_t h = id_ ^ 14695981039346656037ULL;
        const auto byte = [&](unsigned char c) { h = (h ^ c) * 1099511628211ULL; };
        const auto num = [&](double v) {
            const auto q = static_cast<std::uint64_t>(std::llround(v * 1e6));
            for (int i = 0; i < 8; ++i) byte(static_cast<unsigned char>(q >> (8 * i)));
        };
        for (double v : {double(kEngineVersion), double(person), how.breathiness, how.vibrato, how.brightness,
                         double(how.octave), how.sloppiness, double(how.seed)}) num(v);
        for (const auto& n : notes) {
            for (double v : {n.start, n.duration, n.pitch, n.velocity, double(n.melisma), double(n.phonemes.size())}) num(v);
            for (const auto& p : n.phonemes) { for (char c : p) byte(static_cast<unsigned char>(c)); byte(0); }
        }
        return h;
    }

    std::vector<char> blob(const char* what) const {
        const auto it = blobs.find(what);
        if (it == blobs.end()) throw std::runtime_error("The voice file is missing a part. Please install the voices again.");
        std::vector<char> out(static_cast<size_t>(it->second.size));
        std::ifstream f(file, std::ios::binary);
        f.seekg(static_cast<std::streamoff>(data + it->second.offset));
        f.read(out.data(), static_cast<std::streamsize>(out.size()));
        if (!f || damageCheck(out) != it->second.hash)
            throw std::runtime_error("The voice file is damaged. Please install the voices again.");
        return out;
    }

    std::unique_ptr<Ort::Session> session(const std::vector<char>& model, bool gpu) {
        Ort::SessionOptions o;
        o.SetGraphOptimizationLevel(ORT_ENABLE_ALL);
        const int cores = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 12);
        o.SetIntraOpNumThreads(gpu ? 1 : cores);
        o.AddConfigEntry("session.intra_op.allow_spinning", "0");  // idle singers must not eat the DAW's processor
        if (gpu) {
#ifdef _WIN32
            const OrtDmlApi* dml = nullptr;
            Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi("DML", ORT_API_VERSION, reinterpret_cast<const void**>(&dml)));
            o.DisableMemPattern();
            o.AddFreeDimensionOverrideByName("frames", kChunk + 2 * kOverlap);  // one fixed size runs much faster
            o.SetExecutionMode(ORT_SEQUENTIAL);
            OrtDmlDeviceOptions pick{HighPerformance, Gpu};
            Ort::ThrowOnError(dml->SessionOptionsAppendExecutionProvider_DML2(o, &pick));
#else
            throw std::runtime_error("no graphics card support here");
#endif
        }
        return std::make_unique<Ort::Session>(*env_, model.data(), model.size(), o);
    }

    void load() {
        if (voice_) return;
        const auto began = Clock::now();
        static std::mutex once;
        static const OrtApi* api = nullptr;
        {
            std::lock_guard l(once);
            if (std::string why; !api) {
                api = loadRuntime(runtime, why);
                if (!api) throw std::runtime_error(why);
                Ort::InitApi(api);
            }
        }
        cpu_ = std::make_unique<Ort::MemoryInfo>(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault));
        env_ = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_ERROR, "asaph");
        const auto looks = blob("looks");
        looks_.resize(looks.size() / sizeof(float));
        std::memcpy(looks_.data(), looks.data(), looks_.size() * sizeof(float));
        if (looks_.size() != gain.size() * 2 * static_cast<size_t>(hidden)) throw std::runtime_error("The voice file does not fit together.");
        words_ = session(blob("words"), false);
        timing_ = session(blob("timing"), false);
        melody_ = session(blob("melody"), false);
        sound_ = session(blob("sound"), false);
        const auto voice = blob("voice");
        auto onCpu = session(voice, false);
#ifdef _WIN32
        // Four fifths of the work is this last model, so it is the one the graphics card gets. Some
        // drivers run models wrongly without saying so: the card must first match the processor.
        if (!noCard_ && !driven) try {                          // the light one needs no card
            auto v = session(voice, true);
            constexpr int n = kChunk + 2 * kOverlap;
            Noise r(7);
            auto test = r.take(static_cast<size_t>(n) * static_cast<size_t>(bins));
            for (int b = 0; b < bins; ++b)
                for (int f = 0; f < n; ++f) test[static_cast<size_t>(b * n + f)] = test[static_cast<size_t>(b * n + f)] * 0.5f - 3.f - 0.04f * static_cast<float>(b);
            const auto want = vocode(*onCpu, test, n), got = vocode(*v, test, n);
            double err = 0, all = 0;
            for (size_t i = 0; i < want.size(); ++i) {
                err += (want[i] - got[i]) * (want[i] - got[i]);
                all += want[i] * want[i];
            }
            if (std::isfinite(err) && err < 1e-3 * all) {
                voice_ = std::move(v);
                device_ = 2;
                note("loaded in " + since(began) + ", on the graphics card");
                return;
            }
            note("the graphics card sang differently (" + std::to_string(err / all) + "); not using it");
        } catch (const std::exception& e) { note(std::string("no graphics card: ") + e.what()); }
#endif
        voice_ = std::move(onCpu);
        device_ = 1;
        note("loaded in " + since(began) + ", on the processor");
    }

    // --- model calls ----------------------------------------------------------
    struct Feed {
        const Ort::MemoryInfo& cpu;
        std::vector<const char*> names;
        std::vector<Ort::Value> values;
        template <class T> void add(const char* name, const std::vector<T>& v, std::vector<std::int64_t> shape) {
            names.push_back(name);
            values.push_back(Ort::Value::CreateTensor<T>(cpu, const_cast<T*>(v.data()), v.size(), shape.data(), shape.size()));
        }
        void addFlags(const char* name, const std::vector<char>& v, std::vector<std::int64_t> shape) {
            static_assert(sizeof(bool) == 1);
            names.push_back(name);
            values.push_back(Ort::Value::CreateTensor<bool>(cpu, reinterpret_cast<bool*>(const_cast<char*>(v.data())), v.size(), shape.data(), shape.size()));
        }
        std::vector<Ort::Value> run(Ort::Session& s, std::vector<const char*> outs) {
            return s.Run(Ort::RunOptions{nullptr}, names.data(), values.data(), names.size(), outs.data(), outs.size());
        }
    };
    static std::vector<float> floats(const Ort::Value& v, size_t expected) {
        const size_t n = v.GetTensorTypeAndShapeInfo().GetElementCount();
        if (n != expected) throw std::runtime_error("The singers returned something unexpected.");
        const float* p = v.GetTensorData<float>();
        return {p, p + n};
    }

    // mel: [bins][frames]; drive: [pulses, noise][frames * hop], only for our own light last step
    std::vector<float> vocode(Ort::Session& s, const std::vector<float>& mel, int frames, const std::vector<float>& drive = {}) const {
        Feed f{*cpu_, {}, {}};
        f.add("mel", mel, {1, bins, frames});
        if (driven) f.add("drive", drive, {1, 2, static_cast<std::int64_t>(frames) * hop});
        return floats(f.run(s, {"audio"})[0], static_cast<size_t>(frames) * static_cast<size_t>(hop));
    }

    std::vector<float> look(int person, bool forSound, size_t repeat) const {
        const auto h = static_cast<size_t>(hidden);
        const float* p = looks_.data() + ((forSound ? gain.size() : 0) + static_cast<size_t>(person)) * h;
        std::vector<float> out;
        out.reserve(repeat * h);
        for (size_t i = 0; i < repeat; ++i) out.insert(out.end(), p, p + h);
        return out;
    }

    std::vector<float> pulses(const std::vector<float>& hz) const;
    SingingLine line(const std::vector<SungNote>& notes, int octave) const;
    std::vector<float> perform(const std::vector<SungNote>&, int person, const Performance&, const std::atomic<bool>& stop);
};

// One pulse per cycle of the sung pitch, without aliasing. Same maths as pulses() in
// voicelab/training/small_vocoder.py: the model was trained on exactly this signal.
std::vector<float> Pack::pulses(const std::vector<float>& hz) const {
    std::vector<float> out(hz.size() * static_cast<size_t>(hop));
    double phase = 0, before = 0;
    for (size_t k = 0; k < out.size(); ++k) {
        const double x = std::max(0.0, (static_cast<double>(k) + 0.5) / hop - 0.5);
        const size_t i = std::min(static_cast<size_t>(x), hz.size() - 1);
        const double w = std::min(1.0, x - static_cast<double>(i));
        const double inc = (hz[i] * (1 - w) + hz[std::min(i + 1, hz.size() - 1)] * w) / rate;
        phase += inc;
        phase -= std::floor(phase);
        double saw = 2 * phase - 1;
        if (phase < inc) {
            const double a = phase / inc;
            saw -= a + a - a * a - 1;
        } else if (phase > 1 - inc) {
            const double c = (phase - 1) / inc;
            saw -= c * c + c + c + 1;
        }
        out[k] = static_cast<float>(before - saw);
        before = saw;
    }
    return out;
}

// Notes to the models' language: words that start on a vowel and carry the consonants leading
// into the next one. Mirrors voicelab/training/score_to_ds.py and DiffSinger's own preparation.
SingingLine Pack::line(const std::vector<SungNote>& notes, int octave) const {
    SingingLine o;
    std::vector<double> dur;
    std::vector<bool> slur;
    const auto word = [&](std::int64_t token) { o.tokens.push_back(token); o.wordPhones.push_back(1); };
    const auto rest = [&](double seconds) {
        word(phonemes.at("SP"));
        dur.push_back(seconds);
        slur.push_back(false);
        o.noteMidi.push_back(-1);
        o.noteRest.push_back(1);
    };
    rest(kLineRest);
    double clock = 0;
    for (const auto& n : notes) {
        const double a = n.start, b = std::max(n.start + n.duration, clock + 0.03);
        bool held = n.melisma;
        if (a - clock > 0.02) { rest(a - clock); clock = a; held = false; }
        std::vector<std::string> sounds;
        for (const auto& p : n.phonemes) {
            if (const auto it = kStandIn.find(p); it != kStandIn.end()) sounds.insert(sounds.end(), it->second.begin(), it->second.end());
            else if (phonemes.contains(p) && p != "SP" && p != "AP") sounds.push_back(p);
        }
        size_t vowels = static_cast<size_t>(std::count_if(sounds.begin(), sounds.end(), [](auto& p) { return isVowel(p); }));
        if (held) vowels = 1;
        else if (vowels == 0) { sounds.push_back("AH"); vowels = 1; }
        const double each = (b - clock) / static_cast<double>(vowels);
        if (!held)
            for (const auto& p : sounds) {
                if (isVowel(p)) word(phonemes.at(p));
                else { o.tokens.push_back(phonemes.at(p)); ++o.wordPhones.back(); }
            }
        for (size_t v = 0; v < vowels; ++v) {
            dur.push_back(each);
            slur.push_back(held);
            o.noteMidi.push_back(static_cast<float>(n.pitch + 12 * octave));
            o.noteRest.push_back(0);
        }
        clock = b;
    }
    rest(kLineRest);

    o.noteFrames = toFrames(dur, hop / rate);
    for (size_t i = 0; i < slur.size(); ++i) {
        if (slur[i]) o.wordFrames.back() += o.noteFrames[i];
        else o.wordFrames.push_back(o.noteFrames[i]);
        o.frames += o.noteFrames[i];
    }
    for (size_t i = 0; i < o.noteMidi.size(); ++i)              // a rest takes its nearest neighbour's pitch
        if (o.noteRest[i]) {
            float beside = 60;
            for (size_t d = 1; d < o.noteMidi.size(); ++d) {
                if (i >= d && !o.noteRest[i - d]) { beside = o.noteMidi[i - d]; break; }
                if (i + d < o.noteMidi.size() && !o.noteRest[i + d]) { beside = o.noteMidi[i + d]; break; }
            }
            o.noteMidi[i] = beside;
        }
    std::vector<double> mean(o.wordFrames.size(), 0);           // average pitch of each word
    std::vector<double> first(o.wordFrames.size(), 60);
    for (size_t i = 0, w = 0; i < slur.size(); ++i) {
        if (i && !slur[i]) ++w;
        if (!slur[i]) first[w] = o.noteMidi[i];
        mean[w] += o.noteMidi[i] * static_cast<double>(o.noteFrames[i]);
    }
    for (size_t w = 0; w < o.wordPhones.size(); ++w)
        for (std::int64_t k = 0; k < o.wordPhones[w]; ++k) {
            const double m = o.wordFrames[w] > 0 ? mean[w] / static_cast<double>(o.wordFrames[w]) : first[w];
            o.phoneMidi.push_back(static_cast<std::int64_t>(std::nearbyint(m)));
            o.wordOf.push_back(static_cast<int>(w));
        }
    return o;
}

// A moving average with soft edges: two box passes.
std::vector<float> smoothed(std::vector<float> x, int radius) {
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<double> sum(x.size() + 1, 0);
        for (size_t i = 0; i < x.size(); ++i) sum[i + 1] = sum[i] + x[i];
        const auto n = static_cast<std::ptrdiff_t>(x.size());
        for (std::ptrdiff_t i = 0; i < n; ++i) {
            const auto a = std::max<std::ptrdiff_t>(0, i - radius), b = std::min(n, i + radius + 1);
            x[static_cast<size_t>(i)] = static_cast<float>((sum[static_cast<size_t>(b)] - sum[static_cast<size_t>(a)]) / static_cast<double>(b - a));
        }
    }
    return x;
}

std::vector<float> Pack::perform(const std::vector<SungNote>& notes, int person, const Performance& how, const std::atomic<bool>& stop) {
    const auto q = line(notes, how.octave);
    const auto T = q.frames, P = static_cast<std::int64_t>(q.tokens.size()), W = static_cast<std::int64_t>(q.wordPhones.size()),
               N = static_cast<std::int64_t>(q.noteMidi.size());
    const auto frames = static_cast<size_t>(T);
    dsp::Rng rng(how.seed);
    Noise noise(how.seed * 31 + 1);

    // 1. When each sound starts.
    Feed f{*cpu_, {}, {}};
    f.add("tokens", q.tokens, {1, P});
    f.add("word_div", q.wordPhones, {1, W});
    f.add("word_dur", q.wordFrames, {1, W});
    const auto enc = f.run(*words_, {"encoder_out", "x_masks"});
    const auto heard = floats(enc[0], static_cast<size_t>(P * hidden));
    const std::vector<char> pad(static_cast<size_t>(P), 0);
    const auto lookT = look(person, false, static_cast<size_t>(P));
    Feed d{*cpu_, {}, {}};
    d.add("encoder_out", heard, {1, P, hidden});
    d.addFlags("x_masks", pad, {1, P});
    d.add("ph_midi", q.phoneMidi, {1, P});
    d.add("word_div", q.wordPhones, {1, W});
    d.add("word_dur", q.wordFrames, {1, W});
    d.add("spk_embed", lookT, {1, P, hidden});
    const auto guess = floats(d.run(*timing_, {"ph_dur_pred"})[0], static_cast<size_t>(P));
    std::vector<double> total(static_cast<size_t>(W), 0);
    for (size_t i = 0; i < guess.size(); ++i) total[static_cast<size_t>(q.wordOf[i])] += std::max(0.f, guess[i]);
    std::vector<double> scaled;
    for (size_t i = 0; i < guess.size(); ++i) {
        const auto w = static_cast<size_t>(q.wordOf[i]);
        scaled.push_back(std::max(0.f, guess[i]) * static_cast<double>(q.wordFrames[w]) / std::max(1e-5, total[w]));
    }
    auto phoneFrames = toFrames(scaled, 1.0);
    if (const auto sum = std::accumulate(phoneFrames.begin(), phoneFrames.end(), std::int64_t{0}); sum != T) phoneFrames.back() += T - sum;
    if (phoneFrames.back() < 0) throw std::runtime_error("The singers lost the beat.");
    if (stop) return {};

    const auto split = Clock::now();
    // 2. The tune, with this singer's own slides and vibrato.
    const std::vector<float> flat(frames, 60.f), full(frames, 1.f);
    const std::vector<char> redo(frames, 1);
    const std::vector<std::int64_t> count{steps};
    const auto lookM = look(person, false, frames);
    const auto start = noise.take(frames * static_cast<size_t>(melodyNoise));
    Feed m{*cpu_, {}, {}};
    m.add("encoder_out", heard, {1, P, hidden});
    m.add("ph_dur", phoneFrames, {1, P});
    m.add("note_midi", q.noteMidi, {1, N});
    m.addFlags("note_rest", q.noteRest, {1, N});
    m.add("note_dur", q.noteFrames, {1, N});
    m.add("pitch", flat, {1, T});
    m.add("expr", full, {1, T});
    m.addFlags("retake", redo, {1, T});
    m.add("spk_embed", lookM, {1, T, hidden});
    m.add("steps", count, {});
    m.add("noise", start, {1, 1, melodyNoise, T});
    auto tune = floats(m.run(*melody_, {"pitch_pred"})[0], frames);
    if (stop) return {};
    // The Vibrato knob: the middle is the singer's own, all the way down is a straight tone.
    const auto still = smoothed(tune, static_cast<int>(0.1 * rate / hop));
    const double wobble = 2 * how.vibrato, drift = how.sloppiness * 0.35, sway = rng.uniform(0, 6.28), lag = rng.uniform(0.2, 0.5);
    std::vector<float> hz(frames);
    for (size_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) * hop / rate;
        const double p = still[i] + (tune[i] - still[i]) * wobble + drift * std::sin(2 * std::numbers::pi * lag * t + sway);
        hz[i] = static_cast<float>(440 * std::exp2((std::clamp(p, 24.0, 96.0) - 69) / 12));
    }

    // 3. The sound of the voice.
    const auto tuned = Clock::now();
    const std::vector<float> none(frames, 0.f), depthOf{static_cast<float>(depth)};
    const auto lookS = look(person, true, frames);
    const auto start2 = noise.take(frames * static_cast<size_t>(bins));
    Feed s{*cpu_, {}, {}};
    s.add("tokens", q.tokens, {1, P});
    s.add("durations", phoneFrames, {1, P});
    s.add("f0", hz, {1, T});
    s.add("gender", none, {1, T});
    s.add("velocity", full, {1, T});
    s.add("spk_embed", lookS, {1, T, hidden});
    s.add("depth", depthOf, {});
    s.add("steps", count, {});
    s.add("noise", start2, {1, 1, bins, T});
    auto mel = floats(s.run(*sound_, {"mel"})[0], frames * static_cast<size_t>(bins));
    if (stop) return {};
    for (size_t i = 0; i < frames; ++i)                         // Brightness: tilts the voice by up to 6 dB
        for (int b = 0; b < bins; ++b)
            mel[i * static_cast<size_t>(bins) + static_cast<size_t>(b)] += static_cast<float>((how.brightness - 0.5) * 1.4 * (static_cast<double>(b) / bins - 0.35));

    const auto shaped = Clock::now();
    // 4. Into audio, a piece at a time so an edit is never kept waiting.
    const bool gpu = device_ == 2;
    const std::int64_t step = gpu ? kChunk : driven ? kChunkDriven : kChunkCpu, side = driven ? kOverlapDriven : kOverlap;
    const auto pulse = driven ? pulses(hz) : std::vector<float>{};
    const auto hiss = driven ? noise.take(pulse.size()) : std::vector<float>{};
    std::vector<float> out(frames * static_cast<size_t>(hop));
    for (std::int64_t at = 0; at < T; at += step) {
        if (stop) return {};
        const std::int64_t end = std::min(T, at + step);
        // The graphics card wants every piece the same size, so its last one is filled with silence.
        const auto from = gpu ? at - side : std::max<std::int64_t>(0, at - side);
        const auto to = gpu ? from + kChunk + 2 * side : std::min(T, end + side);
        const auto n = static_cast<size_t>(to - from);
        std::vector<float> piece(n * static_cast<size_t>(bins), -11.5f);
        for (auto i = std::max<std::int64_t>(0, from); i < std::min(T, to); ++i)
            for (size_t b = 0; b < static_cast<size_t>(bins); ++b)
                piece[b * n + static_cast<size_t>(i - from)] = mel[static_cast<size_t>(i) * static_cast<size_t>(bins) + b];
        std::vector<float> drive;
        if (driven)
            for (const auto* v : {&pulse, &hiss}) drive.insert(drive.end(), v->begin() + from * hop, v->begin() + to * hop);
        const auto audio = vocode(*voice_, piece, static_cast<int>(n), drive);
        std::copy(audio.begin() + (at - from) * hop, audio.begin() + (end - from) * hop, out.begin() + at * hop);
    }

    const auto took = [](Clock::time_point a, Clock::time_point b) {
        char t[16];
        std::snprintf(t, sizeof t, "%.1f", std::chrono::duration<double>(b - a).count());
        return std::string(t);
    };
    spent_ = "tune " + took(split, tuned) + ", sound " + took(tuned, shaped) + ", audio " + took(shaped, Clock::now());

    // 5. Loudness of each note, the Breathiness knob, and clean ends.
    std::vector<float> level(frames, 0.25f + 0.75f * static_cast<float>(notes.front().velocity));
    for (const auto& note : notes)
        for (auto i = static_cast<size_t>(std::max(0.0, (note.start + kLineRest) * rate / hop)); i < frames; ++i)
            level[i] = 0.25f + 0.75f * static_cast<float>(note.velocity);
    level = smoothed(level, 5);
    std::vector<float> loud(frames);
    for (size_t i = 0; i < frames; ++i) {
        double e = 0;
        for (size_t k = i * static_cast<size_t>(hop); k < (i + 1) * static_cast<size_t>(hop); ++k) e += out[k] * out[k];
        loud[i] = static_cast<float>(std::sqrt(e / hop));
    }
    loud = smoothed(loud, 3);
    const double air = 0.5 * std::max(0.0, how.breathiness - 0.3), a = std::exp(-2 * std::numbers::pi * 3500 / rate);
    const double g = gain[static_cast<size_t>(person)];
    const size_t fade = static_cast<size_t>(0.02 * rate);
    double low = 0;
    for (size_t k = 0; k < out.size(); ++k) {
        const size_t i = k / static_cast<size_t>(hop);
        const double mix = static_cast<double>(k % static_cast<size_t>(hop)) / hop;
        const auto at = [&](const std::vector<float>& v) { return v[i] + (v[std::min(i + 1, frames - 1)] - v[i]) * mix; };
        double x = out[k];
        if (air > 0) {
            const double white = rng.uniform(-1, 1);
            low += (1 - a) * (white - low);
            x += (white - low) * at(loud) * air;
        }
        const double edge = std::min(1.0, static_cast<double>(std::min(k, out.size() - 1 - k)) / static_cast<double>(fade));
        out[k] = static_cast<float>(x * g * at(level) * edge);
        if (!std::isfinite(out[k])) throw std::runtime_error("The singers returned something unexpected.");
    }
    return out;
}

} // namespace

std::shared_ptr<Singers> Singers::open(const std::filesystem::path& voiceFile, const std::filesystem::path& runtime, std::string& why) {
    const auto fail = [&](const char* text) { why = text; return nullptr; };
    std::error_code ec;
    const auto size = std::filesystem::file_size(voiceFile, ec);
    if (ec) return fail("The singers are not installed.");
    if (!std::filesystem::exists(runtime, ec)) return fail("The voice engine is not installed. Please run the Asaph Choir installer again.");
    try {
        std::ifstream f(voiceFile, std::ios::binary);
        char magic[8];
        std::uint32_t head[2] = {};
        f.read(magic, 8);
        f.read(reinterpret_cast<char*>(head), 8);
        if (!f || std::memcmp(magic, "ASAPHVOX", 8) != 0 || size > kMaxFile) return fail("That is not an Asaph voice file.");
        if (head[0] != 1 && head[0] != 2) return fail("These voices need a newer Asaph Choir.");
        if (head[1] > kMaxIndex || head[1] + 16ULL > size) return fail("The voice file is damaged. Please install the voices again.");
        std::string text(head[1], '\0');
        f.read(text.data(), static_cast<std::streamsize>(text.size()));
        const auto j = json::parse(text);
        auto p = std::make_shared<Pack>();
        p->file = voiceFile;
        p->runtime = runtime;
        p->data = (16 + text.size() + 63) / 64 * 64;
        p->name_ = j.at("name").get<std::string>().substr(0, 60);
        p->rate = j.at("sample_rate");
        p->hop = j.at("hop");
        p->bins = j.at("mel_bins");
        p->hidden = j.at("hidden");
        p->depth = j.at("depth");
        p->steps = j.at("steps");
        p->melodyNoise = j.at("melody_noise");
        p->driven = head[0] == 2;
        p->phonemes = j.at("phonemes").get<std::map<std::string, std::int64_t>>();
        p->gain = j.at("gain").get<std::vector<double>>();
        const auto in = [](double v, double lo, double hi) { return v >= lo && v <= hi; };
        bool ok = in(p->rate, 8000, 192000) && in(p->hop, 64, 4096) && in(p->bins, 16, 512) && in(p->hidden, 16, 4096) &&
                  in(p->depth, 0, 1) && in(p->steps, 1, 200) && in(p->melodyNoise, 1, 512) && in(static_cast<double>(p->gain.size()), 1, 500) &&
                  p->phonemes.contains("SP") && p->phonemes.contains("AH");
        for (double g : p->gain) ok &= in(g, 0, 200);
        for (int b = kSoprano; b <= kBass; ++b)
            if (const auto& parts = j.at("parts"); parts.contains(kPartNames[b - 1]))
                for (int who : parts[kPartNames[b - 1]]) {
                    ok &= in(who, 0, static_cast<double>(p->gain.size()) - 1);
                    p->cast[static_cast<size_t>(b)].push_back(who);
                }
        for (const auto& [name, b] : j.at("blobs").items()) {
            Blob x{b.at("offset"), b.at("size"), std::stoull(b.at("hash").get<std::string>(), nullptr, 16)};
            ok &= x.offset <= size && x.size <= size && p->data + x.offset + x.size <= size;
            p->id_ = (p->id_ ^ x.hash) * 1099511628211ULL;
            p->blobs[name] = x;
        }
        for (char c : text) p->id_ = (p->id_ ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
        if (!ok) return fail("The voice file is damaged. Please install the voices again.");
        return p;
    } catch (const std::exception&) {
        return fail("The voice file is damaged. Please install the voices again.");
    }
}

std::shared_ptr<Singers> Singers::openFolder(const std::filesystem::path& folder, std::string& why) {
#ifdef _WIN32
    const auto runtime = folder / L"onnxruntime.dll";
#else
    const auto runtime = folder / "libonnxruntime.so";
#endif
    std::error_code ec;
    // The newest name wins: "Voices 2" after "Voices". Without the ending, or "Voices." would beat "Voices 2".
    std::filesystem::path best;
    for (const auto& e : std::filesystem::directory_iterator(folder, ec))
        if (e.path().extension() == ".asaphvoices" && (best.empty() || e.path().stem() > best.stem())) best = e.path();
    if (best.empty()) { why = "The singers are not installed."; return nullptr; }
    return open(best, runtime, why);
}

} // namespace asaph
