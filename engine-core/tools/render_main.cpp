// asaph-render: score JSON -> WAV through the same engine the plugin uses.
//   asaph-render score.json out.wav [--autovoice gospel|smooth] [--stems DIR] [--crowd] [--voices DIR]
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "commands.h"
#include "wav.h"

using namespace asaph;
static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + p);
    return {std::istreambuf_iterator<char>(f), {}};
}

int main(int argc, char** argv) try {
    if (argc < 3) { std::puts("usage: asaph-render score.json out.wav [--autovoice MODE] [--stems DIR] [--crowd] [--voices DIR]"); return 2; }
    const std::string dict = slurp(ASAPH_LEXICON);
    Lexicon lex;
    lex.load(dict);
    auto j = parseJson(slurp(argv[1]));
    std::string stems;
    std::shared_ptr<Singers> singers;
    for (int i = 3; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--autovoice") && i + 1 < argc) {
            auto r = runCommand({{"cmd", "autovoice"}, {"score", j}, {"mode", argv[++i]}}, lex);
            if (r.contains("error")) throw std::runtime_error(r["error"].get<std::string>());
            for (const char* p : {"A", "T"}) j["parts"][p] = {{"notes", r[p]}, {"lyric_line", j["parts"]["S"].value("lyric_line", "")}};
        } else if (!std::strcmp(argv[i], "--stems") && i + 1 < argc) stems = argv[++i];
        else if (!std::strcmp(argv[i], "--crowd")) j["crowd"]["on"] = true;
        else if (!std::strcmp(argv[i], "--voices") && i + 1 < argc) {
            std::string why;
            singers = Singers::openFolder(argv[++i], why);
            if (!singers) throw std::runtime_error(why);
            if (const char* takes = std::getenv("ASAPH_TAKES")) singers->keepTakesIn(takes);
        }
    }
    Player player;
    RenderService service(player);
    const auto t0 = std::chrono::steady_clock::now();
    auto plan = planScore(scoreFromJson(j), lex, 48000, nullptr, singers);
    for (const auto& [part, n] : plan.extraSyllables) std::printf("warning: %s has %d more syllables than notes\n", part.c_str(), n);
    service.setPlan(plan);
    service.waitIdle(600000);
    std::printf("rendered %zu phrases (%.1f s of music) in %.2f s\n", plan.phrases.size(), plan.seconds,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    if (const auto t = service.trouble(); !t.empty()) throw std::runtime_error(t);
    if (singers) std::printf("sung by %s on the %s\n", singers->name().c_str(), singers->runsOn().c_str());
    const auto audio = service.audio(plan);
    const auto out = mixdown(plan, audio, {1, 1, 1, 1, 1, 1});
    const auto save = [](const std::string& p, const dsp::StereoBuffer& b) {
        const auto w = encodeWav(b, 48000);
        std::ofstream(p, std::ios::binary).write(w.data(), static_cast<std::streamsize>(w.size()));
    };
    save(argv[2], out[kMix]);
    if (!stems.empty()) {
        std::filesystem::create_directories(stems);
        for (int b = 1; b < kNumBuses; ++b) save(stems + "/" + kBusNames[b] + ".wav", out[static_cast<size_t>(b)]);
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
