#include "PluginEditor.h"

#include "BinaryData.h"
#include "wav.h"

using nlohmann::json;
using Web = juce::WebBrowserComponent;

Web::Options AsaphEditor::options(AsaphEditor& self) {
    return Web::Options{}
        .withBackend(Web::Options::Backend::webview2)
        .withWinWebView2Options(Web::Options::WinWebView2{}
            .withUserDataFolder(juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("AsaphChoirWebView"))
            .withBackgroundColour(juce::Colour(0xff1b1824))
            .withStatusBarDisabled())
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider([](const auto& path) { return resource(path); })
        .withEventListener("asaph", [&self](juce::var v) { self.receive(v); });
}

std::optional<Web::Resource> AsaphEditor::resource(const juce::String& path) {
    const auto make = [](const char* data, int size, const char* mime) {
        const auto* b = reinterpret_cast<const std::byte*>(data);
        return Web::Resource{{b, b + size}, mime};
    };
    if (path == "/" || path == "/index.html") return make(BinaryData::index_html, BinaryData::index_htmlSize, "text/html; charset=utf-8");
    if (path == "/app.js") return make(BinaryData::app_js, BinaryData::app_jsSize, "text/javascript; charset=utf-8");
    if (path == "/app.css") return make(BinaryData::app_css, BinaryData::app_cssSize, "text/css; charset=utf-8");
    return std::nullopt;
}

AsaphEditor::AsaphEditor(AsaphProcessor& p)
    : AudioProcessorEditor(p), processor_(p), seenRevision_(p.projectRevision), web_(options(*this)) {
    addAndMakeVisible(web_);
    setResizable(true, true);
    setResizeLimits(820, 520, 3000, 2000);
    setSize(1240, 760);
    web_.goToURL(Web::getResourceProviderRoot());
    startTimerHz(30);
}

void AsaphEditor::send(const json& j) {
    web_.emitEventIfBrowserIsVisible("asaph", juce::JSON::parse(juce::String::fromUTF8(j.dump(-1, ' ', false, json::error_handler_t::replace).c_str())));
}

void AsaphEditor::receive(const juce::var& v) {
    int id = 0;
    try {
        const auto m = asaph::parseJson(juce::JSON::toString(v, true).toStdString());
        id = m.value("id", 0);
        const auto type = m.value("type", "");
        const json data = m.value("data", json::object());
        json reply = json::object();
        if (type == "ready") {
            ready_ = true;
            seenTempo_ = -1;                            // a new page has not seen the DAW's tempos
            const auto text = processor_.project();
            reply["project"] = text.empty() ? json() : asaph::parseJson(text);
            reply["standalone"] = processor_.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
        } else if (type == "project") {
            if (const auto e = processor_.setProject(data.dump()); !e.empty()) reply["error"] = e;
        } else if (type == "command") {
            reply = asaph::runCommand(data, processor_.lexicon());
        } else if (type == "play") {
            processor_.play(data.value("beat", 0.0));
        } else if (type == "stop") {
            processor_.stop();
        } else if (type == "export") {
            return exportStems(id);
        } else if (type == "save") {
            return saveProject(id, data.dump(2));
        } else if (type == "open") {
            return openProject(id);
        } else {
            reply["error"] = "unknown message";
        }
        send({{"id", id}, {"data", reply}});
    } catch (const std::exception& e) {
        send({{"id", id}, {"data", {{"error", e.what()}}}});
    }
}

void AsaphEditor::timerCallback() {
    if (!ready_) return;
    const auto t = processor_.transport();
    json phrases = json::array(), peaks = json::array();
    int left = 0;
    for (const auto& p : processor_.service().phrases()) {
        phrases.push_back({{"bus", p.bus}, {"start", p.start}, {"end", p.end}, {"ready", p.ready}, {"heard", p.heard}});
        left += !p.ready;
    }
    const auto& s = processor_.singers();
    const auto trouble = processor_.service().trouble();
    const json voices = {{"name", s.choir && trouble.empty() ? s.choir->name() : ""}, {"device", s.choir ? s.choir->runsOn() : ""},
                         {"problem", s.choir ? trouble : s.whyNot}};
    for (int b = 0; b < asaph::kNumBuses; ++b) peaks.push_back(processor_.player().peak(b));
    send({{"type", "status"}, {"data", {{"playing", t.playing}, {"host", t.host}, {"seconds", t.seconds}, {"beat", t.beat}, {"hostTempo", t.tempo},
                                        {"remaining", left}, {"phrases", phrases}, {"peaks", peaks}, {"voices", voices}}}});
    if (const int r = processor_.tempoRevision; r != seenTempo_) {
        seenTempo_ = r;
        send({{"type", "tempo"}, {"data", asaph::temposToJson(processor_.hostTempos())}});
    }
    if (const int r = processor_.projectRevision; r != seenRevision_) {
        seenRevision_ = r;
        send({{"type", "project"}, {"data", asaph::parseJson(processor_.project())}});
    }
}

void AsaphEditor::exportStems(int id) {
    chooser_ = std::make_unique<juce::FileChooser>("Choose a folder for the WAV files",
                                                   juce::File::getSpecialLocation(juce::File::userMusicDirectory));
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safe = juce::Component::SafePointer(this), id](const juce::FileChooser& fc) {
            if (safe == nullptr) return;
            const auto folder = fc.getResult();
            if (folder == juce::File()) return safe->send({{"id", id}, {"data", {{"cancelled", true}}}});
            auto& service = safe->processor_.service();
            const auto gains = asaph::busGains(asaph::scoreFromJson(asaph::parseJson(safe->processor_.project())));
            // The pool belongs to the editor, so `service` outlives this job.
            safe->files_.addJob([safe, id, folder, gains, &service] {
                json reply = json::object();
                asaph::Plan plan;
                if (!service.waitIdle(900000)) reply["error"] = "Rendering took too long. Try again once it has finished.";
                const auto audio = service.audio(plan);
                if (plan.phrases.empty()) reply["error"] = "There is nothing to export yet.";
                if (!reply.contains("error")) {
                    const auto mix = asaph::mixdown(plan, audio, gains);
                    const double rate = plan.phrases[0].sampleRate;
                    int written = 0;
                    for (size_t b = 0; b < mix.size() && !reply.contains("error"); ++b) {
                        const bool used = b == asaph::kMix || std::any_of(plan.phrases.begin(), plan.phrases.end(),
                                                                         [&](auto& p) { return p.bus == static_cast<int>(b); });
                        if (!used) continue;
                        const auto wav = asaph::encodeWav(mix[b], rate);
                        const auto file = folder.getChildFile("Asaph Choir - " + juce::String(asaph::kBusNames[b]) + ".wav").getNonexistentSibling();
                        if (file.replaceWithData(wav.data(), wav.size())) ++written;
                        else reply["error"] = "Could not write to that folder.";
                    }
                    reply["files"] = written;
                    reply["folder"] = folder.getFileName().toStdString();
                }
                juce::MessageManager::callAsync([safe, id, reply] { if (safe != nullptr) safe->send({{"id", id}, {"data", reply}}); });
            });
        });
}

void AsaphEditor::saveProject(int id, const std::string& text) {
    chooser_ = std::make_unique<juce::FileChooser>("Save project",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Untitled.asaph"), "*.asaph");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe = juce::Component::SafePointer(this), id, text](const juce::FileChooser& fc) {
            if (safe == nullptr) return;
            const auto f = fc.getResult();
            if (f == juce::File()) return safe->send({{"id", id}, {"data", {{"cancelled", true}}}});
            const bool ok = f.withFileExtension("asaph").replaceWithData(text.data(), text.size());
            safe->send({{"id", id}, {"data", ok ? json{{"saved", true}} : json{{"error", "Could not save the file there."}}}});
        });
}

void AsaphEditor::openProject(int id) {
    chooser_ = std::make_unique<juce::FileChooser>("Open project",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.asaph;*.json");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe = juce::Component::SafePointer(this), id](const juce::FileChooser& fc) {
            if (safe == nullptr) return;
            const auto f = fc.getResult();
            json reply = json::object();
            if (f == juce::File()) reply["cancelled"] = true;
            else try {
                if (f.getSize() > static_cast<juce::int64>(asaph::kMaxJsonBytes)) throw std::invalid_argument("That file is too large.");
                auto j = asaph::parseJson(f.loadFileAsString().toStdString());
                asaph::scoreFromJson(j);
                reply["project"] = std::move(j);
            } catch (const std::exception& e) { reply["error"] = e.what(); }
            safe->send({{"id", id}, {"data", reply}});
        });
}
