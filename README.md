**简体中文** | [English](README_en.md)

# LinkScope：把 MCU 变量画成实时曲线

用 WCH（沁恒）CH347 等调试器读取正在运行的 MCU 变量，观察滤波前后的 ADC 值、控制量或状态变化。调试器模式不需要加入串口打印，也不占用目标板 UART。对可写变量，可在线调整参数并观察响应。

**[下载 Windows 版](https://github.com/OpenChipLab/LinkScope/releases/tag/v1.1.0)** · **[CH347 快速入门](#ch347-快速入门)** · [STM32 + ST-Link 示例](#stm32--st-link-快速入门) · **[反馈问题](https://github.com/OpenChipLab/LinkScope/issues)**

![LinkScope 波形窗口，多条变量曲线](linkscope-plot-preview.png)

[查看完整操作动图](imgs/oper-sample.gif) · 截图取自原有的界面演示，不作为 CH347 或 STM32 实测结果。

## CH347 快速入门

使用 [WCH（沁恒）CH347](https://www.wch.cn/products/CH347.html) 连接目标 MCU，就能在 LinkScope 里查看变量曲线和在线调参，无需为看波形加入串口打印。

1. **接线。** 确认 CH347 模块处于 JTAG 模式，按模块和目标板的引脚说明连接 TCK、TMS、TDI、TDO 和 GND，确认电平匹配并给目标板供电。
2. **选择配置。** 解压 Windows 发布包并运行 `LinkScope.exe`，切到调试器模式，探头选 `ch347.cfg`，目标配置按实际 MCU 选择。随包的 `ch347.cfg` 默认使用 **JTAG**，不能直接用于 SWD 接线。
3. **看波形、调参数。** 加载与板上固件完全一致的 ELF 或 AXF，连接后先绘制一个在变化的全局变量。试在线改值时，先在测试板上验证读回值和波形响应。固件须提前烧录，LinkScope 不负责烧录。

## STM32 + ST-Link 快速入门

手头已有 STM32 和 ST-Link，也可以用下面的示例体验同样的变量绘图流程。

1. **接线并准备固件。** 用 ST-Link 按板卡说明连接 SWDIO、SWCLK 和 GND，并给目标板供电。用惯用的烧录工具写入固件，保留与板上固件完全对应的 ELF 或 AXF。LinkScope 本身不负责烧录。
2. **连接目标。** 解压 Windows 发布包并运行 `LinkScope.exe`。选择调试器模式和实际探头；STM32F1 先选 `stlink.cfg` 与 `stm32f1x.cfg`。加载符号文件，连接目标。
3. **看见第一条曲线。** 先选一个确实在变化的全局标量，例如 ADC 原始值，确认读数变化再加入其他变量。要试在线调参，请先用测试板、确认参数范围，改值后检查读回值及实际响应。

v1.1.0 Windows 包已核对包含 ST-Link 与 STM32F1 的 OpenOCD 配置；这不代表所有板卡、探头固件或驱动组合均已实测。

## 能做什么

- **实时观察：** 同时绘制数值变量，放大局部并比较变化趋势。
- **在线调参：** 在测试环境中调整目标程序实际使用的可写变量，例如滤波系数。
- **导出与记录：** 将采样结果导出为 CSV；使用日志或串口模式需配合相应的目标端代码。

## OpenChipLab 版本与使用边界

此版本基于 [Skythinker616 的 LinkScope](https://github.com/Skythinker616/LinkScope)，重写波形窗口并调整界面操作。滚轮缩放、左键拖动和悬停读值；关闭实时跟随后可适配全图。需要精确采样值时以 CSV 为准。

这是软件变量的轮询采样，不是示波器或逻辑分析仪。原项目报告在单变量、关闭日志等条件下，调试器模式约 100 Hz、串口模式约 80 Hz；实际刷新率随目标、探头、变量数和日志负载变化。不同探头和目标组合请以实际验证为准。

## 更多工具

- [CH347 JTAG Scanner](https://github.com/OpenChipLab/CH347_JTAG_Scanner)：识别 JTAG 链和器件 IDCODE。
- [CH32H417-sigrok-cli](https://github.com/OpenChipLab/CH32H417-sigrok-cli)：采集数字信号并解码总线协议。
- [浏览 OpenChipLab 工具箱](https://github.com/OpenChipLab) · [LinkScope 使用笔记](https://blog.csdn.net/qq_43010294/article/details/163637840)

## 致谢与许可证

感谢 [原始 LinkScope 项目](https://github.com/Skythinker616/LinkScope)及其贡献者。见 [GPL-3.0 许可证](LICENSE)。

## 详细操作与开发说明

## 主要菜单项说明

* `刷新连接配置`：若自行编写了配置文件，可以通过该菜单项将配置文件加载到下拉选框中，可参考[进阶使用说明](#进阶使用说明)

* `保存配置`：软件中所配置的连接模式、调试器型号、芯片型号、符号文件路径和各变量的配置都可以通过该菜单项保存到一个配置文件中

* `导入配置`：将上述保存的配置文件重新载入软件中

* `导出数据`：将获取到的各变量采样数据导出到CSV表格文件

* `高级设置`：打开高级设置窗口，可以设置串口参数配置、采样频率、GDB端口等

---

## 进阶使用说明

* 在变量名处可以填写任意GDB支持的C语言表达式

	假设目标程序的`main.c`中含有如下全局变量

	```c
	static int g_int = 0; //静态全局变量
	int g_arr[10] = {0}; //全局数组
	struct Pack {
		int var1,var2;
	} g_pack = {0}; //全局结构体变量
	```

	则可以通过变量名实现下列查看

	```c
	g_int //查看变量g_int的值
	&g_int //查看g_int的地址
	g_pack.var1 //查看g_pack中var1成员变量的值
	g_pack.var1+g_pack.var2 //对两个变量求和
	p_arr[0] 或 *g_arr //查看g_arr数组的第一个元素
	g_pack //查看整个结构体(不能绘图)
	g_arr[2]@3 //查看g_arr[2]至g_arr[4](不能绘图)
	'main.c'::g_int //指定查看main.c文件中的g_int
	*(int*)0x20005c5c //查看0x20005c5c地址上的一个int数据(此方式无需设置符号文件也能用)
	```

* 可以通过修改OpenOCD配置文件自定义调试器模式下的连接

	* 配置文件位于`openocd/share/openocd/scripts`下的`target`和`interface`文件夹中，可以在其中进行修改或添加

	* 配置语法可以参考[OpenOCD官方文档](https://openocd.org/doc/html/Config-File-Guidelines.html)

	* 若新增了配置文件，可以通过`刷新连接配置`菜单项将其载入到软件下拉选框中

---

## 使用注意事项

* 若不指定符号文件，无法使用变量名，只能通过绝对地址进行查看

* 修改符号文件路径后需要重新连接

* 本程序不带下载功能，连接目标前请确认已为目标芯片下载过指定程序；若更换为不同类型的调试器，即使芯片程序没有变动，也建议使用更换后的调试器再次下载程序

* 串口和日志下位机程序应使用与上位机同时发行的版本，更新上位机软件后应同时更新下位机程序

---

## 已知问题

* 若程序在调试器连接模式下发生错误闪退，可能在下次运行时无法成功连接目标，可以尝试手动查找`openocd.exe`进程并强制结束

* 串口模式下从地址0读取单个字节结果恒为0

---

## 其他说明

**关于采样速度**

* 采样速度与CPU占用率、添加的变量数量、日志输出频率等因素相关，程序会以尽可能高的速度进行采样

* 简介中介绍的采样速度是在`i5-8265U`CPU接近空载时，添加单个变量并关闭日志的情况下测试得到的

* 调试器模式下获取单条日志用时约50ms，串口模式约90ms，获取过程中无法进行采样，若日志数量较多则会对采样速度造成较大影响

**关于实际支持的设备**

* 虽然理论上支持内置OpenOCD所支持的所有设备，但受各种因素影响，实际使用时仍可能在部分设备上无法工作

* 原项目文档记录的设备（不作为本发布包重新实测结果）：

	* 调试器：STLINK-V2、CMSIS-DAP

	* 目标芯片：STM32F103RCT6、STM32F103C8T6、STM32F407ZGT6、STM32F407IGH6、ESP32C3(内置JTAG+[专用OpenOCD](https://github.com/espressif/openocd-esp32))

---

## 开发说明

> 注：若您希望参与贡献，可以阅读本段说明，若仅需使用软件则无需阅读

**开发环境**

* IDE：Qt Creator

* 当前 Windows 构建流程以 [build.bat](build.bat) 为准

**运行过程简介**

* 调试器模式下，连接目标时，程序会在后台启动OpenOCD进程进行连接，并命令GDB进程连接到OpenOCD；串口模式下，OpenOCD被替换为一个Tcp服务器用于解析GDB的RSP指令并收发串口数据

	![程序结构框图](imgs/process-block-diagram.png)

* 运行过程中主进程会通过标准输入输出与GDB进程进行交互，在用户添加变量时使用`display expr`指令将变量添加到GDB的查看表中，同时定时10ms发送`display`指令并进行正则解析，更新用户界面

* 程序开有一个微秒级定时器，每收到一个变量采样数据时，会从该定时器获取当前的时间戳并与数据一起记录下来，同时绘图窗口会不断对历史数据进行更新绘图

* GDB不支持符号文件路径中含有非ASCII字符，因此在连接GDB前会将指定符号文件复制到GDB目录下并用相对路径读取，断开连接时删除临时文件

* 变量选择窗口另开有一个GDB进程用于解析符号文件，内部使用树形结构存储各级变量信息，在用户每展开一级树形图时使用`info variables`、`whatis`、`ptype`指令从GDB获取下一级变量类型信息并用正则表达式解析

* 日志下位机程序会创建一个缓冲区队列，下位机会将日志输出到缓冲区中，程序会定时使用GDB的print指令将日志出队并解析显示出来

**仓库文件说明**

* `mainwindow.cpp/h`：主窗口

* `graphwindow.cpp/h`：绘图窗口

* `listwindow.cpp/h`：变量选择窗口

* `logwindow.cpp/h`：日志窗口

* `aboutwindow.cpp/h`：关于窗口

* `helpwindow.cpp/h`：帮助窗口

* `openocd.cpp/h`：openocd进程控制

* `serialocd.cpp/h`：串口服务器相关逻辑，负责接收GDB的TCP连接并通过串口与下位机连接

* `gdbprocess.cpp/h`：gdb进程控制和输出解析

* `vartype.h`：变量相关数据类型定义

* `qss`：QSS样式文件

* `gdb`/`openocd`：gdb和openocd的执行和配置文件，不参与编译，需在编译后手动置于可执行文件同一目录下

* `lower/log`/`lower/serial`：下位机代码

**TODO**

* 提升采样频率

* 增加对本地程序的支持
