#!/usr/bin/env bash
# Builds the engine for the browser preview into ui/public/ (needs emsdk 3.1.74).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p ui/public
SRC=(engine-theory/src/asaph_theory.cpp engine-dsp/src/ensemble/ensemble.cpp engine-dsp/src/multitude/multitude.cpp
     engine-core/src/{g2p,score,tempo,voice,renderer,commands}.cpp engine-core/tools/wasm.cpp)
FLAGS=(-std=c++20 -O3 -Wno-c23-extensions -Iengine-theory/src -Iengine-dsp/src -Iengine-core/src -isystem third_party
       -sMODULARIZE -sEXPORT_NAME=AsaphEngine -sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=64MB -sSTACK_SIZE=1MB
       -sENVIRONMENT=web,worker,node -sFILESYSTEM=0
       -sEXPORTED_FUNCTIONS=_malloc,_free -sEXPORTED_RUNTIME_METHODS=stringToNewUTF8,UTF8ToString,HEAPF32)
em++ "${SRC[@]}" "${FLAGS[@]}" -fwasm-exceptions -msimd128 -sSINGLE_FILE -o ui/public/engine.js &
A=$!
# Plain-JavaScript twin for pages whose security policy blocks WebAssembly.
em++ "${SRC[@]}" "${FLAGS[@]}" -fexceptions -sWASM=0 -o ui/public/engine-plain.js &
B=$!
wait $A; wait $B
