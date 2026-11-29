#!/usr/bin/env bash
set -euo pipefail
# Build the pinned iOS userland from the IPSW into a flashable raw HFSX image
# for the GPT partition XNU mounts as its root (userdata). By default the image
# is a GUI root: directories, containers and CPU-renderer settings are restored.
# The device declares anything else in <device>/ios-root.conf, including
# 'migration-complete' and 'setup-complete', which record the same-build
# migration and Setup as finished so neither flow runs on first boot. The boot
# side must advertise the development identity (XNU_DESKTOP=1 ->
# yukino-desktop=1) or MobileGestalt waits on absent Apple radios.
# The pinned IPSW in ipsw/source.json is downloaded automatically when absent,
# only the selected components are extracted, and the pinned APFS/HFS tools are
# built on first use.
#   ./ios.sh                 build out/ios-root/userdata.img (flash to userdata)
#   ./ios.sh --plan-only     validate every source entry, write no image
#   ./ios.sh --size-mib N    request an N MiB image
#   ./ios.sh --device DIR    read DIR/ios-root.conf for extra disables
# IOS_OUT / IOS_DEVICE override the output path and device dir; IOS_JOBS caps
# the tool build parallelism.
# The device's XNU patches are applied by the kernel build (devices/<...>/xnu),
# not here.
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
out=${IOS_OUT:-out/ios-root/userdata.img}
device=${IOS_DEVICE:-devices/mediatek/xiaomi-corot}
plan_only=0
size_args=()
while (( $# )); do
    case $1 in
        --plan-only) plan_only=1; shift ;;
        --size-mib)
            [[ $# -ge 2 ]] || { echo 'ios.sh: --size-mib needs a value' >&2; exit 2; }
            size_args=(--size-mib "$2"); shift 2 ;;
        --device)
            [[ $# -ge 2 ]] || { echo 'ios.sh: --device needs a directory' >&2; exit 2; }
            device=$2; shift 2 ;;
        -h|--help) sed -n '/^# Build the pinned/,/^# not here\./s/^# \{0,1\}//p' "$0"; exit 0 ;;
        *) echo "ios.sh: unknown argument: $1" >&2; exit 2 ;;
    esac
done
root_args=(--gui --no-migration)
if [[ -f "$device/ios-root.conf" ]]; then
    echo "Applying device disables: $device/ios-root.conf" >&2
    root_args+=(--disabled "$device/ios-root.conf")
fi
if (( ${#size_args[@]} )); then
    root_args+=("${size_args[@]}")
fi
if (( plan_only )); then
    exec python3 build/prepare-ios-root.py "${root_args[@]}" --plan-only
fi
mkdir -p -- "$(dirname -- "$out")"
if [[ ! -f "$out" ]]; then
    echo "Building userdata image (GUI root plus device declarations): $out" >&2
    python3 build/prepare-ios-root.py "${root_args[@]}" --output "$out"
else
    echo "userdata image ready: $out" >&2
fi
if command -v sha256sum >/dev/null 2>&1; then
    echo "sha256: $(sha256sum "$out" | cut -d' ' -f1)" >&2
fi
echo "Flash (erases the Android userdata partition): fastboot flash userdata $out" >&2
