#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-$root/build-linux}"
out="$root/dist/Doodle-Linux"
mkdir -p "$root/dist"
rm -rf "$out"
mkdir -p "$out/games" "$out/saves" "$out/sdk" "$out/scripts"
install -m 755 "$build/doodle" "$out/doodle"
install -m 755 "$build/doo-tool" "$out/doo-tool"
cp -R "$root/firmware" "$out/firmware"
cp -R "$root/sdk/prefabs" "$out/sdk/prefabs"
cp "$root/scripts/catalogo-local.ps1" "$out/scripts/catalogo-local.ps1"
if [[ -f "$root/loja.pub" ]]; then cp "$root/loja.pub" "$out/loja.pub"; fi
if [[ -d "$root/store-backend/loja" ]]; then cp -R "$root/store-backend/loja" "$out/catalogo"; fi

while IFS= read -r -d '' source; do
  game="$(basename "$(dirname "$source")")"
  mkdir -p "$out/games/$game"
  cp -R "$(dirname "$source")/." "$out/games/$game/"
  find "$out/games/$game" -type f -name '*.loja' -delete
  "$out/doo-tool" --build "$out/games/$game" "$out/games/$game/jogo.doobc" "$root"
  find "$out/games/$game" -type f -name '*.doo' -delete
done < <(find "$root/games" -mindepth 2 -maxdepth 2 -type f -name main.doo -print0)

cat > "$out/LEIAME.txt" <<'EOF'
Doodle para Linux

Abra ./doodle. O pacote inclui o firmware, os jogos compilados e o compilador Doo.
Requisitos do sistema: SDL2, SDL2_image, SDL2_ttf, OpenGL, libcurl e OpenSSL 3.
No Ubuntu, instale libsdl2-2.0-0, libsdl2-image-2.0-0, libsdl2-ttf-2.0-0,
libgl1, libcurl4 e libssl3.

Controles: setas, Z/X/A/S, Enter, Backspace e Esc (HOME). Até dois controles
SDL compatíveis podem ser usados. F11 ou Alt+Enter alterna tela cheia.
Cada jogo escolhe seu ritmo no campo fps de info.txt. Saves ficam em saves/.
O catálogo local vem em catalogo/ quando disponível; a loja também aceita HTTP(S).
EOF

tar -C "$root/dist" -czf "$root/dist/Doodle-Linux.tar.gz" Doodle-Linux
echo "$root/dist/Doodle-Linux.tar.gz"
