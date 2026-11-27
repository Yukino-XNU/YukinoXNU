# YukinoXNU：面向 Agent 的从零适配指南

> 面向首次接触项目的开发者和编程 Agent，可独立转发使用。
> 所有源码与产物路径均相对于接收者自己克隆的仓库根目录；产品名、SoC、镜像和测试资源由适配者按目标设备填写。
> 项目仓库：https://github.com/Yukino-XNU/YukinoXNU
> 本文介绍适配方法。具体接口、工具支持范围和功能状态以所用源码版本及实际测试为准。

## 1. 先确认任务是什么

项目目标是在非苹果 ARM64 设备上，由设备原有 bootloader 启动本项目自行实现的 LK，再准备并移交给 XNU，逐步运行 iOS 用户态。

这里的 `lk` 是项目自己的实现命名。不要因为其他项目也使用 LK，就假定它们的源码、设备树、镜像格式或驱动可以直接套用。

开始工作时，先区分三种情况：

1. **同 SoC 的新机型**：优先复用已有 SoC 实现，新增板级配置、内存布局、屏幕及外设接线。
2. **新 SoC**：新增平台实现；复用通用协议、内存管理、日志、菜单、加载器等模块。
3. **已有设备补功能**：沿用已验证启动路径，只修改本次功能需要的部分。

不要把第三种任务升级成整个启动链重写，也不要用“新增一个 device.mk”代替真正的硬件适配。

## 2. 开始工作前的约定

- 读取所用仓库中的 `AGENTS.md`（如存在）、构建帮助和对应产品配置，以该版本源码作为实现依据。
- 先确认设备所有者允许哪些操作，以及由谁执行真机测试。刷写、分区修改、重启和切槽必须符合明确的测试范围。
- 记录目标设备真实的当前槽位、Virtual A/B 状态与动态分区布局。不要默认 A 槽或 B 槽，更不能把切槽当通用恢复方案。
- 保留原厂恢复材料；记录来源、设备身份、固件版本、分区、槽位、大小和哈希，不修改原始回读文件。
- 不因为某台测试设备曾经没有数据，就推定其他设备或下一轮测试可以清空 userdata。
- 提交项目源码、构建配置、测试和必要的来源清单；不混入固件、IPSW、工具链二进制、回读分区、日志、凭据或编译产物。
- 工具放 `build/tools`，构建产物、研究材料和日志放对应的 `out` 子目录，保证构建和排查结果能够持久保存。
- 凭据通过适配者自己的凭据管理方式提供，不写入源码、下载地址、日志或本文。
- 文档与提交遵守项目维护者的规则；不要把本指南理解为发布、刷机或修改分区的授权。
- 不新增无意义层级，例如让每个目录再套一层 `lk`。

### 提交命名

涉及机型的提交使用机型代号前缀，例如：

```text
codename: fix framebuffer handoff geometry
```

只涉及处理器平台时使用处理器名字，例如：

```text
SOC_MODEL: correct storage link initialization sequence
```

纯通用模块变更使用描述准确的前缀和标题。发布前核对提交内容；不得把本地研究目录或固件一并加入。

## 3. 目录职责：先决定代码属于哪里

| 位置 | 应放内容 | 不应放内容 |
| --- | --- | --- |
| `application/<module>/` | 可复用模块、协议解析、通用算法、内核适配公共层 | 某机型固定地址、板级 GPIO 编号 |
| `application/include/lk/` | 模块间接口与共享类型 | 用宏塞入所有机型的资源表 |
| `devices/<soc-vendor>/<brand-codename>/` | 机型声明、内存布局、屏幕参数、外设型号与接线、板级策略 | 可以复用的整个协议引擎 |
| `platform/<soc-vendor>/<SOC>/` | SoC 控制器、地址映射、中断、时钟、复位、电源域、平台适配 | 仅某个机型成立的 memory_map |
| `platform/common/xnu/8796/` | 当前 XNU 基线的通用补丁 | 只对一款手机成立的板级设置 |
| `platform/<soc-vendor>/<SOC>/xnu/8796/` | 处理器或 SoC 专属 XNU 补丁 | 机型专属外设接线 |
| `devices/.../<brand-codename>/xnu/8796/` | 机型专属 XNU 补丁 | 所有平台都需要的修复 |
| `build/` | 构建入口、依赖检查、下载、打包和离线测试工具 | 运行期驱动实现 |
| `build/tools/` | 经校验下载的工具链、第三方源码和工具 | 需要提交的项目代码 |
| `ipsw/` | 固件来源清单、本地 iOS 固件及提取材料 | 混入平台驱动 |
| `xnu/` | XNU 来源、原始源码、XNU 相关材料 | 私自修改原始上游 checkout |
| `out/<product>/` | 对应产品构建产物和输入材料 | 把生成文件当项目源码提交 |

`application` 下面按实际模块直接组织，例如 `application/ufs`、`application/wifi`、`application/memu`。菜单目录当前就叫 **`memu`**，不要在适配过程中顺手重命名接口和目录。

通用代码的**位置**与其是否被某个产品**选入构建**是两回事。例如 Goodix 协议实现可以在 `application/touch`，由使用该芯片的机型配置选择；其他触摸芯片的设备不应被迫编入它。

## 4. 启动一次适配前，先建立事实表

先核对本地已有材料；真机取证若未获授权，列出缺项并继续不依赖它的离线工作。不要猜地址后直接写寄存器。

至少记录以下信息，并为每个值注明来源及验证程度：

| 类别 | 需要确认的事实 |
| --- | --- |
| 产品身份 | 机型代号、SoC 厂商、SoC 型号、板级版本、内存容量变种 |
| 启动方式 | bootloader 行为、是否支持临时启动、实际使用的启动分区与槽位 |
| 镜像布局 | boot / init_boot / vendor_boot / dtbo 是否存在，各自头版本、DTB 实际位置、压缩方式 |
| 内存 | DRAM 控制器布局、固件保留区、显示缓冲、内核与 ramdisk 放置限制 |
| ARM64 入口 | 当前 EL、MMU/cache 状态、入口寄存器、PSCI conduit、CPU affinity |
| 显示 | 控制器与面板、分辨率、stride、像素格式、双管线/分屏、刷新方式 |
| 基础平台 | GIC、计时器、watchdog、硬件熵、电源与复位控制器 |
| 外设 | 存储控制器、PMIC、触摸、电量计、充电、Wi-Fi 等芯片与总线接线 |
| 原厂参考 | 精确源码分支/提交、设备树、驱动配置、固件版本、必要校准数据来源 |
| 恢复材料 | 本次相关分区的原始备份、大小、哈希、设备/槽位/固件版本对应关系 |

证据标签建议统一为：**源码已确认 / 离线模型通过 / QEMU 通过 / 用户真机确认 / 未知**。

不要将测试模型返回的状态、固定 MAC、模拟 ACK、构造的设备树字段写进真机路径。

## 5. 先理解构建链，而不是新增硬编码分支

当前入口：

```text
项目根目录 build.sh（相对软链接）
  -> build/build.sh
  -> build/build.py
  -> 自动发现 devices/**/device.mk
  -> device.mk 显式 include 对应 platform.mk
  -> 通用 LK 构建 / 选定的 XNU 构建 / 打包目标
```

关键文件：

- [build/build.py](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/build.py)：产品、构建变体、参数及目标转发。
- [build/config.py](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/config.py)：产品发现、别名和配置查询。
- [build/lk.mk](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/lk.mk)：通用 LK 构建规则。
- [build/xnu.mk](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/xnu.mk)：共享 XNU 源码与启动参数。
- [build/xnu-linux.py](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/xnu-linux.py)：Linux 原生 XNU 构建与分层补丁应用。
- [build/dependencies.py](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/dependencies.py)：依赖检测与安装。
- [build/tests.mk](https://github.com/Yukino-XNU/YukinoXNU/blob/main/build/tests.mk)：离线测试规则，含具体平台的回归样例。

首次获取源码并查看入口：

```bash
git clone https://github.com/Yukino-XNU/YukinoXNU.git
cd YukinoXNU
git status --short
./build.sh --list
./build.sh --help
```

以下命令中的 `brand-codename` 是占位产品名：先用 `--list` 选择已有产品，或完成下一节的新产品配置后再使用。

构建脚本自动发现机型。新增机型不应要求修改 `build/lk.mk` 中的产品名单、CPU 名字或设备源文件列表。

### 依赖与宿主环境

建议先按项目现有工具配方使用 Ubuntu 24.04 x86_64。原生 XNU 的 Linux 构建器以 Linux x86_64 为支持范围；其他环境先核对支持情况。

```bash
# 仅检查所有已定义的 Linux 构建/测试依赖，不安装、不构建。
./build.sh brand-codename debug --all-deps --check-deps

# 安装缺失的宿主依赖，不构建。
./build.sh brand-codename debug --all-deps --deps-only
```

自动安装系统包目前使用 Debian/Ubuntu 的 `apt-get`，需要 root 或现有的非交互 sudo 权限；权限不足会报告缺项，不读取密码。不能把它描述成已经支持所有 Linux 发行版。

交叉工具链及其他固定版本工具由现有配方下载、校验到 `build/tools`。不要用随手找到的编译器替换已固定工具链，也不要通过关闭 TLS 或哈希检查“修复”下载。

`debug/release` 当前控制 LK 构建变体；原生 XNU 仍使用已有的 `RELEASE ARM64 VMAPPLE` 配方。不要声称选择 `debug` 就编出了 XNU DEBUG 内核。

## 6. 新增产品：只提供配置骨架，不谎报硬件支持

以下以 `brand-codename`、`vendor_example`、`SOC_EXAMPLE` 为占位值，必须替换为实际名称。

```text
devices/vendor_example/brand-codename/
  device.mk
  memory_map.c
  framebuffer.c
  input.c

platform/vendor_example/SOC_EXAMPLE/
  platform.mk
  early.c
  include/platform/...
```

`device.mk` 骨架：

```make
SOC_VENDOR := vendor_example
SOC := SOC_EXAMPLE
PLATFORM_CONFIG := platform/$(SOC_VENDOR)/$(SOC)/platform.mk
include $(PLATFORM_CONFIG)

# 可选；必须全局唯一，不要重复注册主名称。
DEVICE_ALIASES := codename

APPLICATION_MODULES := runtime fdt memory entropy pstore log cpu font simplefb memu xnu
DEVICE_SOURCES := devices/vendor_example/brand-codename/memory_map.c
DEVICE_SOURCES += devices/vendor_example/brand-codename/framebuffer.c
DEVICE_SOURCES += devices/vendor_example/brand-codename/input.c

# 暂不声明 DEVICE_DIAGNOSTICS、XNU_NATIVE_SUPPORTED 等未实现能力。
```

`platform.mk` 骨架：

```make
PLATFORM_SOURCES := platform/vendor_example/SOC_EXAMPLE/early.c
PLATFORM_INCLUDES := platform/vendor_example/SOC_EXAMPLE/include

# 在验证计时器中断号后，再声明 PLATFORM_VIRTUAL_TIMER_IRQ。
# 在验证格式后，再声明 BOOT_KERNEL_COMPRESSION 等打包策略。
```

这些文件名只是组织骨架。实际实现必须满足当前头文件与链接接口，不能复制空函数、固定“成功”返回值来让构建变绿。

同 SoC 新设备应引用已经存在的 SoC `platform.mk`，不要再复制一份控制器实现。分辨率、引脚、保留内存和外设芯片型号仍按该设备重新确认。

然后检查发现与参数转发：

```bash
./build.sh --list
./build.sh brand-codename debug --dry-run
./build.sh brand-codename debug -j8
```

默认 `all` 只构建 LK ARM64 裸镜像，不包含完整 XNU、iOS 根文件系统，也不是可直接等同于 boot 分区镜像的文件。

## 7. 里程碑 A：设备原有 bootloader 能进入 LK

先阅读 [application/main.c](https://github.com/Yukino-XNU/YukinoXNU/blob/main/application/main.c)、[device.h](https://github.com/Yukino-XNU/YukinoXNU/blob/main/application/include/lk/device.h)、[platform.h](https://github.com/Yukino-XNU/YukinoXNU/blob/main/application/include/lk/platform.h)，再落实新平台需要实现的接口。

建议先后顺序：

1. 验证 ARM64 镜像头、加载范围、入口、重定位与 BSS 清零。
2. 验证入口 EL、异常向量、栈和初始 CPU 状态。
3. 解析有界的 bootloader FDT，确认引导数据范围及 ramdisk 范围。
4. 在机型 `memory_map.c` 中收集内存银行和保留区，使用通用区间算法完成规划。
5. 接入至少一条可证实的日志通道，再逐项扩展能力。

### FDT / DTB 与镜像接受问题

- Android 的 FDT/DTB 和传给 XNU 的 Apple Device Tree 不是同一种数据格式。
- 原厂 bootloader 能接受某个格式，不表示另一个设备也能接受。
- 不要假设 DTB 总在 init_boot、总在 vendor_boot，或者总能附加到内核尾部；应按本机原始镜像解析结果判断。
- `/sys/firmware/fdt` 可作为获得当前展开设备树的来源，但采集需授权。它不是随意嵌入镜像的通用模板。
- 当前 `pack-boot-v2.py` 保留从 vendor_boot 提取的原始 DT 表与相关布局；`--live-fdt` 用于兼容性检查，不会原样嵌入 live FDT。
- 当前 v2 路径是已经在 corot 上使用的实验路径，不是其他设备的默认答案。其他布局需要新增或扩展打包器，并提供离线验证。
- 不伪造签名、不跳过结构检查，不把打包成功或刷写返回成功当成内核执行成功。

`BOOT_PARTITION_SIZE` 必须来自对应设备与分区；不要复制 corot 的 64MiB。保留完整 vendor ramdisk、DT 表、bootconfig 等原厂恢复依据。

## 8. 里程碑 B：早期日志、显示、按键与硬件信息

### 日志和显示

优先复用 `application/log`、`pstore`、`simplefb`、`font` 的实现。机型仅提供已验证的显示资源与策略，SoC 提供控制器操作。

重点确认：

- framebuffer 物理地址、内存跨度、width/height/stride、像素格式与旋转方向。
- 是否为双管线或左右分屏；“只显示一半”不能只靠改逻辑分辨率掩盖。
- 面板是否由 bootloader 初始化，是否为需要显式提交的命令模式。
- 一次写内存与一次真正呈现到屏幕的区别；不要假设写 framebuffer 后硬件自动刷新。
- MMIO、缓存属性、cache clean/invalidate 与显示 DMA 所有权。
- 换行刷新、滚动、脏区域与帧提交，避免逐字提交或每行全屏复制。

pstore/ramoops 必须核对真实保留区、头格式与内核使用方式。不能向推测的地址直接写日志，也不能把乱码一概归因于字体。

应在启动中输出 `YukinoXNU Booted` 和平台标识。平台厂商来自设备配置的 `SOC_VENDOR`，型号来自 `SOC`，不要在通用代码写死 MT6985。

### CPU 与 RAM

阅读 [hardware.h](https://github.com/Yukino-XNU/YukinoXNU/blob/main/application/include/lk/hardware.h) 和 [smp.h](https://github.com/Yukino-XNU/YukinoXNU/blob/main/application/include/lk/smp.h)。

- CPU 核心数和物理 RAM 的硬件探测应读取已确认的硬件接口；FDT 声明值可以单独记录，但不能冒充硬件读取结果。
- 通用探测/解码算法留在 `application`，平台只选择后端并提供已确认的资源布局。
- 未知控制器应报告未知，不要用破坏性内存探测或固定 12/16GB 数值凑出结果。
- 硬件总 RAM、固件保留 RAM、内核映射跨度、XNU 实际可分配 RAM 是不同的数字。
- 同机型容量变种应根据真实硬件与保留区处理；不能对 12GB 版本暴露 16GB。
- bootloader 选择的入口 CPU 与本项目后续主执行 CPU 不必相同，但迁移必须有经过验证的栈、mailbox、同步和电源状态。

### 按键与菜单

通用去抖与菜单行为放在公共模块；GPIO、PMIC、矩阵键盘和电平极性由平台/机型提供。

目标行为是**引导准备完成后显示菜单，确认后直接移交 XNU**。内存分配、Mach-O 解析、ADT 生成、CPU 所有权整理等工作应在菜单前完成，而不是用户按电源键后才长时间探测。

不要为了让菜单显示 ready 而删除准备条件。输入正常后减少每次按键的调试刷屏。

## 9. 里程碑 C：计时器、GIC、PSCI、熵与内存交接

按实际平台验证：

1. 通用计数器频率来自硬件；区分计时器 tick 与 CPU 主频。
2. GIC 分发器、每核 redistributor、Group1 路由和实际 timer PPI。
3. PSCI 的 SMC/HVC conduit、CPU affinity、CPU_ON/CPU_OFF 与状态回读。
4. 二级核入口、异常记录、栈隔离、mailbox 可见性与内存屏障。
5. 安全固件服务或硬件熵源的返回契约与失败处理。
6. watchdog 的具体行为及显式诊断策略。

不能照抄 MT6985 的寄存器地址、INTID、GPIO 或 secure monitor 调用号。

**LK 唤醒了八核，不代表 XNU 已调度八核。** 引导层握手、移交前的二级核收拢，以及 XNU 自己的 AP 启动、IPI、计时器、调度都需要分别验证。不能让 LK worker 与 XNU 同时拥有同一组硬件和内存。

## 10. 里程碑 D：启用本产品的原生 XNU 构建

当前源码基线为 `xnu-8796.141.3`，来源由 [xnu/source.json](https://github.com/Yukino-XNU/YukinoXNU/blob/main/xnu/source.json) 固定。

保持 `xnu/upstream` 原样。需要改内核时写补丁；构建器在独立生成源码树中应用补丁，不在原始 checkout 上直接开发。

补丁应用次序为：

```text
platform/common/xnu/8796/*.patch
  -> platform/<soc-vendor>/<SOC>/xnu/8796/*.patch
  -> devices/.../<product>/xnu/8796/*.patch
```

补丁按各目录内文件名排序。**不要为某类修复随意另建脱离分层规则的补丁目录**，页表等改动也按通用 / SoC / 机型职责归类。

### 页大小不要凭 Android 配置下结论

不要以“安卓使用 4KB 页”为依据，直接认定处理器只支持 4KB，或认为把所有 16384 改成 4096 就能兼容 iOS。

应核对处理器实际 granule 能力、当前 XNU 编译配置、TCR/页表、boot_args、Mach-O 段对齐、用户态映射和共享缓存需求。当前加载接口 `LK_XNU_PAGE_SIZE` 与源码来源描述仍为 16KiB；其他 4KiB 兼容处理需要逐项审查，不能与内核页表粒度混为一谈。

### 声明原生适配输入

只有完成相应接口和启动能力后，才启用：

```make
# device.mk 中：示意，不是已有新平台实现。
XNU_NATIVE_SUPPORTED := 1
XNU_CPU_COUNT := 8
XNU_DEVICE_SOURCES := devices/vendor_example/brand-codename/xnu_touch.c

# platform.mk 中：示意。
XNU_PLATFORM_SOURCES := platform/vendor_example/SOC_EXAMPLE/ufs.c
XNU_SOURCE_MAP += platform/vendor_example/SOC_EXAMPLE/ufs.c=libkern/yukino/platform_ufs.c
```

`XNU_CPU_COUNT` 必须与已实现、已验证的产品启动策略匹配，上面的 8 仅是示例。设备适配文件也必须是实际需要的集合，不能用一个触摸文件代替整个 XNU 平台。

源码清单由以下三部分合成：

- `XNU_COMMON_SOURCES`：共享代码，维护在 `build/xnu.mk`。
- `XNU_PLATFORM_SOURCES`：本 SoC 控制器与平台适配。
- `XNU_DEVICE_SOURCES`：本机型适配与选择的外设模块。

使用 `XNU_SOURCE_MAP` 声明必要的暂存目标名；不能产生目标名冲突或向生成树外写文件。不要在 `build/xnu-linux.py` 再添加 `if product == ...` 的源码分支。

当前 QEMU 产品可构建 LK，但没有单独启用一套完整原生 XNU 机型配置。不能在原生构建失败后悄悄回退到另一款手机；QEMU 内核验证应明确指定被验证的内核及其产品配置。

### 构建并检查移交

```bash
./build.sh brand-codename debug --target xnu-linux -j8
```

默认原生输出为：

```text
out/brand-codename/xnu/linux/kernel
out/brand-codename/xnu/linux/build.json
out/brand-codename/xnu/linux/source/
out/brand-codename/xnu/linux/logs/
```

产品、补丁和源码清单进入构建指纹。配置变化时，旧生成源码会保留到该输出树的 `history` 中。不要手动拼接旧对象文件、删除失败记录或把不同产品的 kernel 与 receipt 混用。

LK→XNU 必须检查至少以下契约：Mach-O 支持范围、物理/虚拟加载位置、boot_args 版本与结构、Apple ADT、可用内存和保留区、显示参数、硬件熵、CPU 所有权、异常级别以及 cache/MMU 状态。

先定位 XNU 最早进入的阶段，再推进 VM、平台专家、计时器/IRQ、调度与 BSD 初始化。不要用“进入 XNU”一行日志当作内核已启动。

## 11. 里程碑 E：存储和最小 PID 1

先让自编译的最小 PID 1 证明内核、根文件系统和基础系统调用可用，再接苹果 launchd 与复杂用户态。

存储适配顺序：

1. 从对应原厂开源驱动核对 controller、PHY、时钟、复位、电源域和 IOMMU/DMA。
2. 实现正确的初始化与有限恢复顺序，核对链路状态。
3. 只读识别设备、LUN、容量与逻辑块大小。
4. 校验 GPT 头、表 CRC 和分区边界，再按明确的分区名选择根。
5. 读取文件系统标识与必要数据；不在这一步默认开放写入。
6. 经用户明确授权后，仅为指定分区建立写窗口，验证写入、错误处理、flush/fullsync 和日志一致性。

可复用接口包括 `application/block`、`application/ufs`、[xnu_storage.h](https://github.com/Yukino-XNU/YukinoXNU/blob/main/application/include/lk/xnu_storage.h)。原生存储当前使用统一锁与 DMA 所有者；新增配置分区读取不能绕过它再并发控制同一控制器。

Linux 驱动可以作为协议与初始化依据，但不能把依赖 Linux 的 IRQ、DMA、锁、workqueue、runtime PM 和总线框架原封不动链接到 XNU。迁移时逐项列出这些依赖，以及 XNU 对应实现和生命周期。

第一次存储测试不要同时更换内核、重建根镜像、改变页大小和修改多个电源域。一次测试要能解释每个变化。

测速时区分服务时间采样、缓存命中与真正端到端吞吐量；给出块大小、队列深度、读写类型、DMA/拷贝、flush 和缓存条件，不能只用启动日志中的 KiB/s 宣称峰值性能。

## 12. 里程碑 F：iOS 用户态、显示与输入

苹果开源 XNU 内核不等于完整 iOS 系统。还需要匹配的用户态、动态链接器、共享缓存、根文件系统及相应服务。

按以下阶段推进并各自保留证据：

```text
原生内核 → 最小 PID 1 → dyld / 共享缓存
  → 苹果 launchd → 启动任务与关键服务
  → 显示合成 / 输入 → Hello / 桌面
```

固件来源和版本要固定，不能混用其他构建代际的 dyld、共享缓存、launchd 与内核结构。

注意：

- LK 的早期 framebuffer 日志与 XNU 原生 VC 控制台是不同阶段；移交后应分别验证 XNU 的日志与屏幕刷新。
- framebuffer 能显示文字，不等于 IOSurface、合成器、锁屏和应用切换路径都正确。
- 花屏、白条、回桌面转圈，要结合 surface 生命周期、映射边界、stride、同步及用户态崩溃定位，不能一概归咎于 UFS。
- 触摸芯片能读取 PID，不等于收到触点；收到触点，不等于正确生成 iOS HID 事件。
- 触摸坐标要按实际协议与范围转换；不要只看原始数值大于屏幕像素就断定尺寸错误。
- 插入 USB 有反应，不等于正在充电；输入电流限制、充电状态、电池净电流与 iOS 上报需要分别验证。
- 测试 keystore、watchdog、熵或安全策略替身只说明开发路径的能力，不能宣称实现了完整苹果硬件安全服务。

不要通过伪造 ready、伪造成功、无限重启服务或全局关闭校验来隐藏缺失功能。

## 13. 单独说明：Wi-Fi 的验收不能只看固件启动

完整的无线链路至少包含：

1. 总线、电源、时钟、复位与固件所有权。
2. 正确的固件、补丁、下载队列与运行期命令。
3. 本设备 MAC、校准、监管域、国家/信道及功率设置。
4. 扫描、认证、关联、密钥与断开处理。
5. 数据 TX/RX、DMA/cache、完成与恢复。
6. XNU 网络接口及 iOS Wi-Fi 用户态所需 ABI、事件与生命周期。

不要把参考机型的无线进度当作新设备的能力。固件成功回复、厂商设备被识别、运行期能力查询通过，都不足以证明已经完成扫描、连接和网络收发。

MAC、NVRAM 和射频校准必须来自目标设备或有明确适用依据的来源。由机型配置声明分区与文件位置；不要照抄另一款手机的文件路径或使用默认模板、随机 MAC 填补校准缺失。分片 TX DMA 完成也不等于固件接受、校准成功或网络就绪。

移植无线芯片时重新核对总线、协议、固件、DMA 环号和事件布局；不要猜测或写入 eFuse/OTP。

## 14. 离线验证、打包与真机测试交接

### 先做有意义的离线验证

```bash
# 新产品发现、构建脚本、参数传递和依赖逻辑回归。
python3 build/tests/test_build.py

# 完整现有离线回归；脚本会先准备所需工具。
./build.sh qemu-virt debug --target test -j8
```

新寄存器协议、DMA 所有权、文件解析等应补对应测试；特别检查截断、溢出、错误回复、超时、取消、队列回绕与清理。不要用只重复实现的测试代替独立协议字节样例。

QEMU 可验证适用的通用启动、内存、调度、文件系统和接口生命周期；它没有自动模拟手机的面板、PMIC、UFS PHY、触摸或无线芯片。不得用 QEMU 成功代替手机驱动验收。

### 原生内核、payload、boot 镜像分步构建

以下全部使用占位产品 `brand-codename`，需要替换为已经完成相应适配的产品。

```bash
# 1. 原生内核。
./build.sh brand-codename debug --target xnu-linux -j8

# 2. 为产品配置中明确指定的根分区生成 payload。
# 此命令不格式化或刷写设备分区。
./build.sh brand-codename debug --target xnu-ufs-payload
```

只有在确认目标产品支持 `boot-v2`、`ramoops-display` 和 XNU bootstrap 后，才使用下面的打包示例。其他启动布局应选择对应打包器，不能机械照用。

```bash
# 相对仓库根目录组织输入；文件来自目标设备的正确固件与槽位。
# inputs 目录不会由这段命令自动采集或填充，需要适配者预先准备。
PRODUCT=brand-codename
INPUTS="out/$PRODUCT/inputs"

./build.sh "$PRODUCT" debug --target boot-v2 -j8 \
  --diagnostic ramoops-display --xnu-bootstrap \
  --xnu-bundle "out/$PRODUCT/xnu-ufs-root.bin" \
  --boot-header "$INPUTS/boot.header" \
  --vendor-boot "$INPUTS/vendor_boot.img" \
  --fdt "$INPUTS/live.dtb"
```

按功能需要通过 `--set NAME=VALUE` 添加配置，例如 `--set XNU_STORAGE_STATS=1`。只有已经适配并准备好兼容固件 bundle 的产品才添加 `--wifi-bundle`，不要复用其他设备的固件或校准文件。

`--target` 可重复，但多个目标仍按 make 的依赖/并行语义处理，**不是按命令行排列自动串行执行**。内核→payload→镜像这类依赖链按以上步骤运行，避免读取上一次的 kernel。

默认输出按产品、工具链、诊断和变体隔离，完整镜像路径还包含 bundle 后缀。以打包器实际输出与 JSON receipt 为准，不要在文档或脚本中猜一个路径给用户。

### 交付用户前必须核对

- `build.json` 成功，构建指纹与当前源码一致；不能使用失败构建遗留的旧 kernel。
- payload 中内核哈希、启动参数、产品与根分区正确。
- 解压 boot 中 kernel 后与预期 LK Image 一致，嵌入的 kernel/payload/firmware 来自同一组输入。
- 镜像头、DTB、加载地址、大小、分区容量和压缩方式检查通过。
- 候选镜像放在不会被下一次构建覆盖的位置；例如 `out/<product>/candidates/<commit>/<feature>/`。候选目录由适配者在自己的工作区创建。
- 同目录保存哈希、构建/打包记录、相关测试证据；保留上一份可用候选。
- 给用户明确的镜像路径、目标分区、保持的槽位、这版改动和预期日志；不要附带未经授权的刷写、切槽或恢复操作。

如果需要同时更换内核与根镜像，必须明确两者版本对应关系，不能让用户只更新一半后再猜测故障原因。

## 15. 失败排查：从最后一个有证据的阶段开始

| 现象 | 优先检查 |
| --- | --- |
| bootloader 拒绝镜像 | 原厂布局、镜像头、压缩、DTB 表、容量及校验；不是先改 XNU |
| 卡厂商 Logo，无本项目日志 | 是否真正进入 LK、入口异常、日志通道、watchdog |
| pstore 乱码 | 实际保留区、头/记录格式、边界、cache、旧内容；不是直接换字体 |
| 半屏、白条、花屏 | stride/格式、双管线、buffer 范围、呈现提交及同步 |
| 进入 XNU 后无日志 | EL/MMU/cache、boot_args/ADT、早期映射、异常与 VC 交接 |
| SMP 超时或随机锁问题 | CPU ownership、栈、mailbox、屏障、每核 GIC/timer/IPI、内存属性 |
| UFS OCS/SCSI 错误 | 链路与设备初始化、UPIU/PRDT、端序、sense、DMA/缓存、完成状态 |
| 找不到根文件系统 | LUN、块大小、GPT CRC/分区名、文件系统与根参数 |
| launchd 启动失败 | Mach-O/dyld/shared cache、页映射、文件完整性、权限/策略及启动任务 |
| SpringBoard 转圈 | 用户态崩溃记录、PC/LR/slide、异常原因、图形与 surface 生命周期 |
| Wi-Fi 固件成功但不可联网 | 校准/监管域、站点状态、数据队列、网络接口、iOS ABI/通知 |

对崩溃记录保留完整原文、版本、地址与符号化输入。不要先修改日志内容让报错消失，也不要把每种故障都解释成“CPU 太慢”或“存储太慢”。

## 16. Agent 每轮应该留下什么

每轮交接至少包含：

1. 本轮目标、所用源码提交及未提交变更。
2. 已确认事实和未知项，区分静态分析、模型、QEMU 与真机证据。
3. 实际修改文件、为什么这样改、分层放置是否合理。
4. 执行过的构建/测试及结果；失败日志与未解决原因。
5. 内核/镜像路径、哈希、配套根镜像及参数。
6. 本轮是否操作过真机、具体授权范围；没有操作也明确记录。
7. 下一步最小、可判定的验证与成功标志。

不能以预算、时间、编译通过或用户需要继续测试为由，将“未完成”写成“已修好”。也不要为了显得推进迅速而虚构已经移植的驱动、接口或系统服务。

## 17. 最小完成标准

一个新设备达到“可继续适配”的最低交付，应至少具备：

- 自动发现的产品配置，明确引用 SoC，输出与其他产品隔离。
- 没有跨机型复制的固定内存、分区或引脚值。
- 离线构建与校验通过，日志/异常路径可解释。
- 已证实的 LK 入口与至少一条日志路径，或明确注明尚待用户真机测试。
- 对每个标记为 supported/ready 的能力，都有对应实现与证据。
- 适配记录、不可变候选与恢复依据齐全；文档能够独立使用，使用仓库相对路径，并完整说明所需输入与验证结果；源码提交规范、无凭据及固件混入。

达到“能运行 iOS”还需要完成对应内核、用户态、存储、图形、输入等整条链路。达到“驱动可用”则必须验收该驱动的实际数据路径、错误恢复和生命周期，不能只看探测成功。
