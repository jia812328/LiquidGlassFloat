# 架构说明

## 一、整体分层

```text
┌──────────────────────────── 进程 A：App（普通 UID，极简启动器）────────────────────────────┐
│  MainActivity ──▶ Bin.start() ──su -c──▶ cp assets/liquidglass_float /data/local/tmp/ && 启动 │
│  UpdateReceiver（MY_PACKAGE_REPLACED）──▶ 检测旧进程在跑则 pkill + 重启新 ELF               │
└─────────────────────────────────────────────────────────────────────────────────────────────┘
┌──────────────────────────── 进程 B：liquidglass_float（root，悬浮窗本体）──────────────────┐
│  main.cpp                                                                                    │
│    ├─ GraphicsManager::OPENGL ─▶ OpenGLGraphics（EGL + GLES3 + imgui_impl_opengl3）         │
│    ├─ ANativeWindowCreator::Create()  ─▶ SurfaceComposerClient 建系统图层（悬浮窗窗口）      │
│    ├─ Touch::Init()                   ─▶ 读 /dev/input/event*，按触摸点坐标换算成 ImGui 输入 │
│    ├─ Font_Load()                     ─▶ font.cpp + 内嵌 font_data.h（中文字体）             │
│    ├─ glass_host::InstallBackend()    ─▶ lgx（LiquidGlass-Cpp）画布后端挂到 ImDrawList       │
│    ├─ glass_host::Startup()           ─▶ lgx 运行时启动（scale / 主题 / 文本测量）           │
│    └─ while(running) { drawBegin(); lgx::beginFrame(); graphics->NewFrame();                 │
│                         glass_host::SyncFrameState(); Layout_tick_UI(&running); EndFrame(); }│
└─────────────────────────────────────────────────────────────────────────────────────────────┘
```

## 二、模块职责

| 路径 | 职责 |
|---|---|
| `native/jni/src/main.cpp` | 全局变量、屏幕信息、创建悬浮窗窗口、主循环、退出清理 |
| `native/jni/src/Android_draw/draw_Gui.cpp` | **全部界面逻辑**：平台/主题/配置持久化、TabStrip 四页布局、灵动岛常驻胶囊、头像、开关/滑块/下拉框封装、弹簧动画、录屏提示、`Layout_tick_UI()` |
| `native/jni/src/Android_draw/Blurred.cpp/.h` | 独立模糊窗口：再建一个同位置、略大的系统图层，用 `SurfaceComposerClient.Transaction.setBackgroundBlurRadius()` 做系统级高斯模糊；`SetTheme` 切磨砂底色，`SetSkipScreenshot` 同步防录屏标志 |
| `native/jni/src/Android_draw/glasmio_glass.cpp/.h` | 自研透镜渲染器（移植自 Glasmio 0.1.7 的 `NativeControlLensOptics`）：GLES3 shader，圆角矩形 SDF + 球面倒角法线折射 `sqrt(u*(2-u))` + 7 波段色散 + 菲涅尔高光，按需 `glCopyTexSubImage2D` 采当前帧背景 |
| `native/jni/src/Android_draw/GlassBackend.cpp/.h` | `lgx::CanvasBackend` 的 ImGui 实现：把 LiquidGlass-Cpp 的矢量绘制指令转发到 `ImDrawList`，并每帧喂画布尺寸 / 指针状态 |
| `native/jni/src/Android_draw/TouchHelperA.cpp/.h` | 直接读 `/dev/input/event*` 的多点触控：坐标换算、横竖屏方向、向下层 App 透传、窗口命中拦截（`SetTouchObstacle`） |
| `native/jni/src/Android_Graphics/*` | 渲染后端抽象：`AndroidImgui` 基类 + `OpenGLGraphics`（EGL/GLES3），纹理加载 |
| `native/jni/include/native_surface/ANativeWindowCreator.h` | 通过 `SurfaceComposerClient` 隐藏 API 创建系统级悬浮图层（`setLayerStack`、`setAlpha`、`setCrop`、`setCornerRadius`、`setBackgroundBlurRadius`、`setBlurRegions`、`setFlags` 动态防截图） |
| `native/jni/src/ytbl/*` | LiquidGlass-Cpp 组件库（`lgx` 命名空间）：`PanelStyle`、`PillButton`、`Toggle`、`Slider`、`PopMenu`、`TabStrip`、`Dialog`、`Icons` |
| `native/jni/include/fonts/*` | `Font_Load()` 只加载一次中文字体；`font_data.h` 由 `gen_assets.py` 生成 |
| `native/jni/include/picture/avatar.h` | 圆形头像 PNG 内嵌（可缺省） |
| `native/jni/include/tools/sysn.h` | 模板遗留的 `/proc` 与进程内存工具函数（当前界面代码未强依赖） |
| `android/app/.../Bin.java` | 释放 assets 中的 ELF 到 `/data/local/tmp/liquidglass_float`，`su -c` 启动 / `pkill -9 -f` 停止（正则 `'[l]iquidglass_float'` 避免匹配到 su shell 自己） |
| `android/app/.../UpdateReceiver.java` | 覆盖安装后自动重启已在运行的悬浮窗 |
| `android/build_apk.sh` | 不走 Gradle：`aapt2` → `javac/ecj` → `d8` → `zipalign` → `apksigner` |

## 三、一帧里发生了什么

1. `drawBegin()`：屏幕方向变化时重置触摸坐标与窗口位置；同步防录屏开关到主窗 + 模糊窗。
2. `lgx::beginFrame(dt)`：液态玻璃库推进自己的弹簧/过渡动画。
3. `graphics->NewFrame()`：`imgui_impl_opengl3` + Android 后端开始新帧。
4. `glass_host::SyncFrameState()`：把画布尺寸、指针按下/抬起状态交给 `lgx`。
5. `Layout_tick_UI(&running)`：
   - 读配置（首次）、头像纹理（首次）、按屏宽屏高算缩放系数 `s_DpScale` 与 `lgxScale`；
   - 用二阶弹簧算展开量 `openP`（`Spring::Step` 子步积分，8~36 可调阻尼）；
   - `DrawDynamicIsland()`：在 `GetForegroundDrawList()` 上常驻画胶囊（最上层，窗口展开时仍在）；
   - 窗口展开时：先在**模糊窗**上 `g_Blurred->UpdateBlurWindow(x, y, w, h, radius, enabled, strength)`，再在 ImGui 透明窗口里依次画：整体圆角底 → `lgx::drawPanel` 卡片 → `lgx::TabStrip` / `lgx::Toggle` / `lgx::Slider` / `lgx::PopMenu` / `lgx::PillButton` → `glasmio::DrawGlass` 透镜（下拉弹层等）；
   - 把窗口矩形加入 `Touch::SetTouchObstacle()`，保证点在悬浮窗上的触摸被吞掉、不传给下层 App。
6. `graphics->EndFrame()`：渲染 `ImDrawData` 并 `eglSwapBuffers`。

## 四、图层顺序（自下而上）

```text
下层 App / 桌面
  └─ 模糊层（Blurred，系统 backgroundBlurRadius，位于 -1 层）
       └─ 主窗模糊底色 / 暗色遮罩（ImDrawList 填充）
            └─ lgx 玻璃卡片 / 控件（Canvas 矢量 + 背板折射着色器）
                 └─ glasmio 透镜（实时背景采样 + 色散高光）
                      └─ 前景层：常驻胶囊（GetForegroundDrawList）
```

## 五、移植时的两个坑（已处理）

- `lgx` 如果绑定 backdrop 纹理，会抓当前 framebuffer（也就是 ImGui 上一帧自己画的内容）做折射，结果把上一帧文字又糊一遍、头像区域被截成黑块；本工程不绑定 backdrop 纹理（不调用 `bindBackdropTexture`），玻璃走 `frostedFallbackColor()` 纯色磨砂，真正的背后模糊由 `Blurred` 系统底板（`setBackgroundBlurRadius`）负责。
- 覆盖安装不会杀掉已在运行的 root ELF 进程，会出现两个悬浮窗；`MainActivity` 启动前 + `UpdateReceiver` 都先 `pkill` 再起新进程。