#!/usr/bin/env python3
"""Task B runner: boot the real LK QEMU image with the RAM-root payload and
record BSD root mount, test PID 1, EL0 console writes and blocking syscalls."""
import argparse, hashlib, json, socket, struct, subprocess, sys, time
from pathlib import Path

ROOT = Path('/mnt/d/IOS/YukinoXNU-Official-Dev')
QEMU = 'qemu-system-aarch64'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--name', default='m27-init-v9-q')
    ap.add_argument('--lk', required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--timeout', type=float, default=60.0)
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    tmp = Path('/tmp/m27a'); tmp.mkdir(exist_ok=True)
    dtb = tmp / 'q.dtb'
    if not dtb.is_file():
        subprocess.run(['dtc', '-I', 'dts', '-O', 'dtb', '-o', str(dtb), str(ROOT / 'tools/m9x/qemu-chopin-fb.dts')], check=True)
    frame = tmp / 'frame-init.bin'
    if not frame.is_file():
        frame.write_bytes(bytes([0xA5]) * 0x9F6000)
    pmsg = ROOT / 'evidence/chopin-test7-2026-11-25/PMSG_ZONE.bin'
    console = ROOT / 'evidence/chopin-test7-2026-11-25/CONSOLE_ZONE.bin'
    sock = tmp / (args.name + '.sock')
    serial = args.out / 'serial.log'
    for p in (sock, serial):
        if p.exists():
            p.unlink()
    cmd = [QEMU, '-machine', 'virt,gic-version=3,virtualization=off', '-cpu', 'max', '-smp', '8', '-m', '4096M',
           '-display', 'none', '-nic', 'none', '-kernel', str(Path(args.lk)), '-dtb', str(dtb),
           '-device', f'loader,file={pmsg},addr=0x470d0000,force-raw=on',
           '-device', f'loader,file={console},addr=0x4704f000,force-raw=on',
           '-device', f'loader,file={frame},addr=0x453ec000,force-raw=on',
           '-serial', f'file:{serial}', '-qmp', f'unix:{sock},server,nowait']
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    for _ in range(100):
        if sock.exists():
            break
        if proc.poll() is not None:
            raise SystemExit('qemu exited: ' + proc.stderr.read()[:2000])
        time.sleep(0.1)
    deadline = time.monotonic() + args.timeout
    seen = b''
    while time.monotonic() < deadline:
        try:
            seen = serial.read_bytes()
        except FileNotFoundError:
            seen = b''
        if b'MACH Reboot' in seen or (b'panic(cpu' in seen and b'Yukino init' not in seen):
            break
        if seen.count(b'Yukino init: timer sleep returned') >= 2 and b'Yukino init: EL0 PID 1 console ready' in seen:
            time.sleep(1.0)
            break
        time.sleep(0.5)
    seen = serial.read_bytes() if serial.exists() else b''
    (args.out / 'serial.log').write_bytes(seen)
    fb = tmp / (args.name + '-frame.bin')
    pz = tmp / (args.name + '-pmsg.bin')
    lk = tmp / (args.name + '-lk.bin')
    try:
        c = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); c.connect(str(sock)); c.recv(4096)
        c.sendall(json.dumps({'execute': 'qmp_capabilities'}).encode() + b'\n'); c.recv(4096)
        # Resolve lk_boot_status from the image's own symbol table; never use a
        # cross-version fixed physical address.
        nm = subprocess.run(['llvm-nm', str(Path(args.lk).with_suffix('.elf'))], capture_output=True, text=True).stdout
        st = 0
        for line in nm.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[2] == 'lk_boot_status':
                st = int(parts[0], 16)
                break
        status_pa = 0x40080000 + st
        for command in (f'pmemsave 0x453ec000 0x9F6000 "{fb}"', f'pmemsave 0x470d0000 0x10000 "{pz}"',
                        f'pmemsave {status_pa:#x} 0x70 "{lk}"'):
            c.sendall(json.dumps({'execute': 'human-monitor-command', 'arguments': {'command-line': command}}).encode() + b'\n')
            c.recv(65536)
        c.sendall(json.dumps({'execute': 'quit'}).encode() + b'\n'); c.close()
    except Exception as e:
        print('qmp dump failed', e)
    try:
        proc.wait(timeout=5)
    except Exception:
        proc.kill()
    for src, dst in ((fb, 'frame.bin'), (pz, 'pmsg.bin'), (lk, 'lk-status.bin')):
        if src.exists():
            (args.out / dst).write_bytes(src.read_bytes())
    lkdata = lk.read_bytes() if lk.exists() else b''
    markers = {
        'bsd_root_md0': b'BSD root: md0' in seen,
        'launchd_load_attempt': b'load_init_program: attempting to load /sbin/launchd' in seen,
        'el0_console_ready': b'Yukino init: EL0 PID 1 console ready' in seen,
        'pid_hibernate_syscall': b'Yukino init: pid_hibernate(-1) syscall returned without SIGSYS' in seen,
        'timer_sleeps': seen.count(b'Yukino init: timer sleep returned'),
        'xnu_entry_evidence': b'Darwin Kernel Version 22.6.0' in seen,
        'ramdisk_device': b'Added memory device md0' in seen,
        'panic': b'panic(cpu' in seen,
        'mach_reboot': b'MACH Reboot' in seen,
    }
    result = {
        'name': args.name,
        'lk_sha256': hashlib.sha256(Path(args.lk).read_bytes()).hexdigest(),
        'serial_sha256': hashlib.sha256(seen).hexdigest(),
        'markers': markers,
        'xnu_status': struct.unpack_from('<Q', lkdata, 8)[0] if len(lkdata) >= 16 else None,
        'xnu_ready': 1 if (len(lkdata) >= 16 and struct.unpack_from('<Q', lkdata, 8)[0] == 6) else 0,
        'passed': all(markers[k] for k in ('bsd_root_md0', 'launchd_load_attempt', 'el0_console_ready',
                                           'pid_hibernate_syscall', 'ramdisk_device')) and markers['timer_sleeps'] >= 2
                  and not markers['mach_reboot'],
    }
    (args.out / 'validation.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result, indent=2))
    if not result['passed']:
        tail = seen[-3000:].decode('ascii', 'replace')
        print('--- serial tail ---\n' + tail)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
