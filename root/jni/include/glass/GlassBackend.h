// 把液态玻璃组件库(lgx)的绘制指令转发到 Dear ImGui 的 ImDrawList。
// 摘自有赞示例的 ImGuiCanvasBackend，原样保留其回调逻辑。
#pragma once

namespace glass_host {
void InstallBackend();          // 挂 CanvasBackend（需在 startup 前调用）
void SyncFrameState();          // 每帧喂 surface / pointer（NewFrame 之后调用）
bool Startup();                 // setScale / setBackdrop / setTextMeasurer / startup
void Shutdown();
}
