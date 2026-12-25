# 第三方开源声明 / Third-Party Notices

本项目（LiquidGlassFloat）自有代码以 MIT 协议发布。仓库不直接分发以下第三方源码，
由 `native/fetch_deps.py` 按固定版本拉取后参与编译，其版权与许可归原作者所有：

## 1. Dear ImGui v1.91.4

- 来源：https://github.com/ocornut/imgui （tag `v1.91.4`）
- 许可：MIT License，Copyright (c) 2014-2025 Omar Cornut
- 使用文件：`imgui.*`、`imgui_draw.cpp`、`imgui_widgets.cpp`、`imgui_tables.cpp`、`imgui_demo.cpp`、`imstb_*.h`、`imconfig.h`
- 后端：`backends/imgui_impl_android.*`、`backends/imgui_impl_opengl3.*`（MIT，同属 Dear ImGui 仓库）

## 2. LiquidGlass-Cpp（`native/jni/src/ytbl/`，命名空间 `lgx`）

- 来源：https://github.com/SilentEaves/LiquidGlass-Cpp （commit `b7df81d`）
- 许可：Apache License 2.0
- 版权：Copyright 2025 Kyant（原项目 https://github.com/Kyant0/AndroidLiquidGlass，Apache-2.0）；C++ 移植由 SilentEaves 完成
- 本项目在拉取后对 `GlassPanel.cpp`、`GlassUI.h`、`PillButton.cpp`、`PopupMenu.cpp` 做了少量修改（见 `native/patches/02-liquidglass-cpp.patch`），并新增 `glasmio_glass.cpp`（本项目自研透镜渲染器）
- 本项目与原作者 Kyant、SilentEaves 无隶属关系，原作者不对本项目的代码质量与维护负责

## 3. AndroidSurfaceImgui-Enhanced 模板件

- 来源：https://github.com/AFan4724/AndroidSurfaceImgui-Enhanced （commit `3ba27a6`）
- 许可：MIT License，Copyright (c) 2023 AFan4724
- 使用文件：`ANativeWindowCreator.h`（本项目扩展了 `setAlpha` / `setCrop` / `setCornerRadius` / `setBackgroundBlurRadius` / `setBlurRegions` / `setFlags`，见 `native/patches/01-native-window-creator.patch`）、`TouchHelperA.*` 的基础实现、`Utils.h`、`VectorStruct.h`、`spinlock.h`、`my_imgui.*`、`my_imgui_impl_android.*`、`AndroidImgui.*`

## 4. stb_image v2.28

- 来源：https://github.com/nothings/stb
- 许可：Public Domain（或 MIT，二选一），Copyright (c) 2017 Sean Barrett

## 5. 素材（不随仓库分发）

- 字体：仓库不含字体文件。请把自备的、拥有合法授权的中文字体 TTF/OTF 放到 `native/assets/fonts/app.ttf`，用 `native/gen_assets.py` 生成 `font_data.h`。
- 头像：仓库不含头像图片。请把自备授权的图片放到 `native/assets/avatar.png`，用 `native/gen_assets.py` 生成 `picture/avatar.h`；不提供时界面会自动跳过头像绘制。
