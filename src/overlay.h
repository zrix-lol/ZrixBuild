#pragma once
#include <string>

// Creates the transparent ImGui/Metal overlay window above the game. Main thread only. Idempotent.
void OverlayStart(const std::string& bundleVersion);
