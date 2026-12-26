# 第三方组件声明

本仓库包含以下第三方组件，版权归各自作者所有，按其许可协议分发：

| 组件 | 位置 | 许可 |
|---|---|---|
| Dear ImGui | `*/jni/include/ImGui/`、`*/jni/src/ImGui/` | MIT — https://github.com/ocornut/imgui |
| stb_image | `*/jni/include/stb_image/`、`*/jni/src/ImGui/stb_image.cpp` | Public Domain / MIT — https://github.com/nothings/stb |
| LiquidGlass-Cpp（`ytbl` / `lgx`） | `*/jni/src/ytbl/` | Apache-2.0 — https://github.com/SilentEaves/LiquidGlass-Cpp |
| AndroidLiquidGlass（LiquidGlass-Cpp 的上游） | 见 `ytbl/NOTICE` | Apache-2.0 — https://github.com/Kyant0/AndroidLiquidGlass |
| AndroidSurfaceImgui-Enhanced 模板件（`ANativeWindowCreator`、触控/工具头文件、`my_imgui*` 等） | `*/jni/include/...`、`*/jni/src/ImGui/` | MIT — https://github.com/AFan4724/AndroidSurfaceImgui-Enhanced |

`*/jni/src/ytbl/` 下附有上游的 `LICENSE` 与 `NOTICE` 原文。

字体（`字体_glass.h`）、头像（`avatar.h`）、背景图（`menu_bg_data.h`、`bg_*.jpg`）等素材来自原工程，仅供学习交流。

本项目自有代码（除上述第三方部分外）以 MIT 协议开源，见 [LICENSE](LICENSE)。
