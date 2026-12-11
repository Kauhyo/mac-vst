#!/bin/bash
set -e

cd "$(dirname "$0")"

# Ajoute Homebrew & CMake.app au PATH (utile quand lance depuis le Finder)
export PATH="/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin:$PATH"

echo "============================================================"
echo "  SUITE MEOW - Compilation & Installation macOS (VST3 + AU)"
echo "  Universal Binary : Apple Silicon (M1-M4) + Intel (x86_64)"
echo "============================================================"
echo ""

if ! xcode-select -p >/dev/null 2>&1; then
    echo "[ERREUR] Les outils Xcode Command Line Tools ne sont pas installes."
    echo "Lance cette commande dans le Terminal puis relance le script :"
    echo "  xcode-select --install"
    exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
    echo "[ERREUR] CMake est introuvable sur ce Mac."
    echo "Installe-le avec Homebrew :  brew install cmake"
    echo "Ou telecharge-le sur :       https://cmake.org/download/"
    exit 1
fi

if [ ! -f "./JUCE/CMakeLists.txt" ]; then
    echo "=== 1/4 : Telechargement de JUCE 9.0.7 ==="
    git clone --depth 1 --branch 9.0.7 https://github.com/juce-framework/JUCE.git JUCE
else
    echo "=== 1/4 : JUCE local detecte ==="
fi

echo ""
echo "=== 2/4 : Configuration CMake (Universal arm64 + x86_64) ==="
cmake -B build_mac -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0

echo ""
echo "=== 3/4 : Compilation des 7 plugins MEOW (VST3 + AU) ==="
NCPU=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)
cmake --build build_mac --config Release --parallel "$NCPU"

echo ""
echo "=== 4/4 : Signature ad-hoc & Installation dans ~/Library/Audio/Plug-Ins ==="
VST3_DST="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DST="$HOME/Library/Audio/Plug-Ins/Components"
EXPORT_VST3="./PLUGINS_COMPILES_MAC/VST3"
EXPORT_AU="./PLUGINS_COMPILES_MAC/AU"

mkdir -p "$VST3_DST" "$AU_DST" "$EXPORT_VST3" "$EXPORT_AU"

PLUGINS=(MeowEq MeowComp MeowSpectrum MeowLimiter MeowClipper MeowDeEsser MeowGate)
for p in "${PLUGINS[@]}"; do
    SRC_VST3="build_mac/${p}_artefacts/Release/VST3/${p}.vst3"
    SRC_AU="build_mac/${p}_artefacts/Release/AU/${p}.component"

    if [ -d "$SRC_VST3" ]; then
        rm -rf "$VST3_DST/${p}.vst3" "$EXPORT_VST3/${p}.vst3"
        cp -R "$SRC_VST3" "$EXPORT_VST3/${p}.vst3"
        xattr -cr "$EXPORT_VST3/${p}.vst3" 2>/dev/null || true
        codesign --force --deep --sign - "$EXPORT_VST3/${p}.vst3" >/dev/null 2>&1 || true
        cp -R "$EXPORT_VST3/${p}.vst3" "$VST3_DST/${p}.vst3"
        echo "  [OK] ${p}.vst3"
    else
        echo "  [ERREUR] ${p}.vst3 introuvable !"
    fi

    if [ -d "$SRC_AU" ]; then
        rm -rf "$AU_DST/${p}.component" "$EXPORT_AU/${p}.component"
        cp -R "$SRC_AU" "$EXPORT_AU/${p}.component"
        xattr -cr "$EXPORT_AU/${p}.component" 2>/dev/null || true
        codesign --force --deep --sign - "$EXPORT_AU/${p}.component" >/dev/null 2>&1 || true
        cp -R "$EXPORT_AU/${p}.component" "$AU_DST/${p}.component"
        echo "  [OK] ${p}.component (AU)"
    else
        echo "  [ERREUR] ${p}.component introuvable !"
    fi
done

# Rafraichit le cache Audio Units de macOS (Logic Pro / GarageBand)
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo ""
echo "============================================================"
echo "  TERMINE ! Les 7 plugins MEOW sont installes sur ce Mac :"
echo "    VST3 : $VST3_DST"
echo "    AU   : $AU_DST"
echo "  Une copie portable est aussi dans ./PLUGINS_COMPILES_MAC/"
echo "  Ouvre ton DAW (Logic, FL Studio, Ableton, Reaper...) et scanne !"
echo "============================================================"
