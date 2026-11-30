#!/bin/sh
# Compares the working tree's build of the mod with a baseline's, without the game: both DLLs run every scenario in
# tests/scenarios under the test host (tests/host/host.cpp), and their transcripts are diffed.
#
#   tests/run.sh [--no-logs] [--extra] [--keep] [baseline ref]
#
# The baseline is a git ref (default HEAD, so a run shows what the uncommitted changes do). The scenarios follow the
# menu as it is now, and differ from a baseline with an older menu. --no-logs leaves the mod's log lines out of the
# comparison. --extra also runs tests/scenarios/extra, which take the mod past the title screen (see ship.txt there).
# The scenarios in tests/scenarios/two get a second mod as DLL 2: the same build under another file name, with another
# id and version in its manifest.
# --keep leaves the temp folder (the DLLs, both transcripts of every scenario and each run's work folder) and prints
# its path.
# Exits 0 when every scenario is the same, 1 when one differs or crashes, 2 when something did not build.
#
# HELLFORGE_ZIG and HELLFORGE_SDK override the compiler and the SDK headers. MSS_SOURCE overrides the folder built as
# the working tree (a more-stratagem-slots folder with src/ and hellforge-mod.json). Run it from Git Bash.
set -u

mod=more-stratagem-slots
root=$(cd "$(dirname "$0")/.." && pwd)
zig=${HELLFORGE_ZIG:-/b/Projects/hellforge/hellforge/tools/zig/zig.exe}
sdk=${HELLFORGE_SDK:-B:/HellForge/app/sdk}
source=${MSS_SOURCE:-$root/$mod}

logs=1
extra=0
keep=0
ref=HEAD
for arg in "$@"; do
    case $arg in
        --no-logs) logs=0 ;;
        --extra) extra=1 ;;
        --keep) keep=1 ;;
        -*) echo "usage: tests/run.sh [--no-logs] [--extra] [--keep] [baseline ref]" >&2; exit 2 ;;
        *) ref=$arg ;;
    esac
done

temp=$(mktemp -d "${TMPDIR:-/tmp}/mss-tests.XXXXXX") || exit 2
if [ "$keep" = 1 ]; then echo "temp folder: $temp"; else trap 'rm -rf "$temp"' EXIT; fi
# Zig's caches too: nothing is written into the repository
export ZIG_GLOBAL_CACHE_DIR="$temp/zig-cache" ZIG_LOCAL_CACHE_DIR="$temp/zig-cache"

# Builds <folder>/src into <out>/stratagem_slots.dll as HellForge does (every .c and .cpp under src, sorted), with the
# folder's manifest beside it.
build_mod() {
    folder=$1 out=$2
    mkdir -p "$out" || return 1
    (cd "$folder/src" && find . -type f \( -name '*.c' -o -name '*.cpp' \) | LC_ALL=C sort) > "$out/sources.txt"
    [ -s "$out/sources.txt" ] || { echo "no sources under $folder/src" >&2; return 1; }
    cp "$folder/hellforge-mod.json" "$out/" || return 1
    [ ! -f "$folder/hmk-mod.json" ] || cp "$folder/hmk-mod.json" "$out/" || return 1
    (
        cd "$temp" || exit 1
        src=$(cygpath -m "$folder/src")
        set --
        while IFS= read -r file; do set -- "$@" "$src/${file#./}"; done < "$out/sources.txt"
        "$zig" c++ -std=c++17 -target x86_64-windows-gnu -shared -O2 -Wall -Werror -Wno-unused-parameter -s \
            -I "$sdk" "$@" -o "$(cygpath -m "$out")/stratagem_slots.dll"
    )
}

# The second mod of tests/scenarios/two, in <out>/second.
second_mod() {
    mkdir -p "$1/second" && cp "$1/stratagem_slots.dll" "$1/second/second_mod.dll" &&
        sed -e 's/"id": *"[^"]*"/"id": "hariyomari.second-mod"/' -e 's/"version": *"[^"]*"/"version": "1.2.3"/'             "$1/hellforge-mod.json" > "$1/second/hellforge-mod.json" &&
        { [ ! -f "$1/hmk-mod.json" ] || cp "$1/hmk-mod.json" "$1/second/"; }
}

echo "building the host, the baseline ($ref) and the working tree"
(cd "$temp" && "$zig" c++ -std=c++17 -target x86_64-windows-gnu -O1 -Wall -Wno-unused-parameter -I "$sdk" \
    "$(cygpath -m "$root/tests/host/host.cpp")" -o host.exe -lshell32) || { echo "the host did not build" >&2; exit 2; }
mkdir "$temp/tree" "$temp/runs" || exit 2
git -C "$root" archive "$ref" "$mod" | tar -x -C "$temp/tree" || { echo "no baseline tree at $ref" >&2; exit 2; }
# git archive leaves a submodule's files out, so the kit comes from its own repository at the commit the ref records,
# into the folder the ref had it in (src/kit at first, src/mod-kit since)
git -C "$root" ls-tree -r "$ref" "$mod/src" | awk '$2 == "commit" { print $3, $4 }' | while read -r kit path; do
    mkdir -p "$temp/tree/$path" || exit 2
    git -C "$root/$mod/src/mod-kit" archive "$kit" | tar -x -C "$temp/tree/$path" ||
        { echo "the kit's commit $kit is not in $mod/src/mod-kit" >&2; exit 2; }
done || exit 2
build_mod "$temp/tree/$mod" "$temp/base" || { echo "the baseline did not build" >&2; exit 2; }
build_mod "$source" "$temp/work" || { echo "the working tree did not build" >&2; exit 2; }
second_mod "$temp/base" && second_mod "$temp/work" || { echo "the second mod could not be made" >&2; exit 2; }

# One transcript, in a work folder of its own (the host prints its path as <work>, so the two sides still compare).
run_one() {
    work=$temp/runs/$(basename "$3" .txt)
    [ ! -e "$work" ] || { echo "$work is there already" >&2; exit 2; }
    set -- "$1" "$2" "$3" "$(cygpath -w "$2/stratagem_slots.dll")"
    case $1 in */two/*) set -- "$@" "$(cygpath -w "$2/second/second_mod.dll")" ;; esac
    scenario=$1 out=$3
    shift 3
    "$temp/host.exe" "$(cygpath -w "$scenario")" "$(cygpath -w "$work")" "$@" > "$out"
}

failed=0
set -- "$root"/tests/scenarios/*.txt "$root"/tests/scenarios/two/*.txt
[ "$extra" = 1 ] && set -- "$@" "$root"/tests/scenarios/extra/*.txt
for scenario in "$@"; do
    [ -e "$scenario" ] || continue
    name=$(basename "$scenario" .txt)
    run_one "$scenario" "$temp/base" "$temp/$name.base.txt"; base_exit=$?
    run_one "$scenario" "$temp/work" "$temp/$name.work.txt"; work_exit=$?
    if [ "$logs" = 0 ]; then
        for side in base work; do
            grep -v '^\(\[[0-9]*\] \)\?log: ' "$temp/$name.$side.txt" > "$temp/$name.$side.cmp"
        done
    else
        cp "$temp/$name.base.txt" "$temp/$name.base.cmp"
        cp "$temp/$name.work.txt" "$temp/$name.work.cmp"
    fi
    if ! diff -u --label "$name ($ref)" --label "$name (working tree)" "$temp/$name.base.cmp" "$temp/$name.work.cmp" \
        > "$temp/$name.diff"; then
        echo "$name: DIFFERENT"
        cat "$temp/$name.diff"
        failed=1
    elif [ "$base_exit" != 0 ] || [ "$work_exit" != 0 ]; then
        # the same transcript, but it ends in a crash or a host error
        echo "$name: FAILED (host exit $base_exit and $work_exit)"
        tail -n 3 "$temp/$name.work.txt"
        failed=1
    else
        echo "$name: same ($(wc -l < "$temp/$name.work.txt" | tr -d ' ') lines)"
    fi
done
exit $failed
