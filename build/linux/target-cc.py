#!/usr/bin/env python3
"""Linux-native cross compiler for the experimental source-only ARM64 profile."""
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]


def arguments(args, root=ROOT):
    result = [arg for arg in args
              if arg != "-enable-trivial-auto-var-init-zero-knowing-it-will-be-removed-from-clang"]
    if not any(flag in result for flag in ("-c", "-E", "-S", "-fsyntax-only")):
        result += ["--ld-path=" + str(root / "build/tools/xnu-linux/bin/arm64-apple-darwin22-ld")]
    # LLVM otherwise lowers Mach-O global destructors to userspace __cxa_atexit.
    # The kernel uses its own __mod_term_func lifecycle, including kext unload.
    if any(arg.endswith((".cpp", ".cc", ".cxx")) for arg in result):
        result += ["-mllvm", "-disable-atexit-based-global-dtor-lowering"]
    return ["--target=arm64-apple-macos13.5", "-DYUKINO_EXPERIMENTAL_CLANG=1",
            "-include", str(root / "build/linux/compiler-compat.h"), *result]


if __name__ == "__main__":
    cc = ROOT / "build/tools/llvm/usr/lib/llvm-18/bin/clang"
    os.execv(str(cc), [str(cc), *arguments(sys.argv[1:])])
