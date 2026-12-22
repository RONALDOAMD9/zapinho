#!/bin/sh
# Remove o app. A sessão do WhatsApp fica em ~/.local/share/zapinho.
set -eu
PREFIX="${PREFIX:-$HOME/.local}"
rm -f "$PREFIX/bin/zapinho" "$PREFIX/share/applications/zapinho.desktop" \
  "$PREFIX/share/icons/hicolor/scalable/apps/zapinho.svg" \
  "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/zapinho.desktop"
echo "Removido. Desconecte também o aparelho no celular, em Aparelhos conectados."
