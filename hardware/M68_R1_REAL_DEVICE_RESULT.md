# M68-R1 真机单次实验结果

日期：2026-11-27
结果：**BOOT RECOVERED — LK 菜单恢复，XNU 到 0x30 → 0x19；A–E 色块不可见；已恢复原厂 boot_b**

## 1. 候选

```text
IMG    40043fab9c14fad0f7256fb825b1daa92f178c32f1935c0f922c918d27b0a905
LK     5f2cec6bba0b73857fb79809ec099e0b8f965ac2d2f2d1868d308fedd7da3c81
FREEZE 7e47cd20e9d5e23494ce25efd197f37925ede51e2ca29270533ecf82e9f2d0a2
```

M68-R1 删除 bind-time strip 写入，首次 marker 时才清 marker 区。

## 2. 实际观察

用户照片确认：

```text
LK 菜单恢复
→ entering XNU
→ 0x... → 0x6C → 0x6A → 0x64 → 0x62 → 0x5D → 0x5E → 0x5F
→ 0x0B → ... → 0x10 → 0x11 → 0x30 → 0x19
```

- **最高确认 Stage：0x19**；
- **trace-retire 真机确认生效**；
- 未出现 Darwin、Serial 或原生 VC；
- 右上角 A–E 色块不可见；用户反馈屏幕右侧有轻微裁切感；
- 照片中 `stage=1d` 与 0x10/0x11 重叠，属于残留/乱序 framebuffer 文本，不纳入时间顺序。

照片 SHA256：

```text
477f102fa2a5905e1808bd2cb408720a3e1e992331bcf468cb2f5df4c2fdfcb3
dcbc87a6ae442ac94f5165cf74ca72ad0101f0da99c47f070adde74cfb8048fa
adf90543fbe8e7afe1a6f88e03b6d092e0f748e210a4b9775bbc6e2b47fecec5
```

## 3. 结论

1. M68 的 Logo 循环确由 bind-time marker strip 写入导致；M68-R1 修复后 LK 菜单恢复。
2. M65 的 `0x19` 结论此前误读；本次 M68-R1 照片明确显示 `0x19`，trace-retire 才获得真机确认。
3. 当前最高 Stage 为 **0x19**，下一步阻塞是 0x19 后 native VC/Serial/Darwin 路径。
4. A–E 色块不可见，不能据此判断 marker 代码未执行；QEMU 已证明 A–E 写入，真实屏幕右侧可能不在可见区域或存在裁切。
5. 未切槽、未改 AVB、未重试；单次实验已消耗。

## 4. 恢复

```text
2026-11-27T07:41:59Z factory boot_b OKAY
2026-11-27T07:42:31Z slot=_b boot_completed=1 magisk=root
boot_a=b892a582... boot_b=9138b74e...
pstore empty
```

- expdb baseline：`b0b585d7...`
- expdb post：`ee56ca87fec80e9e13b8a3e6542c62c6b733427f93e6838e7439662350058a92`
- pstore post：空
