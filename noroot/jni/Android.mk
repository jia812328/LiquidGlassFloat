LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := akun_imgui

LOCAL_CFLAGS   := -std=c17 -fvisibility=hidden -DNOROOT_BUILD
LOCAL_CFLAGS   += -DVK_USE_PLATFORM_ANDROID_KHR -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES

LOCAL_CPPFLAGS := -std=c++17 -fvisibility=hidden -DNOROOT_BUILD
LOCAL_CPPFLAGS += -DVK_USE_PLATFORM_ANDROID_KHR -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES
LOCAL_CPPFLAGS += -DIMGUI_DISABLE_DEBUG_TOOLS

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

# Shared library JNI entry (replaces Root main.cpp / TouchHelperA.cpp / Blurred.cpp)
LOCAL_SRC_FILES := src/jni_entry.cpp

# Core UI + LiquidGlass + Fonts
LOCAL_SRC_FILES += src/Android_draw/draw_Gui.cpp
LOCAL_SRC_FILES += src/Android_draw/glasmio_glass.cpp
LOCAL_SRC_FILES += src/Android_draw/GlassBackend.cpp
LOCAL_SRC_FILES += include/fonts/font.cpp

# ImGui core + OpenGL3 backend
LOCAL_SRC_FILES += src/ImGui/imgui.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_demo.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_draw.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_tables.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_widgets.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_impl_opengl3.cpp
LOCAL_SRC_FILES += src/ImGui/stb_image.cpp

# Full LiquidGlass-Cpp shader/animation library (all ytbl/*.cpp)
GLASS_LIST := $(wildcard $(LOCAL_PATH)/src/ytbl/*.cpp)
LOCAL_SRC_FILES += $(GLASS_LIST:$(LOCAL_PATH)/%=%)

LOCAL_LDLIBS := -llog -landroid -lEGL -lGLESv3

include $(BUILD_SHARED_LIBRARY)