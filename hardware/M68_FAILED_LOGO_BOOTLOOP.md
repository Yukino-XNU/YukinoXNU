# M68 真机单次实验结果

日期：2026-11-27
候选：`boot-v2-m68-probe.img`
结果：**FAILED — Logo 无限重启，未进入 LK 菜单；已恢复原厂 boot_b；未重试**

## 1. 准入与预检

- Gate：`ADMITTED M68-CHOPIN-MARKER-STRIP`
- IMG：`84c2fffcb30ae420e137e6ba76dbcd27f0150e7b226f022df59205cbdb2e9f70`
- LK：`4655047413ad5df351e48f58201fd109154e615f01fd88be5ba3a6743e259273`
- FREEZE：`ca4ecad1c1b5d16e7e8b5f57110d714d0ab25be8b0b5e8f53adce6bff0c14fa2`
- slot `_b`，boot_completed=1，Magisk root
- boot_a/boot_b 与原厂备份一致
- expdb baseline `b0fc37fe...`，pstore 空
- fastboot 恢复路径与 boot_b 备份哈希已确认

## 2. 单次写入与启动

```text
2026-11-27T07:16:05Z Writing 'boot_b' OKAY
2026-11-27T07:16:05Z fastboot reboot OKAY
```

用户实际观察：

> 屏幕又只有LOGO了 无限重启

未出现 LK 菜单，未按 Volume Up，未看到 A–E 色块或任何 Stage。
因此本轮没有 Darwin/VC/0x19/0x30 证据。

## 3. 恢复

```text
2026-11-27T07:17:42Z Writing factory boot_b OKAY
2026-11-27T07:18:12Z slot=_b boot_completed=1 bootreason=reboot
2026-11-27T07:18:12Z magisk=root
2026-11-27T07:18:13Z boot_a=b892a582... boot_b=9138b74e...
2026-11-27T07:18:13Z pstore=empty
```

- expdb post：`b0b585d7c58b6e464ad35fc623b37f78d511bec11be3129ad8f2b917337dd75e`
- pstore post：空
- 未切槽、未改 AVB/vbmeta、未写其他分区、未重试、未执行 fastboot boot/fetch

## 4. 结论

1. M68 在真机上 **Logo 无限重启，未进入 LK 菜单**。
2. QEMU 离线 A–E/PID1 通过不能替代真实硬件验证。
3. M68 硬件候选失败；不重试、不复用该镜像。
4. 最高已确认真机 Stage 仍为 **0x30**。
5. M65 UNPROVEN；M66 ABORTED；M67 PREFLIGHT_FAILED。
6. 源码归档/GitHub 分支仍保留，但 M68 真机结果为 FAILED，不得作为准入选代。

## 5. 后续边界

- 不基于 M68 继续真机实验。
- M68 失败原因需离线排查，重点核对恢复后的 LK 源码是否与 M67 原始 LK 行为一致，以及 marker strip 初始化是否在真实 framebuffer 映射前执行。
- 未取得新授权前不刷机、不重试。
