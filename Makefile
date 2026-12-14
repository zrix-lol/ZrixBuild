# Theos tweak -> MLBBEsp.dylib (arm64). Needs macOS (or Linux with a Theos iOS SDK toolchain) and Theos installed.
# Bundle filter: com.mobile.legends (MLBB, measured from Info.plist of the supplied IPA).
export ARCHS = arm64
export TARGET = iphone:clang:latest:13.0
INSTALL_TARGET_PROCESSES = legends

include $(THEOS)/makefiles/common.mk

TWEAK_NAME = MLBBEsp

IMGUI = third_party/imgui
MLBBEsp_FILES = src/main.mm src/overlay.mm src/anticheat.mm src/license_client.mm src/hero_icons.mm \
	src/game.cpp src/ui.cpp src/fonts.cpp src/icon_data.cpp src/obfus.cpp src/fishhook.c \
	$(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp $(IMGUI)/imgui_widgets.cpp \
	$(IMGUI)/backends/imgui_impl_metal.mm
MLBBEsp_CFLAGS = -I$(IMGUI) -I$(IMGUI)/backends -Isrc -Ithird_party/stb
MLBBEsp_OBJCFLAGS = -fobjc-arc
MLBBEsp_OBJCCFLAGS = -fobjc-arc
MLBBEsp_CCFLAGS = -std=c++20 -Wno-unused-const-variable
MLBBEsp_FRAMEWORKS = UIKit Foundation Metal MetalKit QuartzCore Security AudioToolbox

include $(THEOS_MAKE_PATH)/tweak.mk
