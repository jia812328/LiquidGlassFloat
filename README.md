# AKUN LiquidGlass 3D 悬浮窗（免 Root & Root 双版本开源）

基于 **Android NDK (GLES3) + Dear ImGui + LiquidGlass-Cpp** 打造的液态玻璃 3D 悬浮菜单，同时提供 **免 Root 版 (`v4.4`)** 与 **Root 版 (`v6.8`)** 两套完整源码，支持灵动岛胶囊、双通道高斯模糊、iOS 26 空间 3D 视差背景、离屏 FBO 整板真 3D 透视与硬件陀螺仪联动。

## 效果

| 外观页 · 底部横栏导航 | 外观页 · 侧边竖栏导航 |
|---|---|
| ![底部横栏导航](docs/screenshots/01-bottom-tab.webp) | ![侧边竖栏导航](docs/screenshots/02-side-rail.webp) |

> 实机截屏（横屏，Root 版 v6.0 时期的界面，供参考整体布局）：顶部常驻灵动岛胶囊、液态玻璃设置面板、底部 / 侧边液态玻璃 Tab 导航，面板背后是系统级高斯模糊。v6.8 3D 版在此基础上新增了 3D 悬浮窗、三卡背景选择器、3D 自动复原等能力。

## 下载

- **最新版完整源码包**：[Releases · v6.8](https://github.com/jia812328/LiquidGlassFloat/releases/tag/v6.8) → `AKUN-LiquidGlass-3D-FloatingMenu-v6.8.zip`（原包，含 `root版本/` 与 `免root版本/`）
- 直接克隆仓库：`git clone https://github.com/jia812328/LiquidGlassFloat.git`
- 历史版本：[v6.0](https://github.com/jia812328/LiquidGlassFloat/releases/tag/v6.0) 是上一代 2D 模板悬浮窗（`native/` + `android/` 结构，已从 `main` 移除，可在该 tag 查看）

## 版本对比

| 项目 | 免 Root 版 (`noroot/`) | Root 版 (`root/`) |
| --- | --- | --- |
| 当前版本 | `v4.4` (`versionCode 26`) | `v6.8` (`versionCode 42`) |
| 包名 | `com.yuanbao.imguitpl.noroot` | `com.yuanbao.imguitpl` |
| 渲染方式 | 单窗口 `TextureView` + `libakun_imgui.so` | 原生 `SurfaceControl` + `imgui-test.sh` |
| 默认背景模式 | 双独立 FBO 高斯模糊（支持实时模糊半径调节） | 实时手机屏幕模糊（启动默认开启） |
| 陀螺仪来源 | `SensorManager`（`SENSOR_DELAY_FASTEST`） | NDK `ASensorManager`（100Hz 轮询） |
| `minSdk / targetSdk` | `21 / 33` | `21 / 26` |

## 核心特性

- **一体真 3D 玻璃悬浮窗**：采用离屏 FBO 整板透视渲染（`menu3d_fbo.h` + `Transform3D.h`），背景图、ImGui 控件、文字与 `lgx::` 液态玻璃组件 `1:1` 同步倾斜；镂空水晶边缘环（`20px` 厚度）无黑边、不遮挡 Root 实时模糊。
- **空间视差背景**：倾斜时背景图平滑反向缩放位移，呈现类似 iOS 26 Spatial Scene 的景深层次；支持三种背景模式（`缩略图三卡选择器`）丝滑交叉渐变。
- **3D 交互可自定义**：`外观` 页内置主题同款下拉框，支持 **`关闭` / `拖拽` / `陀螺仪`**，以及 **`关闭` / `松手即复原` / `3秒复原`** 自动回正策略。
- **拖拽与滚动互不冲突**：`拖拽` 仅在顶部标题栏、侧边栏空白处与边缘留白响应 3D 旋转，中间内容列表区域始终保持顺滑惯性上下滑动。
- **纯黑灵动岛胶囊**：独立平直渲染于顶部，不随菜单 3D 变形；横屏自动下移并隐藏软件内系统状态栏。
- **清晰主题与极简结构**：
  - `首页`：恢复默认、展开/收起参数栏、常驻胶囊、显示帧率、波浪组件、录屏红点
  - `外观`：外观主题、主题配色、导航样式、3 卡背景选择、3D 悬浮窗、3D 自动复原、灵动岛大小、动态模糊（Root 保留高斯模糊开关）
  - `调节`：显示帧率、实时帧率、灵动岛大小、模糊半径、窗口圆角
  - `其他`：防录屏、录屏启停、保存位置及占位演示控件
- **中文字库完整性**：`font.cpp` 通过 `ImFontGlyphRangesBuilder` 显式纳入 UI 全部唯一汉字（364 字），避免生僻字显示为 `?`。

## 目录结构

```text
LiquidGlassFloat/
├── README.md / LICENSE / THIRD_PARTY_NOTICES.md / .gitignore
├── docs/screenshots/       # 实机示例截图
├── noroot/                 # 免 Root 版完整源码 (Java + JNI)
│   ├── AndroidManifest.xml
│   ├── assets/             # 背景图 bg_portrait.jpg / bg_landscape.jpg
│   ├── res/
│   ├── src/                # FloatService / MainActivity / NativeBridge
│   └── jni/
│       ├── Android.mk
│       ├── Application.mk
│       ├── include/        # Transform3D.h, menu3d_fbo.h, fonts/ 等
│       └── src/            # jni_entry.cpp, draw_Gui.cpp, ytbl/ 等
└── root/                   # Root 版完整源码 (Java + JNI)
    ├── app/src/main/
    │   ├── AndroidManifest.xml
    │   ├── java/
    │   └── res/
    └── jni/
        ├── Android.mk
        ├── Application.mk
        ├── include/
        └── src/            # main.cpp, root_bg_renderer.cpp, draw_Gui.cpp, ytbl/ 等
```

## 编译步骤

环境要求：**Android NDK r26d**、**Build-Tools 34/35**、**Android SDK Platform 35**、**JDK 11+**。

### 1. 免 Root 版 (`noroot/`)

```bash
# 编译 libakun_imgui.so
$NDK_HOME/ndk-build -C noroot -j4

# 使用 aapt2 + javac + d8 + zipalign + apksigner 打包并放入 noroot/libs/arm64-v8a/libakun_imgui.so
# (libakun_imgui.so 建议使用 ZIP_STORED 未压缩存入 APK，并执行 zipalign -f -p 4)
```

### 2. Root 版 (`root/`)

```bash
# 编译原生可执行文件 imgui-test.sh
$NDK_HOME/ndk-build -C root -j4

# 复制到 assets/ 后打包签名
cp root/libs/arm64-v8a/imgui-test.sh root/app/src/main/assets/imgui-test.sh
# aapt2 link 时请务必显式传入版本与 SDK 参数：
#   --version-code 42 --version-name 6.8 --min-sdk-version 21 --target-sdk-version 26
```

## 仓库整理说明

- 仓库内 `root/`、`noroot/` 与源码包里的 `root版本/`、`免root版本/` 内容一致，只做了重命名与去冗余：
  - 删除两个版本中均未被引用的生成头文件 `fonts/zh_Font.h`、`picture/Picture_1.h`（各约 8.7MB / 4.1MB）；
  - 删除备份与编辑器产物 `animation.h.bak`、`compile_commands.json`、空占位 `include/TheGame/` 及未被引用的 `animation/`；
  - `root/jni/Android.mk` 同步去掉已不存在的 `include/TheGame` 头文件路径。
- 字体（`字体_glass.h`）、头像（`avatar.h`）、背景（`menu_bg_data.h`、`bg_*.jpg`）、Dear ImGui、LiquidGlass-Cpp 均已随仓库提供，克隆后可直接 `ndk-build`。

## 开源说明

- 本仓库**不包含任何私钥签名文件（`.keystore` / `.jks`）与预编译产物**，请在本地自行生成签名文件后打包。
- 本项目仅包含悬浮窗界面与 3D 渲染框架演示，不包含任何游戏内存或作弊相关代码。
- 第三方组件（Dear ImGui、stb_image、LiquidGlass-Cpp、AndroidLiquidGlass 等）的许可与来源见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
