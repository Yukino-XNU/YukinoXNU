# 里程碑 D 实际开发核查（M68-R1 基线）

日期：2026-11-27
指南：`docs/upstream/YukinoXNU-Agent-Porting-Guide.md`（SHA256 `a0d358c7…b6117`）
基线：`M68-R1-REAL-STAGE19` / `fba7eec`

## 1. 已核对的源码事实

### Post-0x19 顺序

```text
yukino_trace_disable (0x19)
→ set_mmu_ttb / flush_mmu_tlb
→ arm_vm_init
→ pmap_bootstrap
→ PE_consistent_debug_inherit
→ serial_init
→ kernel_startup_initialize_upto(STARTUP_SUB_KPRINTF)
→ kprintf
→ PE_create_console
→ switch_to_video_console / initialize_screen
```

### CHOPIN 与 corot 的实际差异

CHOPIN 的 XNU 平台输入目前是 stub：

```text
platform/mediatek/MT6893/yukino_display_chopin_stub.c
platform/mediatek/MT6893/yukino_platform_chopin_stub.c
```

- `yukino_display_prepare/activate/present` 返回 `-1`；
- `lk_xnu_platform_ufs*`、buttons、touch 返回 `-1`；
- `XNU_DEVICE_SOURCES :=` 为空；
- corot 有真实 `xnu_touch.c`、`xnu_buttons.c`、`xnu_power.c`、`xnu_wifi.c`，以及 MT6985 display 实现。

这些 stub 是当前 CHOPIN D 阶段缺少的平台适配，不应改成“返回成功”的伪实现。

### BootArgs 显示输入

`application/xnu/boot_args.c` 只在：

```c
fb->format == LK_PIXEL_XRGB8888 || fb->format == LK_PIXEL_ARGB8888
```

时填写 `Boot_Video`。CHOPIN `devices/mediatek/xiaomi-chopin/framebuffer.c` 当前使用
`LK_PIXEL_XRGB8888`，因此该条件本身满足；不能把为 BGRA 的显示直接当同一格式。

## 2. 缺失的硬件证据（不能猜测）

要真正实现 CHOPIN `yukino_display_prepare/activate/present`，至少需要：

1. CHOPIN DSI/display controller 的完整寄存器窗口、时钟、复位、电源域；
2. 面板 command/video mode、初始化序列、TE/VSYNC 条件；
3. 当前 LK framebuffer 与 scanout 的对应关系（已有 0x78E0C000/4352/1080x2400/eBGRA8888 证据，但不足以驱动 DSI）；
4. 原生 VC 在 0x19 后的实际调用证据。

当前 FDT/ADT 只有 `mediatek,display` 资源与 LK simplefb，没有可安全写 DSI 的完整寄存器表；直接写会违反指南“不得猜测寄存器/地址”。

## 3. 已完成的实际源码工作

- 保存并校验原始指南；
- `AGENTS.md` 强制官方 A–F 路线；
- `MILESTONE_MAP.md` 更新为 A 完成、B/C 部分、D 当前、E 仅 QEMU；
- 确认 CHOPIN XNU display/platform 仍是 stub，未伪报成功；
- 未修改 `xnu/upstream`，未新增色块，未刷机。

## 4. 下一项可执行的 D 代码任务

在获得上述显示证据前，不能安全实现真实 `yukino_display_*`。可立即执行且不猜测硬件的最小 D 任务：

**D2a：post-0x19 日志路径**

- 复用上游 `serial_init`/`kprintf`/pstore，不新增色块；
- 先确认 CHOPIN `serial_init` 返回值和 `PE_create_console` 是否到达；
- 若 serial 不可用，使用已有 pstore 区映射（不写 framebuffer），记录 pmap/PE 阶段；
- 该日志补丁必须放在 common/SoC/device 分层目录，不改 `xnu/upstream`。

## 5. 结论

指南第 10 章要求“先定位 XNU 最早进入阶段，再推进 VM、平台专家、计时器/IRQ、调度与 BSD”。当前 M68-R1 已定位到 0x19，但 post-0x19 仍缺可靠证据；CHOPIN 的 XNU display/platform stub 是明确的平台适配缺口，且缺少真实显示寄存器证据。下一步应实现 post-0x19 日志证据，而不是伪实现 display 成功。
