#!/bin/bash
# Compilation locale de QMix (macOS) : Xcode (outils en ligne de commande) + CMake
set -e
cd "$(dirname "$0")"
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --parallel
echo "OK : build/Qmix_artefacts/Release/VST3/QMix.vst3"
echo "Copier dans ~/Library/Audio/Plug-Ins/VST3"
