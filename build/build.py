#!/usr/bin/env python3
"""Product-selected build entry; all hardware policy stays in product/SoC makefiles."""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess

from config import ROOT, products, resolve
from dependencies import ensure, profiles


def main():
    p = argparse.ArgumentParser(description=__doc__, epilog=(
        "Examples:\n  ./build.sh --list\n  ./build.sh xiaomi-corot debug\n"
        "  ./build.sh xiaomi-corot -j24        (LK + v2 image + native XNU kernel)\n"
        "  ./build.sh xiaomi-corot noxnu -j24  (LK + v2 image only)\n"
        "  ./build.sh qemu-virt release -j 8\n"
        "  ./build.sh xiaomi-corot debug --target boot-v2 --diagnostic ramoops-display "
        "--xnu-bootstrap --boot-header PATH --vendor-boot PATH --fdt PATH\n"
        "  ./build.sh xiaomi-corot debug --target xnu-linux"),
        formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("product", nargs="?")
    p.add_argument("variant", nargs="?", choices=("debug", "release", "noxnu", "debug-noxnu"),
                   default="release",
                   help="noxnu variants skip the native XNU kernel build")
    p.add_argument("--list", action="store_true", help="list discovered products")
    p.add_argument("--target", action="append", default=[], help="make target; repeat for several")
    p.add_argument("-j", "--jobs", type=int, default=min(os.cpu_count() or 1, 12))
    p.add_argument("--toolchain", choices=("gnu", "llvm"), default="gnu")
    p.add_argument("--diagnostic", default=None)
    p.add_argument("--xnu-bootstrap", action="store_true")
    p.add_argument("--out", type=Path, help="override LK output directory")
    p.add_argument("--xnu-out", type=Path, help="isolated native XNU build directory")
    p.add_argument("--boot-header", type=Path)
    p.add_argument("--vendor-boot", type=Path)
    p.add_argument("--fdt", type=Path)
    p.add_argument("--xnu-bundle", type=Path)
    p.add_argument("--wifi-bundle", type=Path)
    p.add_argument("--android-image-bundle", type=Path)
    p.add_argument("--boot-kernel-compression", choices=("gzip", "none", "lz4"), default=None,
                   help="boot image kernel field compression")
    p.add_argument("--set", action="append", default=[], metavar="NAME=VALUE", help="extra make variable; repeatable")
    p.add_argument("--dry-run", action="store_true", help="print the exact command without executing it")
    p.add_argument("--check-deps", action="store_true", help="check dependencies without installing or building")
    p.add_argument("--deps-only", action="store_true", help="install missing host dependencies without building")
    p.add_argument("--all-deps", action="store_true", help="check/install dependencies for all Linux build and test targets")
    a = p.parse_args()
    if a.list:
        if a.product:
            p.error("--list does not take a product")
        for name, path in sorted(set(products().values())):
            print(f"{name:24} {path}")
        return 0
    if not a.product:
        p.error("select a product, or use --list")
    if not 1 <= a.jobs <= 128:
        p.error("--jobs must be between 1 and 128")
    name, config = resolve(a.product)
    no_xnu = a.variant.endswith("noxnu")
    variant = "debug" if a.variant.startswith("debug") else "release"
    # Default full build: LK, the packed v2 image and (on XNU-native devices)
    # the native XNU kernel plus its UFS payload. noxnu keeps it LK-only.
    targets = a.target or (["all", "boot-v2"] if no_xnu
                           else ["xnu-native", "all", "boot-v2"])
    if any(not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_./-]*", t) or ".." in t.split("/") for t in targets):
        p.error("invalid make target")
    cmd = ["make", "--no-print-directory", f"-j{a.jobs}", f"DEVICE={name}",
           f"DEVICE_CONFIG={config}", f"LK_DEBUG={int(variant == 'debug')}",
           f"TOOLCHAIN={a.toolchain}", f"XNU_JOBS={a.jobs}"]
    if a.diagnostic is not None:
        cmd.append(f"DIAGNOSTIC={a.diagnostic}")
    if a.xnu_bootstrap:
        cmd += ["LK_XNU_BOOTSTRAP=1"]
    paths = {"OUT": a.out, "XNU_BUILD_OUT": a.xnu_out, "BOOT_HEADER": a.boot_header,
             "VENDOR_BOOT": a.vendor_boot, "LIVE_FDT": a.fdt,
             "XNU_BUNDLE": a.xnu_bundle, "WIFI_FIRMWARE_BUNDLE": a.wifi_bundle,
             "ANDROID_IMAGE_BUNDLE": a.android_image_bundle}
    if a.boot_kernel_compression:
        cmd.append(f"BOOT_KERNEL_COMPRESSION={a.boot_kernel_compression}")
    for key, value in paths.items():
        if value is not None:
            cmd.append(f"{key}={Path(value).resolve()}")
    protected = {"DEVICE", "DEVICE_CONFIG", "SOC", "SOC_VENDOR", "PLATFORM_CONFIG", "LK_DEBUG"}
    seen = set()
    for assignment in a.set:
        key, sep, value = assignment.partition("=")
        if not sep or not re.fullmatch(r"[A-Z][A-Z0-9_]*", key) or key in protected or key in seen:
            p.error(f"invalid, repeated or reserved make variable: {key}")
        seen.add(key)
        cmd.append(f"{key}={value}")
    if no_xnu:
        # The v2 image's ramdisk slot defaults to the XNU payload; with the
        # kernel build skipped there is nothing to embed, so the slot falls
        # back to the empty diagnostic cpio instead of a missing file. The
        # kernel-slot bundle is dropped for the same reason, which also puts
        # the Android trailer back at the historical 2 MiB offset.
        cmd += ["XNU_PAYLOAD=", "XNU_BUNDLE="]
    cmd += targets
    print(f"Product: {name} | variant: {variant}{' (noxnu)' if no_xnu else ''} | configuration: {config}", flush=True)
    print(shlex.join(cmd), flush=True)
    if a.dry_run:
        return 0
    ensure(profiles(targets, a.toolchain, a.all_deps), install=not a.check_deps)
    if a.check_deps or a.deps_only:
        return 0
    # Native XNU and iOS filesystem recipes fetch their pinned tools on use.
    # LLVM LK-only builds also need a local LLVM installation on a clean tree.
    if a.toolchain == "llvm" and not (ROOT / "build/tools/llvm/usr/lib/llvm-18/bin/clang").is_file():
        subprocess.run(["python3", "build/xnu-linux.py", "tools", "--device-config", str(config), "--jobs", str(a.jobs)], cwd=ROOT, check=True)
    if "test" in targets:
        subprocess.run(["python3", "build/xnu-linux.py", "tools", "--device-config", str(config), "--jobs", str(a.jobs)], cwd=ROOT, check=True)
        subprocess.run(["python3", "build/bootstrap-ios-tools.py", "--jobs", str(a.jobs)], cwd=ROOT, check=True)
    return subprocess.run(cmd, cwd=ROOT).returncode


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (ValueError, OSError, subprocess.CalledProcessError) as e:
        raise SystemExit(str(e)) from e
