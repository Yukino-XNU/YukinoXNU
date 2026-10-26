/* Minimal Darwin EL0 PID 1. No dyld, libc or Apple launchd code. */
.text
.globl _start
.p2align 2
_start:
    mov x9, sp
    and x9, x9, #~15
    mov sp, x9
    sub sp, sp, #16
    mov x16, #20                 // getpid
    svc #0x80
    b.cs failed
    cmp x0, #1
    b.ne failed
    adr x0, console
    mov x1, #2                  // O_RDWR
    mov x2, #0
    mov x16, #5                 // open
    svc #0x80
    b.cs failed
    mov x19, x0
    // SpringBoard calls pid_hibernate(-1) when completing a Home transition.
    // Exercise the real syscall table; a nosys entry would kill PID 1 with SIGSYS.
    bl hibernate_test
    adr x1, hibernate_ready
    adr x2, hibernate_end
    sub x2, x2, x1
    bl output
    adr x1, ready
    adr x2, heartbeat
    sub x2, x2, x1
    bl output
sleep:
    mov x9, #5
    str x9, [sp]                // select may modify its timeval; reset each time
    str xzr, [sp, #8]
    mov x0, #0
    mov x1, #0
    mov x2, #0
    mov x3, #0
    mov x4, sp
    mov x16, #93                // select, blocking in the real kernel
    svc #0x80
    b.cs sleep                  // retry interrupted sleep
    bl hibernate_test           // repeat after scheduling and timer interrupts
    adr x1, heartbeat
    adr x2, message_end
    sub x2, x2, x1
    bl output
    b sleep
hibernate_test:
    mov w0, #-1
    mov x16, #435               // native no-freezer profile returns success
    svc #0x80
    b.cs failed
    cbnz x0, failed
    ret
output:
    mov x20, x1
    mov x21, x2
write_more:
    mov x0, x19
    mov x1, x20
    mov x2, x21
    mov x16, #4                 // write; handle short writes
    svc #0x80
    b.cs failed
    cbz x0, failed
    cmp x0, x21
    b.hi failed
    add x20, x20, x0
    subs x21, x21, x0
    b.ne write_more
    ret
failed:
    mov x0, #42
    mov x16, #1                 // intentional init-exit panic gives an error report
    svc #0x80
    b failed
console:
    .asciz "/dev/console"
hibernate_ready:
    .ascii "Yukino init: pid_hibernate(-1) syscall returned without SIGSYS\n"
hibernate_end:
ready:
    .ascii "Yukino init: EL0 PID 1 console ready\n"
heartbeat:
    .ascii "Yukino init: timer sleep returned\n"
message_end:
