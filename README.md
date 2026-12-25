# LiquidGlassFloat · 液态玻璃悬浮窗

> 基于 **Dear ImGui + OpenGL ES 3.0** 的 Android Root 悬浮窗：iOS 26 风格的液态玻璃面板、系统级高斯模糊底板、灵动岛式常驻胶囊，纯 C++ 实现，无 Gradle / Android Studio 依赖。

> 一个「模板级」的 Android 悬浮窗工程：APK 只负责释放并拉起一个 root 权限下的 ELF，所有界面都在 ELF 里用 ImGui 绘制。

---

## 效果

| 外观页 · 底部横栏导航 | 外观页 · 侧边竖栏导航 |
|---|---|
| ![底部横栏导航](docs/screenshots/01-bottom-tab.webp) | ![侧边竖栏导航](docs/screenshots/02-side-rail.webp) |

> 实机截屏（横屏）：顶部是常驻灵动岛胶囊（头像 / 状态文字 / 波浪动画 / 收起箭头），中间是液态玻璃设置面板，底部或侧边为液态玻璃 Tab 导航。面板背后是系统级高斯模糊，不是截图磨砂。

## 下载

- **完整源码包**（已含第三方源码、字体与头像头文件，离线可直接编译）：到 [Releases](https://github.com/jia812328/LiquidGlassFloat/releases) 下载 `LiquidGlassFloat-v6.0-full-source.zip`
- **仓库源码**：`git clone https://github.com/jia812328/LiquidGlassFloat.git`，再按下方「快速开始」拉取依赖

## 特性

| 模块 | 说明 |
|---|---|
| **液态玻璃 UI** | 移植 [LiquidGlass-Cpp](https://github.com/SilentEaves/LiquidGlass-Cpp)（`ytbl` / `lgx`）组件库：面板、胶囊按钮、开关、滑块、下拉菜单、弹窗、TabStrip 标签栏、11 个矢量图标，带弹簧阻尼/光晕/高光 |
| **透镜折射渲染** | `glasmio_glass.cpp`：圆角矩形 SDF 球面倒角折射 + 7 波段微色散 + 实时背景采样（`glCopyTexSubImage2D`），纯 GLES3 shader |
| **系统级高斯模糊** | `Blurred`：在 `SurfaceComposerClient` 隐藏 API 上建一个独立的模糊图层（`setBackgroundBlurRadius`），悬浮窗背后是真正的系统模糊，不是截图磨砂 |
| **灵动岛 / 常驻胶囊** | 展开态也在最上层绘制常驻胶囊：头像 → 通知文字 → 跳动波浪 → 无字箭头，支持录屏红点、尺寸调节 |
| **导航与设置** | 四页 TabStrip（首页 / 外观 / 调节 / 其他）；浅色、深色主题；4 套主题色；阻尼、圆角、玻璃浓度、模糊半径、帧率显示等都可实时调，写入 `/data/local/tmp/lg_tpl_cfg.ini` 持久化 |
| **交互细节** | 二阶弹簧动画、防触摸穿透（穿透录制模式）、触摸点拦截（不把点击透传给下层 App）、防录屏（`eSkipScreenshot`）、横竖屏自适应、左上角三点长按 0.3s 拖动 |
| **一键 APK** | 极简原生 APK：开启 / 关闭悬浮窗；覆盖安装（`MY_PACKAGE_REPLACED`）自动杀掉旧进程并换成新版 ELF，不会出现两个窗口 |

## 目录结构

```text
LiquidGlassFloat/
├── native/                       # C++ 侧：编出 root ELF（悬浮窗本体）
│   ├── build.sh                  # 一键 ndk-build
│   ├── fetch_deps.py             # 拉取未随仓库分发的第三方源码（钉死版本）
│   ├── gen_assets.py             # 字体 / 头像 -> C 数组头文件
│   ├── assets/                   # 放你自己的字体与头像（不入库）
│   ├── patches/                  # 对第三方源码的改动补丁
│   └── jni/
│       ├── Android.mk / Application.mk
│       ├── include/              # 头文件（字体、玻璃、模糊、触摸、窗口）
│       └── src/
│           ├── main.cpp          # 入口：建窗 -> 初始化 -> 主循环
│           ├── Android_draw/     # 界面与渲染：draw_Gui / Blurred / glasmio_glass / GlassBackend / TouchHelperA
│           ├── Android_Graphics/ # OpenGL ES 3.0 后端
│           ├── ImGui/            # Dear ImGui（+ Android/GLES3 适配）
│           └── ytbl/             # LiquidGlass-Cpp 液态玻璃组件库
├── docs/screenshots/             # 实机示例截图
└── android/                      # Java 侧：极简 APK 启动器
    ├── build_apk.sh              # aapt2 + d8 + apksigner 打包
    └── app/src/main/             # Manifest / MainActivity / Bin / UpdateReceiver / res
```

## 环境要求

- **运行设备**：Android 7.0+（arm64-v8a），**需要 Root**（悬浮窗走 `SurfaceComposerClient` 隐藏 API 建系统图层，普通 App UID 被挡，必须 root/shell 身份运行 ELF）
- **编译**：Android NDK（r21+，本项目用 r29 验证）；Android SDK：`build-tools/34.0.0`、`platforms/android-35`；JDK（`javac`/`keytool`）；Python 3

## 快速开始

```bash
# 0) 克隆
git clone https://github.com/jia812328/LiquidGlassFloat.git && cd LiquidGlassFloat

# 1) 拉取第三方源码（Dear ImGui 1.91.4 / 模板公共文件 / LiquidGlass-Cpp，按固定 commit 下载并打补丁）
python3 native/fetch_deps.py

# 2) 打包字体与头像（可选；不带字体中文会回退成方块，不带头像就不画头像）
#    把有授权的 TTF 放到 native/assets/fonts/app.ttf，头像放到 native/assets/avatar.png
python3 native/gen_assets.py --font /path/to/your-font.ttf --avatar /path/to/avatar.png

# 3) 编译 ELF（产物 native/libs/arm64-v8a/liquidglass_float）
export ANDROID_NDK_HOME=/path/to/android-ndk-r29
bash native/build.sh

# 4) 打包 APK（产物 android/LiquidGlassFloat.apk）
export ANDROID_HOME=/path/to/Android/Sdk
export ANDROID_BUILD_TOOLS=$ANDROID_HOME/build-tools/34.0.0
export ANDROID_JAR=$ANDROID_HOME/platforms/android-35/android.jar
bash android/build_apk.sh
```

> `fetch_deps.py` 是幂等的，可以反复执行；`--force` 表示全部重下。
> 只改 C++ 重编第 3 步即可；改了 Java/资源再跑第 4 步（它会自动把第 3 步产出的 ELF 塞进 APK 的 assets）。

## 安装与使用

1. `adb install -r android/LiquidGlassFloat.apk`（或文件管理器点安装）
2. 打开 App，点「**开启原模板悬浮窗**」→ 弹出 root 授权，允许即可
3. 悬浮窗操作：
   - 左上角「三点」**长按 0.3 秒**开始拖动窗口
   - 点顶部胶囊 → 收起成小胶囊；点小胶囊再展开
   - 展开后四个标签页：首页 / 外观 / 调节 / 其他
   - 「其他」里可以退出悬浮窗；「录制穿透」开启后悬浮窗不挡触摸
4. 关闭：App 内点「关闭原模板悬浮窗」

**签名说明**：首次执行 `build_apk.sh` 会在 `android/tools/debug.keystore` 自动生成一把固定调试签名，之后每次重新打包签名一致，可直接覆盖安装（签名变了会 `INSTALL_FAILED_UPDATE_INCOMPATIBLE`）。这个 keystore 只用于调试，**不要拿去上架**。

## 配置

界面上的设置会自动保存到：

```text
/data/local/tmp/lg_tpl_cfg.ini
```

| 键 | 含义 |
|---|---|
| `light` | 浅色(1) / 深色(0) |
| `accent` | 主题色索引（海蓝 / 森林绿 / 紫罗兰 / 珊瑚红） |
| `tab_layout` | 导航栏样式：侧边竖栏(0) / 底部横栏(1) |
| `blur` / `dyn_blur` | 高斯模糊开关 / 动态模糊 |
| `blur_radius` | 模糊半径（20–240） |
| `corner` | 窗口圆角（dp） |
| `opacity` | 玻璃浓度（10–75，%） |
| `island_always` / `island_wave` / `island_recdot` / `island_scale` | 常驻胶囊 / 波浪动画 / 录屏红点 / 胶囊尺寸 |
| `show_fps` | 显示帧率 |
| `right_expanded` | 参数栏默认展开 |
| `permeate` | 录制穿透 |

删除该文件即恢复默认外观。

## 常见问题

- **开了开关没反应 / 提示需要 Root**：确认设备已 root 且授予了「永久允许」；`su -c id` 能返回 `uid=0`。
- **覆盖安装后有两个悬浮窗**：本项目已处理（`UpdateReceiver` + 启动前 `pkill`）；若从更早的手搓版升级，先 `su -c 'pm uninstall com.demo.imguifloat'`。
- **中文显示为方块**：没有生成 `font_data.h`，执行 `python3 native/gen_assets.py --font 你的字体.ttf` 后重编。
- **没有头像圆角**：没有生成 `picture/avatar.h`，同上用 `--avatar 你的头像.png`。
- **想要 32 位 / 其他 ABI**：改 `native/jni/Application.mk` 的 `APP_ABI`，APK 侧把 `app/src/main/jniLibs/<abi>/` 或者 `assets` 换成对应产物即可（当前脚本按 arm64-v8a 固定路径拷贝）。

## 第三方与许可

| 组件 | 来源 | 许可 |
|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) v1.91.4 | ocornut | MIT |
| [LiquidGlass-Cpp](https://github.com/SilentEaves/LiquidGlass-Cpp)（`ytbl`/`lgx`） | SilentEaves（移植自 [Kyant0/AndroidLiquidGlass](https://github.com/Kyant0/AndroidLiquidGlass)） | Apache-2.0 |
| [AndroidSurfaceImgui-Enhanced](https://github.com/AFan4724/AndroidSurfaceImgui-Enhanced)（`ANativeWindowCreator`、触摸、stb_image 等模板件） | AFan4724 | MIT |
| stb_image v2.28 | nothings/stb | Public Domain / MIT |

本项目自有代码以 **MIT** 协议开源，详见 [LICENSE](LICENSE)；第三方声明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
仓库不随源码分发字体与头像图片，请自备拥有合法授权的素材；Releases 里的完整源码包已附原始工程使用的字体/头像头文件，仅供学习交流。

## 免责声明

本项目仅供 Android 图形渲染 / ImGui 界面技术学习与交流。使用 Root 权限修改系统图层属于进阶操作，请自行评估设备风险；因使用本程序造成的一切后果由使用者自行承担。本项目与 Dear ImGui、AndroidLiquidGlass 等上游作者无隶属关系，也不对第三方项目的质量与维护负责。
