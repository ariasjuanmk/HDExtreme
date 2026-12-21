#!/usr/bin/env bash
# Baja las dependencias en libs/ (las versiones están fijadas para que todos compilen lo mismo).
#   ./scripts/get-deps.sh          -> JUCE + NeuralAmpModelerCore
#   ./scripts/get-deps.sh --asio   -> además el SDK de ASIO (solo hace falta en Windows)
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p libs

JUCE_TAG=8.0.4
NAM_TAG=v0.6.2

if [ ! -d libs/JUCE ]; then
  git clone --depth 1 --branch "$JUCE_TAG" https://github.com/juce-framework/JUCE.git libs/JUCE
fi
if [ ! -d libs/NeuralAmpModelerCore ]; then
  git clone --depth 1 --branch "$NAM_TAG" --recurse-submodules --shallow-submodules \
    https://github.com/sdatkinson/NeuralAmpModelerCore.git libs/NeuralAmpModelerCore
fi

if [ "${1:-}" = "--asio" ] && [ ! -d libs/asiosdk ]; then
  # SDK de ASIO de Steinberg (licencia GPLv3 desde 2025). Primero el sitio oficial; si falla, una copia en GitHub.
  tmp=$(mktemp -d)
  if curl -fsSL -o "$tmp/asio.zip" https://www.steinberg.net/asiosdk && unzip -q "$tmp/asio.zip" -d "$tmp/x"; then
    echo "ASIO SDK: descargado de steinberg.net"
  else
    rm -rf "$tmp/x"; mkdir -p "$tmp/x"
    git clone --depth 1 https://github.com/jcelerier/asio-2.git "$tmp/x/asio"
    echo "ASIO SDK: descargado de la copia GPLv3 en GitHub"
  fi
  hdr=$(find "$tmp/x" -path "*common/iasiodrv.h" | head -1)
  if [ -z "$hdr" ]; then echo "No encontré el SDK de ASIO" >&2; exit 1; fi
  mv "$(dirname "$(dirname "$hdr")")" libs/asiosdk
  rm -rf "$tmp"
fi
echo "Dependencias listas."
