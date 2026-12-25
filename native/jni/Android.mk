LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := liquidglass_float

LOCAL_CFLAGS   := -std=c17 -fvisibility=hidden
LOCAL_CPPFLAGS := -std=c++17 -fvisibility=hidden
LOCAL_CPPFLAGS += -DIMGUI_DISABLE_DEBUG_TOOLS

# ---- 头文件路径 ----
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/Android_draw
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/Android_Graphics
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/Android_touch
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/ImGui
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/ImGui/backends
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/tools
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/stb_image
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/fonts
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/picture
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/glass
LOCAL_C_INCLUDES += $(LOCAL_PATH)/src
LOCAL_C_INCLUDES += $(LOCAL_PATH)/src/ytbl

# ---- 入口 ----
LOCAL_SRC_FILES := src/main.cpp

# ---- 应用层（本项目自有代码）----
LOCAL_SRC_FILES += src/Android_draw/draw_Gui.cpp
LOCAL_SRC_FILES += src/Android_draw/TouchHelperA.cpp
LOCAL_SRC_FILES += src/Android_draw/Blurred.cpp
LOCAL_SRC_FILES += src/Android_draw/glasmio_glass.cpp
LOCAL_SRC_FILES += src/Android_draw/GlassBackend.cpp
LOCAL_SRC_FILES += include/fonts/font.cpp

# ---- 图形后端（OpenGL ES 3.0）----
LOCAL_SRC_FILES += src/Android_Graphics/GraphicsManager.cpp
LOCAL_SRC_FILES += src/Android_Graphics/OpenGLGraphics.cpp

# ---- Dear ImGui 1.91.4 核心 + 后端适配 ----
LOCAL_SRC_FILES += src/ImGui/AndroidImgui.cpp
LOCAL_SRC_FILES += src/ImGui/my_imgui.cpp
LOCAL_SRC_FILES += src/ImGui/my_imgui_impl_android.cpp
LOCAL_SRC_FILES += src/ImGui/imgui.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_demo.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_draw.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_tables.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_widgets.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_impl_android.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_impl_opengl3.cpp
LOCAL_SRC_FILES += src/ImGui/stb_image.cpp

# ---- 液态玻璃组件库（LiquidGlass-Cpp / ytbl，全部 .cpp 原样编译）----
GLASS_LIST := $(wildcard $(LOCAL_PATH)/src/ytbl/*.cpp)
LOCAL_SRC_FILES += $(GLASS_LIST:$(LOCAL_PATH)/%=%)

# ---- 链接库 ----
LOCAL_LDLIBS := -llog -landroid -lEGL -lGLESv3

include $(BUILD_EXECUTABLE)
