// Browser entry points. Each worker owns one instance: load the same plan
// everywhere, then share out the phrase indices.
#include <cstdio>
#include <emscripten/emscripten.h>

#include "commands.h"

using namespace asaph;
using nlohmann::json;

static const char kDictionary[] = {
#embed "../../data/lexicon/en_lexicon.txt"
    , 0};

static const Lexicon& lexicon() {
    static const Lexicon lex = [] { Lexicon l; l.load({kDictionary, sizeof kDictionary - 1}); return l; }();
    return lex;
}
static std::string reply;
static Plan plan;
static dsp::StereoBuffer audio;

static const char* answer(const json& j) {
    reply = j.dump(-1, ' ', false, json::error_handler_t::replace);
    return reply.c_str();
}

extern "C" {
EMSCRIPTEN_KEEPALIVE const char* asaph_command(const char* text) {
    try { return answer(runCommand(parseJson(text), lexicon())); }
    catch (const std::exception& e) { return answer({{"error", e.what()}}); }
}
EMSCRIPTEN_KEEPALIVE const char* asaph_plan(const char* text, double sampleRate) {
    try {
        const Score s = scoreFromJson(parseJson(text));
        plan = planScore(s, lexicon(), sampleRate);
        json phrases = json::array();
        for (const auto& p : plan.phrases) {
            char key[17];
            std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(p.key));
            phrases.push_back({{"bus", p.bus}, {"start", p.startSeconds}, {"end", p.endSeconds}, {"key", key}});
        }
        return answer({{"phrases", phrases}, {"gains", busGains(s)}, {"preroll", kPreroll}});
    } catch (const std::exception& e) { return answer({{"error", e.what()}}); }
}
EMSCRIPTEN_KEEPALIVE int asaph_render(int i) {
    if (i < 0 || static_cast<size_t>(i) >= plan.phrases.size()) return 0;
    audio = renderPhrase(plan.phrases[static_cast<size_t>(i)]);
    return static_cast<int>(audio.left.size());
}
EMSCRIPTEN_KEEPALIVE const float* asaph_channel(int c) { return (c ? audio.right : audio.left).data(); }
}
