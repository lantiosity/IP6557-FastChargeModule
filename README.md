# IP6557-FastChargeModule

基于 STM32F103C6T6A 的 IP6557 桌充监测固件。INA226 测量输出支路，1.06 英寸 ST7735 彩屏显示电压、电流、功率、累计能量和充电时长。PA6 采集 NTC，PB8/PB9 控制风扇。

**适配范围**　这块板的 IP6557 没有连接 I²C。固件仅通过 PB6/PB7 读取 INA226（七位地址 `0x40`，分流电阻 5 mΩ），不配置快充协议或开关输出。移植前请核对[板级接线](docs/design/板级接线.md)和[默认参数](Core/Inc/board.h)。

**默认版**使用 8 MHz 外部晶振、72 MHz 主频、36 MHz SPI 和 180° 横屏。160×96 可见区等分为四行，数字区实测约 60 FPS。第四行 E/T 每 4 秒轮换。关断超过 12 秒后，下一次恢复输出时同步清零。主控复位或掉电会丢失 RAM 中的累计值。

![模拟时长页面](docs/firmware/images/preview_duration.png)

[mWh 页面](docs/firmware/images/preview.png) · [Wh 页面](docs/firmware/images/preview_wh.png) · [参数及调试变量](docs/firmware/运行说明.md)

## 获取工程

```powershell
git clone https://github.com/lantiosity/IP6557-FastChargeModule.git
Set-Location IP6557-FastChargeModule
```

仓库名为 `IP6557-FastChargeModule`。Keil 工程和构建产物保留工程基名 `01_IP6557-FastChargeModule_261222`。仓库提供源码、工程配置和测试，HEX 与 BIN 由本地构建生成。

## 构建与验证

**Keil**　安装下表中的编译器和器件包，打开 [µVision 工程](MDK-ARM/01_IP6557-FastChargeModule_261222.uvprojx)，按 F7 生成 HEX。

**LLVM**　在 Windows 工程根目录运行以下 PowerShell 命令。脚本只在本地编译和测试，不会连接设备。仓库已包含 `Core/Inc/digits.h`，正常构建无需重新生成字模。

```powershell
./tmp/tools/build.ps1 -Test
py -3.14 tmp/tools/verify_project.py
```

第一条命令执行主机测试，再构建默认、18 MHz 和对调 DC/RST 三个版本。第二条命令核对 Keil 引用、文档链接、HEX/BIN 内容和向量表。只构建固件时执行 `./tmp/tools/build.ps1`。首次使用时请确保所需命令在 PATH 中。

| 用途 | 已验证工具与入口 |
| --- | --- |
| 命令行构建 | PowerShell 7.7.0，LLVM 23.1.0 的 clang、ld.lld、llvm-size、llvm-objcopy，链接脚本 [LLVM/stm32.ld](LLVM/stm32.ld) |
| 主机测试 | GCC 15.2.0（MSYS2 UCRT64），测试程序与模拟屏幕 PPM 输出在 `tmp/build/` |
| 工程校验和字模 | Python 3.14 标准库。编辑字模后执行 `py -3.14 tmp/tools/generate_digits.py`，再重新构建 |
| Keil µVision | Arm Compiler 6.23，Keil.STM32F1xx_DFP 2.4.1。打开 [主工程](MDK-ARM/01_IP6557-FastChargeModule_261222.uvprojx)，按 F7 构建默认版 |

## 固件选择

实板验证采用 LLVM 默认版。烧录 BIN 时起始地址为 `0x08000000`，HEX 已含地址。烧录前核对硬件，完成后读回并与所选镜像比较。重建前请另存需要保留的本地构建产物。

| 产物 | 位置及用途 |
| --- | --- |
| LLVM 默认版 | `tmp/firmware/01_IP6557-FastChargeModule_261222.hex` 及同名 `.bin` |
| Keil 默认版 | `MDK-ARM/Objects/01_IP6557-FastChargeModule_261222.hex`，单独构建，不与 LLVM 镜像混用校验值 |
| LLVM 变体 | 同目录同基名加 `_18mhz` 为降频版，`_swap` 仅用于 PA1/PA2 接线相反的板 |
| 标尺测试 | `./tmp/tools/build.ps1 -Ruler` 单独生成 `_ruler` 版。开机显示标尺 180 秒，其间保留温控、暂停计量，然后切回监测界面 |

**实板限制**　36 MHz 属于超频配置，屏幕异常可换用 18 MHz 版。风扇插座空载全开实测约 4.89 V，原风扇标称 24 V，带载启动和散热能力尚未确认。

## 目录与记录

| 路径 | 内容 |
| --- | --- |
| [Core/Inc](Core/Inc)、[Core/Src](Core/Src) | [板级参数](Core/Inc/board.h)、应用调度与显示、计量和温控逻辑、硬件访问与启动向量 |
| [MDK-ARM](MDK-ARM)、[LLVM](LLVM) | 两套构建配置。工程使用寄存器驱动，无 CubeMX 生成步骤 |
| [tmp/tools](tmp/tools)、[tmp/tests](tmp/tests) | 构建、生成与验证脚本，主机替身、滤波响应测试和标尺代码 |
| [docs/design](docs/design)、[docs/firmware](docs/firmware)、[docs/reviews](docs/reviews) | 硬件接线、运行说明、台架记录和整理验证结果 |

[历次实板检查](docs/firmware/bench_monitor_20261222/实板检查.md) · [本次整理及校验结果](docs/reviews/工程整理.md)

仓库保留验证摘要和[历史镜像 SHA-256 清单](docs/firmware/bench_monitor_20261222/archive.sha256)。文档中提到的原始采集、板照、参考手册、旧镜像及实板回读文件仅保存在开发机上，构建和主机测试均不依赖这些文件。复算 NTC 拟合结果需要原始 PA6 采集数据。出厂固件没有备份。
