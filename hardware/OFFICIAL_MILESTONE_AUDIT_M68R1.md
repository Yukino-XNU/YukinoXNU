# 官方 A–F 里程碑符合性审核（M68-R1 基线）

日期：2026-11-27
基线：`fba7eec9020efa42ae89f1f243a2fab73dbfbc92` / tag `M68-R1-REAL-STAGE19`

## 0. 指南文件可用性

官方文件 `YukinoXNU-Agent-Porting-Guide (1).md` 当前不在 Windows 工作区，也不在 WSL
`/root/yx` 可见路径；已核对 `MILESTONE_MAP.md`、`M9C_COMPLIANCE_AUDIT.md`、
`PROJECT_STATUS.md`、`ARCHITECTURE.md`。本审核以这些已归档的官方指南审核结果为准；
第 10 章的逐字验收标准无法再次读取。该缺口不改变下面的实际能力判断。

## 1. 里程碑状态

| 官方 | 内容 | 状态 | 证据 | 未完成 |
|---|---|---|---|---|
| A | 原厂 bootloader → 项目 LK | **完成** | M68-R1 真机 LK 菜单恢复；照片/Stage；原厂 boot_b 恢复 | 无（菜单与 handoff 已确认） |
| B | 早期日志、显示、按键、硬件信息 | **基本完成** | LK 菜单、simplefb 文本、framebuffer 可见、按键菜单、Stage 0x0A/0x50 等 | 真机 UART/Serial 无；原生 XNU console 未起 |
| C | timer、GIC、PSCI、entropy、内存 handoff | **部分完成** | XNU 早期 Stage 0x50/0x52/0x53/0x54/0x57/0x59/0x5A/0x5B/0x5C/0x58/0x55/0x56/0x51；QEMU Group1 timer IRQ selftest PASS | 真机后续 IRQ/scheduler 未验证 |
| D | 原生 XNU 构建、移交、Platform Expert、原生 console/log | **进行中（当前）** | XNU 真机 handoff 到 0x19；XNU Mach-O/payload；QEMU PID1 | Darwin/原生 VC/console_init/serial 真机未出现 |
| E | 存储与最小 PID1 | **未完成（仅 QEMU）** | QEMU md0/BSD root/EL0 PID1/timer sleep | 真机未验证 |
| F | iOS 用户态、显示、输入 | **未开始** | — | — |

## 2. 当前 D 阶段的真实边界

已确认：

```text
LK menu → entering XNU → ... → 0x30 → 0x19
```

0x19 是 `yukino_trace_disable()` 的首个 trace；之后 trace 关闭，不能再把“没有新 Stage”
解释成 XNU 停止。当前没有独立的 post-0x19 证据通道。

D 阶段未完成项：

1. 确认 0x19 后 `arm_vm_init` 是否返回；
2. 确认 `pmap_bootstrap` 后 `PE_consistent_debug_inherit → serial_init →
   kernel_startup_initialize_upto → PE_create_console` 的实际执行；
3. 原生 VC `switch_to_video_console/initialize_screen` 是否到达；
4. Darwin/kprintf、console_init、timer IRQ、scheduler、BSD。

## 3. 下一项实际开发任务

**D2：Post-0x19 Platform Expert / Native Console bring-up**

顺序：

```text
yukino_trace_disable
→ set_mmu_ttb / pmap_bootstrap
→ PE_consistent_debug_inherit
→ serial_init
→ kernel_startup_initialize_upto
→ kprintf
→ PE_create_console
→ switch_to_video_console / initialize_screen
→ native VC text
```

约束：

- 不再新增自制色块或 A–E 诊断；
- 优先复用现有 Platform Expert/native VC；
- 先证明 0x19 后是否继续执行，再修 VC；
- 若需要诊断，使用已有 PMSG/pstore 或已有 `PE_state.video`，不做全屏 cache clean；
- 保持 M68-R1 的 LK 菜单路径，不引入启动回退。

## 4. 结论

当前官方主路线是 **D**，不是新增 M69 功能。M68-R1 完成 A 并推进到 D 的 XNU 早期
移交，但 D 的 Darwin/原生 console 验收尚未完成。下一步必须围绕 post-0x19 的实际执行
证据和 upstream native console，而不是继续色块/诊断功能。
