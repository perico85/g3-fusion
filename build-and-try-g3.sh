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
    echo "ERROR: Android NDK not found. Export ANDROID_NDK_HOME." >&2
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
  build-g3|build-all)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    TG_VERSION_SUFFIX="${TG_VERSION_SUFFIX:-fusion}" node bin/tg.js dev build --platform=zv902 --out=out/release-g3 "$@"
    ;;
  build-n3)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    TG_VERSION_SUFFIX="${TG_VERSION_SUFFIX:-fusion}" node bin/tg.js dev build --platform=zv300 --only=background,themes --out=out/release-n3 "$@"
    ;;
  build-web)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    TG_VERSION_SUFFIX="${TG_VERSION_SUFFIX:-fusion}" node bin/tg.js dev build --platform=zv902 --out=out/release-g3
    TG_VERSION_SUFFIX="${TG_VERSION_SUFFIX:-fusion}" node bin/tg.js dev build --platform=zv300 --only=background,themes --out=out/release-n3
    TG_VERSION_SUFFIX="${TG_VERSION_SUFFIX:-fusion}" VITE_TG_REPO="https://github.com/perico85/g3-fusion" \
      node bin/tg.js web --build --bundled \
      --bundle=out/release-g3/tinkerglass-0.5.0-fusion.zip,out/release-n3/tinkerglass-0.5.0-fusion-zv300.zip "$@"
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
    "${PNPM[@]}" tg dev push --mods=analog,themes,background,sounds,pcdisplay "$@"
    ;;
  push-raven)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg dev push --mods=twotoz_analog,themes,background,sounds,pcdisplay "$@"
    ;;
  logs)
    "${PNPM[@]}" tg logs --mod=analog "$@"
    ;;
  test)
    "${PNPM[@]}" typecheck
    node --test \
      device/runtime/tgd/test/*.test.ts \
      device/sdk/test/*.test.ts \
      mods/analog/test/*.test.ts \
      mods/background/test/*.test.ts \
      mods/themes/test/*.test.ts \
      mods/sounds/test/*.test.ts \
      mods/head_gestures/test/*.test.ts \
      mods/cockpit_launcher/test/*.test.ts \
      host/web/test/pwa.test.ts \
      host/web/test/mod-icons.test.ts \
      host/web/test/theme.test.ts \
      host/web/test/transport.test.ts
    ;;
  web)
    export ANDROID_NDK_HOME="$(resolve_ndk)"
    "${PNPM[@]}" tg web "$@"
    ;;
  *)
    cat <<EOF
Usage: $0 <command> [args]
  build        Build Goggles 3 bundle with Analog Fusion Pro only
  build-g3     Build full Goggles 3 (zv902) bundle with all 12 G3 Fusion mods
  build-n3     Build Goggles N3 (zv300) bundle (Core + Background + UI Themes)
  build-web    Build both G3 + N3 bundles and the static multilingual Web Installer
  build-raven  Build bundle with enhanced Raven QuadFusion (mods-external/twotoz_analog)
  adb          Enable ADB over USB on DJI Goggles 3
  push         Try Fusion Pro + Themes + Backgrounds + Sounds + PC Display in RAM
  push-raven   Try Raven QuadFusion + Themes + Backgrounds + Sounds + PC Display in RAM
  logs         Tail analog mod logs from connected goggles
  test         Run TypeScript typecheck + host C/TS test suites
  web          Start local WebUSB development server
EOF
    ;;
esac
