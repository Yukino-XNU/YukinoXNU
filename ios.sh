#!/usr/bin/env bash
set -euo pipefail
# Build the pinned iOS userland (the HFSX root image) from the IPSW.
# The pinned IPSW in ipsw/source.json is downloaded automatically when absent,
# only the selected components are extracted, the pinned APFS/HFS tools are
# built on first use, then the root image is assembled and verified.
# Extra arguments are passed to build/prepare-ios-root.py (e.g. --gui,
# --size-mib, --plan-only). Set IOS_JOBS to cap the tool build parallelism.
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
exec python3 build/prepare-ios-root.py "$@"
