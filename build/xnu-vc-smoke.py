#!/usr/bin/env python3
"""Check native XNU glyphs and scrolling in guest framebuffer RAM, via QMP."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import select
import socket
import struct
import subprocess
import time


def decode(raw, font):
    pixels = struct.unpack('<' + 'I' * (640 * 480), raw)
    background = Counter(pixels).most_common(1)[0][0]
    glyphs = {bytes(font[c*16:c*16+16]): chr(c) for c in range(32, 127)}
    rows = []
    for y in range(30):
        line = ''
        for x in range(80):
            mask = bytes(sum((pixels[(y*16+j)*640+x*8+i] != background) << i
                             for i in range(8)) for j in range(16))
            line += glyphs.get(mask, '?')
        rows.append(line.rstrip())
    return '\n'.join(rows) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path)
    parser.add_argument('--firmware', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--high-ram', action='store_true')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    qemu = root / 'build/tools/llvm/usr/bin/qemu-system-aarch64'
    env = os.environ.copy()
    env['LD_LIBRARY_PATH'] = str(qemu.parent.parent / 'lib/x86_64-linux-gnu') + ':' + env.get('LD_LIBRARY_PATH', '')
    args.output.mkdir(parents=True, exist_ok=True)
    qmp_path = args.output.resolve() / 'qmp.sock'
    qmp_path.unlink(missing_ok=True)
    report = {'passed': False, 'hardware_tested': False, 'ios_booted': False,
              'image_sha256': hashlib.sha256(args.image.read_bytes()).hexdigest(),
              'framebuffer': {'base': '0x5d002000', 'width': 640, 'height': 480, 'stride': 2560}}
    output = bytearray()
    command = [os.environ.get('QEMU', str(qemu)), '-machine', 'virt,gic-version=3,virtualization=on,secure=on',
               '-cpu', 'max', '-m', '16G' if args.high_ram else '512M', '-smp', '1',
               '-display', 'none', '-monitor', 'none', '-serial', 'stdio', '-nic', 'none',
               '-no-reboot', '-bios', str(args.firmware.resolve()), '-device',
               f'loader,file={args.image.resolve()},addr=0x40200000,force-raw=on',
               '-qmp', f'unix:{qmp_path},server=on,wait=off']
    try:
        with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, env=env) as proc:
            def until(marker):
                deadline = time.monotonic() + 30
                while marker not in output:
                    if time.monotonic() > deadline or proc.poll() is not None or len(output) > 256*1024:
                        raise ValueError(f'missing {marker!r}; see kernel.log')
                    if select.select([proc.stdout], [], [], .1)[0]:
                        chunk = os.read(proc.stdout.fileno(), 4096)
                        if not chunk:
                            raise ValueError('QEMU EOF')
                        output.extend(chunk)
            try:
                until(b'Volume +/-: select | Power: boot\r\n')
                proc.stdin.write(b'\r'); proc.stdin.flush()
                with socket.socket(socket.AF_UNIX) as sock:
                    sock.settimeout(5); sock.connect(str(qmp_path))
                    wire = sock.makefile('rwb', buffering=0)
                    json.loads(wire.readline())
                    def qmp(execute, arguments=None):
                        wire.write((json.dumps({'execute': execute, 'arguments': arguments or {}})+'\n').encode())
                        while True:
                            reply = json.loads(wire.readline())
                            if 'error' in reply:
                                raise ValueError(reply['error'])
                            if 'return' in reply:
                                return reply['return']
                    qmp('qmp_capabilities')
                    dump = args.output.resolve() / 'framebuffer.bin'
                    font_text = (root / 'xnu/upstream/osfmk/console/iso_font.c').read_text().split('= {', 1)[1].split('};', 1)[0]
                    font = bytes(int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]{2})', font_text))
                    if len(font) != 4096:
                        raise ValueError('unexpected native font layout')
                    deadline = time.monotonic() + 20
                    while True:
                        qmp('stop')
                        qmp('pmemsave', {'val': 0x5d002000, 'size': 640*480*4, 'filename': str(dump)})
                        raw = dump.read_bytes(); text = decode(raw, font)
                        if 'MACH Reboot' in text:
                            break
                        if time.monotonic() >= deadline:
                            (args.output / 'framebuffer.txt').write_text(text)
                            raise ValueError('native framebuffer did not reach panic; see framebuffer.txt')
                        qmp('cont')
                        if select.select([proc.stdout], [], [], .1)[0]:
                            output.extend(os.read(proc.stdout.fileno(), 4096))
                (args.output / 'framebuffer.txt').write_text(text)
                # These messages occur after more than 30 lines: their presence
                # in the 30-row canvas verifies real native scrolling as well.
                for marker in ('image4 interface not available', 'XNU Group1 timer IRQ selftest PASS delivered>=3'):
                    if marker not in text:
                        raise ValueError(f'native framebuffer missing {marker!r}')
                if 'Darwin Kernel Version' in text:
                    raise ValueError('fixture did not scroll past the initial banner')
                rgb = bytearray()
                for b, g, r, _ in struct.iter_unpack('4B', raw):
                    rgb.extend((r, g, b))
                (args.output / 'framebuffer.ppm').write_bytes(b'P6\n640 480\n255\n' + rgb)
                report.update(passed=True, native_font_verified=True, native_scrolling_verified=True,
                              framebuffer_sha256=hashlib.sha256(raw).hexdigest(),
                              stop_reason='image4 interface not available', kernel_boot_completed=False)
            finally:
                proc.terminate()
                try:
                    tail, _ = proc.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    proc.kill(); tail, _ = proc.communicate()
                output.extend(tail)
    finally:
        qmp_path.unlink(missing_ok=True)
        (args.output / 'kernel.log').write_bytes(output)
        (args.output / 'validation.json').write_text(json.dumps(report, indent=2)+'\n')
    print('Native XNU framebuffer glyphs and scrolling passed; Image4 remains the stop reason')


if __name__ == '__main__':
    main()
