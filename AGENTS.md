---
description: pj_nucleo_lvgl 项目迭代流程、构建与 Git 提交规范
---

# pj_nucleo_lvgl 项目协作规则

## 1. 每次迭代必须执行的交付流程

每当完成代码修改、Bug 修复或新功能迭代后，必须按顺序完成以下步骤：

1. **编译验证**：使用工程的 CMake 预设（Debug / Release）编译确认 0 错误、0 警告，并核对 STM32F411RE（512 KB FLASH / 128 KB RAM）的内存与 Flash 占用；涉及应用层公共接口改动时，同时确认 `APP_ACTIVE_MODE=APP_MODE_DEMO` 可编译通过。
2. **迭代变更文档**：在 `Docs/CHANGELOG.md` 顶部按模板追加新版本条目，记录本次改动详情与 Flash/RAM 验证结果。
3. **Git 提交与推送**：将本次迭代相关的代码与文档变更执行 `git add`、`git commit` 并 `git push` 至远程仓库 `origin/main`。
   - 提交前检查 `git status`，避免将与本次迭代无关的本地 IDE 自动改动（例如 `.clangd`、`.vscode/c_cpp_properties.json`）混入提交。

## 2. 项目架构与开发约束

- **硬件与总线**：STM32F411RE（SYSCLK 84 MHz，APB1 42 MHz）；ST7789 240×320 竖屏与 SD 卡共享 SPI2（21 MHz，`SPI_BAUDRATEPRESCALER_2`），必须通过 `DEV_SPI_BusLock()` / `DEV_SPI_BusUnlock()` 信号量互斥访问；无 SD 卡时探卡须快速失败，禁止阻塞 UI 启动。
- **CubeMX 安全边界**：新增用户源文件、头文件路径与库目标统一维护在根目录 `CMakeLists.txt` 中，禁止修改 CubeMX 自动生成的 `cmake/stm32cubemx/CMakeLists.txt`。
- **Demo 保留策略**：应用入口由 `App/app_config.h` 的 `APP_ACTIVE_MODE` 宏控制（`APP_MODE_MINI_HUB` 与 `APP_MODE_DEMO`），后续迭代须继续保持原版 Demo 可通过宏一键切回。
- **沟通要求**：对需求或硬件细节不确定时，先向用户询问确认再动手修改。
