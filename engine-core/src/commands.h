// The editor's requests to the engine. One implementation serves the plugin
// (through the WebView bridge) and the browser preview (through WebAssembly).
#pragma once
#include "renderer.h"

namespace asaph {
// {"cmd":"autovoice","score":{..},"mode":"gospel"|"smooth","from":beat,"to":beat}
//     -> {"A":[notes],"T":[notes]}
// {"cmd":"syllables","score":{..}}  -> {"parts":{"S":[{word,index,count,phonemes,melisma}]},"extra":{"S":n}}
// {"cmd":"chord","symbol":"Gm7"}    -> {"ok":true}
// Failures return {"error":"plain-language message"}; never throws.
nlohmann::json runCommand(const nlohmann::json& request, const Lexicon&);
} // namespace asaph
