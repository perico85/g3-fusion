#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

resolve_ndk() {
  if [[ -n "${ANDROID_NDK_HOME:-}" && -x "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/ld.lld" ]]; then
    echo "$ANDROID_NDK_HOME"
    return 0
  fi
  local src="${ANDROID_NDK_HOME:-/home/beelink/.buildozer/android/platform/android-ndk-r25b}"
  if [[ ! -d "$src" ]]; then
    echo "ERROR: Android NDK no encontrado. Exporta ANDROID_NDK_HOME." >&2
    exit 1
  fi
  local sbin="$src/toolchains/llvm/prebuilt/linux-x86_64/bin"
  if [[ -x "$sbin/ld.lld" && -x "$sbin/clang" ]]; then
    echo "$src"
    return 0
  fi
  # Buildozer unzip can leave ld.lld/ld as 3-byte stub files instead of symlinks: build a clean overlay in /tmp.
  local fix="/tmp/tg-ndk-overlay"
  if [[ ! -x "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/ld.lld" ]]; then
    rm -rf "$fix"
    mkdir -p "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin"
    for f in "$src"/*; do
      local b; b=$(basename "$f")
      [[ "$b" == "toolchains" ]] || ln -s "$f" "$fix/$b"
    done
    for f in "$src/toolchains/llvm/prebuilt/linux-x86_64"/*; do
      local b; b=$(basename "$f")
      [[ "$b" == "bin" ]] || ln -s "$f" "$fix/toolchains/llvm/prebuilt/linux-x86_64/$b"
    done
    for f in "$sbin"/*; do
      local b; b=$(basename "$f")
      if [[ -f "$f" && ! -L "$f" && ! -x "$f" && $(wc -c < "$f") -lt 40 ]]; then
        local t; t=$(cat "$f")
        ln -s "$sbin/$t" "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/$b"
      else
        ln -s "$f" "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/$b"
      fi
    done
    rm -f "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/"{clang,clang-14,ld,ld.lld,lld}
    ln "$sbin/clang-14" "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/clang-14"
    ln -s clang-14 "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/clang"
    ln "$sbin/lld" "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/lld"
    ln -s lld "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/ld.lld"
    ln -s lld "$fix/toolchains/llvm/prebuilt/linux-x86_64/bin/ld"
  fi
  echo "$fix"
}

PNPM=(npx --yes pnpm@12.23.0)
cmd="${1:-help}"
shift || true

case "$cmd" in
  build)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg dev build --only=analog "$@"
    ;;
  build-all)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg dev build --experimental "$@"
    ;;
  build-raven)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg dev build --only=twotoz_analog "$@"
    ;;
  adb)
    "${PNPM[@]}" tg adb "$@"
    ;;
  push)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg dev push --mods=analog "$@"
    ;;
  push-raven)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg dev push --mods=twotoz_analog "$@"
    ;;
  logs)
    "${PNPM[@]}" tg logs --mod=analog "$@"
    ;;
  test)
    "${PNPM[@]}" typecheck
    "${PNPM[@]}" exec tsx --test --test-force-exit "device/runtime/tgd/test/*.test.ts" "device/sdk/test/*.test.ts" "mods/analog/test/*.test.ts"
    ;;
  web)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg web "$@"
    ;;
  *)
    cat <<EOF
Uso: $0 <comando> [args]
  build        Compila el bundle Goggles 3 con Fusion Pro (mods/analog)
  build-all    Compila todos los mods experimentales (incluyendo analog, osd_fonts, screencast, sounds...)
  build-raven  Compila el bundle con Raven QuadFusion mejorado (mods-external/twotoz_analog)
  adb          Activa ADB sobre USB en las DJI Goggles 3
  push         Prueba Fusion Pro en RAM (100% reversible al reiniciar)
  push-raven   Prueba Raven QuadFusion mejorado en RAM (100% reversible al reiniciar)
  logs         Muestra los logs del mod analog
  test         Ejecuta typecheck + tests C/TS en host
  web          Lanza el instalador WebUSB local
EOF
    ;;
esac
