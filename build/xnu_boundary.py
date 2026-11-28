"""The current, explicitly tested standalone-XNU dependency boundary."""
# kernel_cpu.cpp's SMP bring-up text: the boot CPU reports its SGI delivery and
# startAll() then reports the online topology. The marker tracks the deepest
# reliably-observable checkpoint before subsystem bring-up continues.
STOP_MARKER = b'XNU SMP online=1/1'
STOP_REASON = 'native platform, boot CPU and SMP topology registered; RAM-root PID 1 tested separately'
TRUST_CACHE_UNAVAILABLE = b'trust-cache service unavailable: Image4=missing AMFI=missing'
MAC_INITIALIZED = b'MAC Framework successfully initialized'


def validate_boundary(output):
    for marker in (STOP_MARKER, b'native ADT platform registered', TRUST_CACHE_UNAVAILABLE, MAC_INITIALIZED):
        if marker not in output:
            raise ValueError(f'expected XNU checkpoint missing: {marker!r}')
    if b'image4 interface not available' in output or b'amfi interface not available' in output:
        raise ValueError('missing-provider startup panic regressed')
