#!/usr/bin/env bash
set -euo pipefail
# Build the pinned iOS userland from the IPSW. By default the result is the
# fully usable desktop root: a GUI root is assembled and verified first, then
# cloned with Setup completion so it boots straight to the desktop (boot it
# with yukino-desktop=1). The pinned IPSW in ipsw/source.json is downloaded
# automatically when absent, only the selected components are extracted, and
# the pinned APFS/HFS tools are built on first use.
#   ./ios.sh                 build the GUI base and the desktop root
#   ./ios.sh --base-only     stop after the GUI base
#   ./ios.sh --plan-only     validate every source entry, write no image
#   ./ios.sh --size-mib N    request an N MiB base image
# IOS_BASE_OUT / IOS_DESKTOP_OUT override the output paths; IOS_JOBS caps the
# tool build parallelism. The device's XNU patches are applied by the kernel
# build (devices/<...>/xnu), not here.
entry=${BASH_SOURCE[0]}
while [[ -L "$entry" ]]; do
    base=$(cd -P -- "$(dirname -- "$entry")" && pwd)
    entry=$(readlink "$entry")
    [[ "$entry" = /* ]] || entry="$base/$entry"
done
base=$(cd -P -- "$(dirname -- "$entry")" && pwd)
if ! command -v python3 >/dev/null 2>&1; then
    if ! command -v apt-get >/dev/null 2>&1; then
        echo 'python3 is required; automatic bootstrap supports Debian/Ubuntu apt-get.' >&2
        exit 1
    fi
    installer=()
    if [[ $(id -u) != 0 ]]; then
        command -v sudo >/dev/null && sudo -n true || { echo 'Installing python3 requires root or existing sudo access.' >&2; exit 1; }
        installer=(sudo -n)
    fi
    "${installer[@]}" apt-get update
    "${installer[@]}" apt-get install -y --no-install-recommends python3 ca-certificates
fi
cd -- "$base"
pin=$(python3 -c 'import json; d=json.load(open("ipsw/source.json")); print(d["filename"])')
build=$(python3 -c 'import json; d=json.load(open("ipsw/source.json")); print(d["build"])')
jobs=${IOS_JOBS:-$(nproc 2>/dev/null || echo 8)}
if [[ ! -f "ipsw/$pin" ]]; then
    echo "IPSW missing; fetching $pin" >&2
    python3 build/fetch-ios.py fetch
fi
if [[ ! -f "ipsw/extracted/$build/components.json" ]]; then
    echo "Extracting selected components from $pin" >&2
    python3 build/fetch-ios.py extract
fi
if [[ ! -x "build/tools/ios-root/bin/apfs-fuse" ]]; then
    echo "Building pinned iOS root tools" >&2
    python3 build/bootstrap-ios-tools.py --jobs "$jobs"
fi
base_out=${IOS_BASE_OUT:-out/ios-root/ios-20H392.hfs}
desktop_out=${IOS_DESKTOP_OUT:-out/ios-root/ios-20H392-desktop.hfs}
plan_only=0
base_only=0
size_args=()
while (( $# )); do
    case $1 in
        --plan-only) plan_only=1; shift ;;
        --base-only) base_only=1; shift ;;
        --size-mib)
            [[ $# -ge 2 ]] || { echo 'ios.sh: --size-mib needs a value' >&2; exit 2; }
            size_args=(--size-mib "$2"); shift 2 ;;
        -h|--help) sed -n '3,15s/^# \{0,1\}//p' "$0"; exit 0 ;;
        *) echo "ios.sh: unknown argument: $1" >&2; exit 2 ;;
    esac
done
if (( plan_only )); then
    exec python3 build/prepare-ios-root.py --gui --plan-only "${size_args[@]+"${size_args[@]}"}"
fi
mkdir -p -- "$(dirname -- "$base_out")"
base_args=(--gui --output "$base_out")
if (( ${#size_args[@]} )); then
    base_args+=("${size_args[@]}")
fi
if [[ ! -f "$base_out" ]]; then
    echo "Building GUI root base: $base_out" >&2
    python3 build/prepare-ios-root.py "${base_args[@]}"
else
    echo "GUI root base ready: $base_out" >&2
fi
if (( base_only )); then
    echo "Output: $base_out" >&2
    exit 0
fi
if [[ -f "$desktop_out" ]]; then
    echo "Desktop root ready: $desktop_out" >&2
    echo "Output (boot with yukino-desktop=1): $desktop_out" >&2
    exit 0
fi
echo "Building fully usable desktop root: $desktop_out" >&2
python3 build/prepare-ios-desktop.py --base "$base_out" --output "$desktop_out"
echo "Output (fully usable, boot with yukino-desktop=1): $desktop_out" >&2
