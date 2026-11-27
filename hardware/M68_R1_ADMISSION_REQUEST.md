# M68-R1 单次真机恢复实验授权申请

日期：2026-11-27
目的：验证移除 bind-time strip 写入后，LK 菜单与 0x30/A–E 是否恢复；不新增功能。

## 候选

```text
IMG    40043fab9c14fad0f7256fb825b1daa92f178c32f1935c0f922c918d27b0a905
LK     5f2cec6bba0b73857fb79809ec099e0b8f965ac2d2f2d1868d308fedd7da3c81
FREEZE 7e47cd20e9d5e23494ce25efd197f37925ede51e2ca29270533ecf82e9f2d0a2
```

XNU kernel/payload 与 M68 相同；只改 LK：删除 `lk_simplefb_bind` 的提前 strip 写入，首次 marker 时再清 marker 区域。

## 证据

- QEMU A–E 各 1024 px，位置/颜色正确；
- QEMU PID1 全回归通过；
- M65 vs M68：`lk_main`/`main_continue` 等长同代码，唯一 pre-menu 差异为 bind strip write；
- M68 真机 FAILED logo loop，未进入 LK 菜单。

## 授权范围

一次 `boot_b` 写入、一次启动、一次 Volume Up、150 秒上限；结束后恢复原厂 `boot_b`；不切槽、不改 AVB/vbmeta、不写其他分区、不重试、不执行 fastboot boot/fetch。

观察重点：LK 菜单是否出现；0x30 后 A–E 色块；是否突破 0x30、D/E、Darwin/VC。

当前未刷机、未操作真机。
