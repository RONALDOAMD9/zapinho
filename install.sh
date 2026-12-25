#!/bin/sh
# Compila e instala só para o seu usuário (sem sudo). PREFIX muda o destino.
set -eu
cd "$(dirname "$0")"
PREFIX="${PREFIX:-$HOME/.local}"
cmake --fresh -B build-install -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build build-install --parallel 4
cmake --install build-install
update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
echo "Pronto: procure por Zapinho no menu de aplicativos."
