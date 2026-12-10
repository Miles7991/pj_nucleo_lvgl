# pj_nucleo_lvgl 项目变更与迭代日志

> 本文件用于持续记录 `pj_nucleo_lvgl`（STM32F411RE Nucleo + ST7789 240×320 + CST816D 触摸屏 + SPI SD 卡 + FreeRTOS + LVGL v9.5）的每次代码审查、架构重构、Bug 修复与功能迭代。后续每次改动均在此文档顶部追加新的版本条目。

## 快速切换说明（宏开关）

应用入口模式由 [`App/app_config.h`](../App/app_config.h) 中的宏统一控制：

```c
#define APP_MODE_DEMO           0   /* 原版 LVGL + SD 卡 Demo（已修复所有已知问题） */
#define APP_MODE_MINI_HUB       1   /* 迷你游戏与工具盒子（默认） */

#define APP_ACTIVE_MODE         APP_MODE_MINI_HUB
#define APP_BOOT_COLOR_TEST     0   /* 置 1 可恢复开机红/绿/白清屏自检 */
```

- 切回原版 Demo：将 `APP_ACTIVE_MODE` 改为 `APP_MODE_DEMO` 后重新编译即可。
- 硬件按键 `B1`（PC13）：单击循环调节屏幕背光（`20% -> 40% -> 60% -> 80% -> 100% -> 20%`，不会归零黑屏），并实时同步 UI 滑动条。

---

## [v2.0.0] - 2026-12-10 硬核炫技组合：3D 光线投射迷宫 / 太空弹幕战机 / 3D 引擎与粒子沙盒

### 新增 / 重构
- **双通道异步 DMA 与共享条带渲染引擎（`DEV_Config.c/.h`, `st7789.c/.h`, `App/app_gfx.c/.h`）**：
  - 新增独立的 `DMA_OWNER_USER` 信号量通道与 `st7789_flush_user_async()`，与 LVGL 刷屏通道共享 SPI2 总线锁但完全解耦完成信号。
  - 新增共享轻量级条带渲染器 `app_gfx`，打开 3D/街机子应用时通过 `lv_malloc` 临时申请两块 `224×16` RGB565 条带缓冲（共 ~14 KB），实现 Cortex-M4F FPU 渲染与 21 MHz SPI2 DMA 传输并行流水线，退出应用立即释放，零常驻大显存开销。
- **第一人称 3D 光线投射迷宫（`App/app_game_maze3d.c/.h`）**：
  - 替换原 2048，采用 Wolfenstein 风格 112 射线 FPU DDA 光线投射引擎（`224×176` 视口），支持天空/地面渐变、3 种科技墙面材质、N/S 与 E/W 方向明暗、距离雾效、建筑拼缝线与动态脉冲绿色出口传送门。
  - 内置右上角实时雷达小地图（可开关）、迭代式 DFS 随机迷宫生成器、视口拖拽转视角 + 底部按住连续移动操纵台，最高通关层数自动存入 SD 卡 `SCORES.TXT`（`MAZE3D=`）。
- **霓虹太空弹幕战机（`App/app_game_shooter.c/.h`）**：
  - 替换原打砖块，支持 3 层视差星空卷轴、手指拖动跟手驾驶（自动向上偏移防遮挡战机）与自动连发、三阶武器升级（单发/双发/三向散弹）+ 护盾掉落、侦察机/火力机编队 + 带血条的波次 Boss 弹幕、粒子爆炸特效及 SD 最高分存档（`SHOOTER=`）。
- **交互式 3D 几何引擎 + 重力粒子沙盒（`App/app_3d_sandbox.c/.h`）**：
  - 替换原贪吃蛇，支持一键切换双模式：
    - **3D 引擎模式**：FPU 实时投影渲染 3 种 3D 模型（嵌套超立方体、正二十面体、60 顶点参数化 3D 环形面 Torus），支持深度雾化着色、3 套霓虹配色与触控 360° 惯性拖拽旋转。
    - **重力粒子沙盒**：72 颗彩色尾迹粒子，支持触控长按触发 **旋涡（Vortex）/ 黑洞引力（Gravity）/ 冲击波斥力（Repel）** 与一键中心超新星爆发。
- **主菜单与存储更新（`App/app_launcher.c`, `App/app_storage.c/.h`, `CMakeLists.txt`）**：
  - 保留 `Tools & SD` 与 `APP_ACTIVE_MODE=APP_MODE_DEMO` 原版 Demo 宏开关，删除旧游戏文件 `app_game_2048.*`、`app_game_breakout.*`、`app_game_snake.*`。

### 资源占用与验证（STM32F411RE：512 KB FLASH / 128 KB RAM）
- **Debug (`-O0`)**：0 错误 0 警告 — FLASH **450,644 B (85.95%)**（剩余 ~73.6 KB），RAM **103,568 B (79.02%)**（剩余 ~27.5 KB）。
- **Release (`-Os`)**：0 错误 0 警告 — FLASH **270,988 B (51.69%)**（剩余 ~253 KB），RAM **103,504 B (78.97%)**。
- **原版 Demo 模式（`-DAPP_ACTIVE_MODE=0`）**：`-Wall -Wextra` 校验 0 错误 0 警告。

---

## [v1.0.1] - 2026-12-10 持久化项目协作规则

### 新增
- 在项目根目录新增 `AGENTS.md`，将“编译验证 → 迭代 `Docs/CHANGELOG.md` → Git 提交并推送”以及 CubeMX 安全边界、SPI2 共享总线与 `APP_ACTIVE_MODE` 宏约束持久化为常驻工作区规则，后续新建会话自动生效。

---

## [v1.0.0] - 2026-12-10 代码审查优化 & 迷你游戏工具盒子

### 1. 构建系统与资源裁剪
- **CubeMX 安全迁移**：将用户源码、头文件路径与 `Screen`/`lvgl` 目标从 CubeMX 自动生成的 `cmake/stm32cubemx/CMakeLists.txt` 迁移至根目录 `CMakeLists.txt`（通过 `target_include_directories(stm32cubemx INTERFACE ...)` 向下传递），后续重新生成 CubeMX 代码不再覆盖用户配置。
- **剔除冗余库与文件**：
  - `Screen` 仅编译实际使用的 `DEV_Config.c`、`st7789.c`、`cst816d.c`，不再编译未使用的 Waveshare `GUI_Paint`/`GUI_BMP`/`Fonts`（同时消除了其连带拉入的 `fopen`/`printf`/`malloc` 依赖）。
  - `lvgl` 仅编译 `Screen/lvgl/src/*.c`，跳过 `examples/`。
  - 删除冗余备份文件 `Core/Src/lcd.bk`。
- **LVGL 配置裁剪（`Screen/lvgl/lv_conf.h`）**：
  - 关闭未使用的内置驱动 `LV_USE_ST7789`（连带关闭 `LV_USE_GENERIC_MIPI`）与 20 余个未用控件（`chart`/`scale`/`calendar`/`keyboard`/`textarea`/`table`/`menu`/`span` 等）及 `LV_LOG_TRACE_*`。
  - 启用 `LV_FONT_MONTSERRAT_12` 并调整默认字体为 `14`，使 240×320 竖屏信息密度与排版更协调。
  - 调整 `LV_MEM_SIZE` 为 `56 KB`、`LV_DEF_REFR_PERIOD` 为 `20 ms`（最高 50 FPS）。

#### 内存与 Flash 占用对比（STM32F411RE：512 KB FLASH / 128 KB RAM）

| 构建模式 | 指标 | 改造前（仅 Demo） | 改造后（含 3 款游戏 + 工具盒） | 变化 |
| :--- | :--- | :---: | :---: | :---: |
| **Debug (`-O0`)** | FLASH | ~495.5 KB (96.8%) | **430.6 KB (82.13%)** | **-64.9 KB** |
| **Debug (`-O0`)** | RAM | ~105.5 KB (82.5%) | **97.8 KB (74.63%)** | **-7.7 KB** |
| **Release (`-Os`)** | FLASH | ~245.7 KB (48.0%) | **259.7 KB (49.53%)** | +14.0 KB（含整套应用） |
| **Release (`-Os`)** | RAM | ~86.5 KB (67.6%) | **97.8 KB (74.61%)** | +11.3 KB（含双缓冲与新任务栈） |

---

### 2. 驱动层与 RTOS 关键修复及性能优化
- **SPI2 真异步 DMA 刷屏（`DEV_Config.c/.h`, `st7789.c/.h`, `lcd.c`）**：
  - 使用 ISR 安全的二值信号量 `s_spi2_bus_sem` 和 `s_lcd_dma_done_sem` 替代原 `spi2_mutex`，解决互斥锁无法在 DMA 中断释放的问题。
  - 短命令/窗口地址（11 字节）改用快速轮询传输，大块显存数据通过 `st7789_flush_async()` 发起 DMA 传输，并在 `HAL_SPI_TxCpltCallback` / `HAL_SPI_ErrorCallback` 中拉高 `LCD_CS` 并释放信号量。
  - 在 `lcd.c` 中注册 `lv_display_set_flush_wait_cb()`，利用信号量零忙等唤醒，使 2 块 24 行局部显存（11.5 KB × 2）真正实现 CPU 渲染与 SPI DMA 传输并行。
  - 修复 `DEV_SPI_Write_nByte` 传入 `uint32_t Len` 超 65535 字节截断为 `uint16_t` 的隐患，以及 `st7789_draw_rectangle` 缓冲区误声明为 `uint16_t buf[width * 2]` 导致的像素错乱与 VLA 栈溢出风险。
  - 清理 `DEV_Config.h` 中残留的 `#include <unistd.h>` 与冲突的 `#define true/false` 宏。
- **触摸屏驱动加固（`cst816d.c/.h`, `touchpad.c`）**：
  - 为中断共享标志 `cst816d_read_flag` 补齐 `volatile` 修饰，防止 `-Os` 优化失效。
  - 改为在发起 I2C 读取**之前**清除标志位，消除读取期间新中断被覆盖丢失的竞态。
  - 将 `0x02` 与 `0x03~0x06` 两次 I2C 读取合并为单次 5 字节连续读取，降低 I2C 耗时并保证数据原子性；添加坐标范围钳位与 50 ms 有限超时，避免 I2C 异常导致 UI 卡死。
  - 新增 `cst816d_poll()` 三态返回与 50 ms 按住防抖窗口（`TOUCH_HOLD_TIMEOUT_MS`），避免拖动滑块/挡板时因中断周期抖动产生误松手；移除无用的空 `indev_button` 轮询。
- **SPI SD 卡驱动修复（`FATFS/Target/user_diskio.c`, `FATFS/App/fatfs.c`）**：
  - 修复 `USER_initialize()` 结束后错误将 SPI2 分频设为 `PRESCALER_4`（10.5 MHz）导致屏幕刷屏永久降速一半的问题，改为保存并恢复原分频（`PRESCALER_2`，21 MHz @ APB1 42 MHz）。
  - 将 `SD_WaitReady`、`SD_ReceiveData` 和初始化轮询全部改为基于 `HAL_GetTick()` 的毫秒超时，并增加 `CMD0` 快速探测，**无 SD 卡时启动探卡耗时 < 15 ms**，不再长时间卡死总线。
  - 扇区读写改用 64 字节 / 512 字节块级 `HAL_SPI_TransmitReceive`/`HAL_SPI_Transmit`，显著提升读写吞吐。
  - 修复多块写入中 `CardType & SD_TYPE_V2` 遗漏 `SD_TYPE_V2HC` 的 `ACMD23` Bug；修复 `get_fattime()` 返回无效时间戳 `0`。
- **背光与按键/异常诊断（`DEV_Config.c`, `stm32f4xx_it.c`, `main.c`, `freertos.c`）**：
  - `DEV_SetBacklight()` 支持完整 `0~100%` 范围，并提供 `DEV_GetBacklight()` 供 UI 同步。
  - `HAL_GPIO_EXTI_Callback` 中移除 RTT 打印与硬件直接修改，改为 200 ms 软件消抖 + 设置标志位 `g_b1_pressed_flag`，由 `StartLvglTask` 在任务上下文安全处理。
  - 为 `HardFault`/`MemManage`/`BusFault`/`UsageFault` 和 `Error_Handler` 增加 RTT 致命错误输出。
  - `StartLvglTask` 主循环改用 `lv_timer_handler()` 返回的动态休眠时长（钳位 `2~20 ms`）；移除重复日志回调注册、无效 `LV_PALETTE_NONE` 与常驻全局测试缓冲；`StartDefaultTask` 改为延迟挂卡 + LD2 心跳指示。

---

### 3. 新增应用：迷你游戏与工具盒子（`App/`）
新建模块化应用层目录 `App/`，统一采用深色板岩主题（240×320 竖屏），切换页面时自动销毁子页面定时器并清理屏幕对象，避免内存泄漏：

| 模块文件 | 功能说明 |
| :--- | :--- |
| `App/app_config.h` | 主模式宏开关（`APP_MODE_MINI_HUB` / `APP_MODE_DEMO`）与开机彩屏测试开关 |
| `App/app_storage.c/.h` | SD 卡统一挂载/重挂管理与游戏最高分持久化（有卡读写 `SCORES.TXT`，无卡自动降级 RAM 缓存） |
| `App/app_launcher.c/.h` | 2×2 主菜单启动器，含顶部 SD 状态胶囊、各游戏最高分实时显示、底部快捷背光条 |
| `App/app_game_2048.c/.h` | 经典 2048：全棋盘手势滑动合并、经典配色与自适应字号、胜负遮罩、最高分自动存档 |
| `App/app_game_breakout.c/.h` | 50 FPS 打砖块：触控区域直接拖动挡板、定点子像素物理反弹、5×6 彩色砖块、3 命与多关卡递进 |
| `App/app_game_snake.c/.h` | 经典贪吃蛇：支持棋盘滑动 + 底部方向键双操作、蛇尾复用零冗余重绘、随得分加速、最高分存档 |
| `App/app_tools.c/.h` | 工具与设置：背光调节（与 B1 按键同步）、FreeRTOS Heap / LVGL RAM / 运行时长实时监控、SD 文件浏览器与 `.txt` 文本阅读器 |
| `App/app_demo.c/.h` | 完整保留并修复后的原版 Demo（修复扩展名匹配、目录误打开、`f_read` 返回值检查、异常分支窗口泄漏及静态缓冲占用） |

### 4. 编译验证结果
- `cmake --preset Debug && cmake --build --preset Debug`：通过，0 错误 0 警告。
- `cmake --preset Release && cmake --build --preset Release`：通过，0 错误 0 警告。
- `APP_ACTIVE_MODE=0`（原版 Demo 模式）语法与 `-Wall -Wextra` 检查：通过，0 错误 0 警告。

---

## 迭代记录模板（后续修改请按此格式追加至上方）

```markdown
## [vX.Y.Z] - YYYY-MM-DD 简短标题
### 新增 / 优化
- ...
### 修复
- ...
### 资源占用与验证
- Debug: FLASH xx.xx% / RAM xx.xx% | Release: FLASH xx.xx% / RAM xx.xx%
```
