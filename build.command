#!/bin/bash
# KAHOL: builds the Audio Unit, the VST3 and the standalone app on this Mac
# and installs them for the current user only. Safe to run again at any time.

cd "$(dirname "$0")" || exit 1
ROOT="$(pwd)"
LOG="$ROOT/build.log"
exec > >(tee "$LOG") 2>&1
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

JUCE_TAG="9.0.5"
JUCE_COMMIT="d60b7a78030661574a615b586d9325ba7a7fa7dd"
CMAKE_VER="4.4.5"
CMAKE_SHA="679e77a96b9ef9484cc6c1445255fc4f84206b48a65420efbedf16bdab55fbff"

step() { printf '\n==> %s\n' "$1"; }
fail() {
    printf '\nBUILD FAILED: %s\nThe full log is saved in: %s\n' "$1" "$LOG"
    echo "KAHOL_BUILD_RESULT=FAILED"
    exit 1
}

echo "KAHOL build started $(date)"
echo "macOS $(sw_vers -productVersion) on $(uname -m)"

step "1/5  Apple command line tools"
if ! xcode-select -p >/dev/null 2>&1; then
    xcode-select --install >/dev/null 2>&1
    fail "Apple's command line tools are not installed. An installer window should have opened. Finish it, then run this file again."
fi
TOOLS_OUT="$(clang++ --version 2>&1)"; TOOLS_RC=$?
if [ $TOOLS_RC -ne 0 ] && printf '%s' "$TOOLS_OUT" | grep -qi "license"; then
    # Xcode is installed but its license was never accepted, so Apple's compiler and git refuse to run.
    # Apple's separate Command Line Tools have no such gate: use them for this build when they are present.
    CLT="/Library/Developer/CommandLineTools"
    if [ -x "$CLT/usr/bin/clang++" ] && DEVELOPER_DIR="$CLT" clang++ --version >/dev/null 2>&1; then
        export DEVELOPER_DIR="$CLT"
        echo "Xcode's license has not been accepted on this Mac, so this build uses Apple's Command Line Tools instead."
        TOOLS_OUT="$(clang++ --version 2>&1)"; TOOLS_RC=$?
    else
        fail "Xcode's license has not been accepted on this Mac, so Apple's compiler and git refuse to run. In Terminal run:   sudo xcodebuild -license accept   (it asks for your Mac password and shows nothing while you type), then run this file again."
    fi
fi
[ $TOOLS_RC -eq 0 ] || { printf '%s\n' "$TOOLS_OUT"; fail "The C++ compiler does not run."; }
printf '%s\n' "$TOOLS_OUT" | head -n 1

step "2/5  CMake"
CMAKE=""
if command -v cmake >/dev/null 2>&1; then
    HAVE="$(cmake --version | head -n 1 | sed 's/[^0-9.]//g')"
    MAJOR="${HAVE%%.*}"; REST="${HAVE#*.}"; MINOR="${REST%%.*}"
    if [ "${MAJOR:-0}" -gt 3 ] || { [ "${MAJOR:-0}" -eq 3 ] && [ "${MINOR:-0}" -ge 22 ]; }; then CMAKE="$(command -v cmake)"; fi
fi
if [ -z "$CMAKE" ]; then
    LOCAL="$ROOT/tools/cmake-$CMAKE_VER-macos-universal/CMake.app/Contents/bin/cmake"
    if [ ! -x "$LOCAL" ]; then
        echo "CMake was not found, downloading version $CMAKE_VER from github.com/Kitware/CMake (89 MB) into the tools folder next to this file."
        mkdir -p "$ROOT/tools"
        curl -fL --retry 3 -o "$ROOT/tools/cmake.tar.gz" "https://github.com/Kitware/CMake/releases/download/v$CMAKE_VER/cmake-$CMAKE_VER-macos-universal.tar.gz" || fail "CMake could not be downloaded. Check the internet connection and run this file again."
        echo "$CMAKE_SHA  $ROOT/tools/cmake.tar.gz" | shasum -a 256 -c - || fail "The downloaded CMake file does not match its published checksum."
        tar -xzf "$ROOT/tools/cmake.tar.gz" -C "$ROOT/tools" || fail "CMake could not be unpacked."
    fi
    CMAKE="$LOCAL"
fi
"$CMAKE" --version | head -n 1 || fail "CMake does not run."

step "3/5  JUCE $JUCE_TAG"
if [ -d "$ROOT/JUCE" ] && [ ! -f "$ROOT/JUCE/CMakeLists.txt" ]; then
    mv "$ROOT/JUCE" "$ROOT/JUCE-incomplete-$(date +%s)" && echo "An incomplete JUCE folder from an earlier attempt was moved aside."
fi
if [ ! -f "$ROOT/JUCE/CMakeLists.txt" ]; then
    echo "Downloading the JUCE framework from github.com/juce-framework/JUCE (about 130 MB) into the JUCE folder next to this file."
    git clone --depth 1 --branch "$JUCE_TAG" https://github.com/juce-framework/JUCE.git "$ROOT/JUCE" || fail "JUCE could not be downloaded. Check the internet connection and run this file again."
fi
GOT="$(git -C "$ROOT/JUCE" rev-parse HEAD 2>/dev/null)"
[ -n "$GOT" ] || GOT="$(head -n 1 "$ROOT/JUCE/.git/HEAD" 2>/dev/null)"
if [ "$GOT" != "$JUCE_COMMIT" ]; then
    # not the expected checkout (for example a copy without its git data): accept it when the sources state the right version
    grep -q "^project(JUCE VERSION $JUCE_TAG " "$ROOT/JUCE/CMakeLists.txt" 2>/dev/null \
        || fail "The JUCE folder is not version $JUCE_TAG (found ${GOT:-nothing}). Move the JUCE folder away and run this file again."
fi

step "4/5  Building (several minutes the first time)"
"$CMAKE" -S "$ROOT" -B "$ROOT/build" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release || fail "CMake could not set up the project."
"$CMAKE" --build "$ROOT/build" --config Release -j "$(sysctl -n hw.ncpu)" || fail "The code did not compile."

step "5/5  Installing for this user"
AU="$HOME/Library/Audio/Plug-Ins/Components/KAHOL.component"
VST3="$HOME/Library/Audio/Plug-Ins/VST3/KAHOL.vst3"
APP_BUILT="$ROOT/build/Kahol_artefacts/Release/Standalone/KAHOL.app"
APP="$HOME/Applications/KAHOL.app"
[ -d "$APP_BUILT" ] || fail "The standalone app was not produced."
mkdir -p "$HOME/Applications"
ditto "$APP_BUILT" "$APP" || fail "The app could not be copied to $HOME/Applications."
[ -d "$AU" ] || fail "The Audio Unit was not installed."
[ -d "$VST3" ] || fail "The VST3 was not installed."
echo "Audio Unit : $AU"
echo "VST3       : $VST3"
echo "App        : $APP"

echo
echo "Checking the Audio Unit with Apple's validator (about a minute)..."
killall -9 AudioComponentRegistrar >/dev/null 2>&1
if auval -v aufx Khl1 Kahl > "$ROOT/auval.log" 2>&1; then
    echo "Audio Unit validation: PASSED"
else
    echo "Audio Unit validation: did not pass. Details are in auval.log. The VST3 and the app are not affected."
fi

echo
echo "KAHOL_BUILD_RESULT=OK"
echo "Done. Open KAHOL from the Applications folder in your home folder,"
echo "or rescan plug-ins in Ableton Live and GarageBand."
open -R "$APP"
