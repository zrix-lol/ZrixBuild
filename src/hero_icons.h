// Loads the embedded hero icon PNGs (icon_data.h, from assets/hero_icons/) into Metal textures and hands
// out ImTextureID values for ui.cpp to draw with ImDrawList::AddImage. Pure C++ interface: ui.cpp never
// touches Objective-C or MTLTexture directly. Implemented in hero_icons.mm (needs the Metal device).
#pragma once
#include <cstdint>
#include <string>

namespace hero_icons {

// Decodes every embedded PNG and uploads it as a Metal texture. Call once, after the MTLDevice exists
// (overlay.mm, right after MTLCreateSystemDefaultDevice()). Safe to call more than once: later calls
// are a no-op if textures are already loaded. mtlDevice is an (__bridge void*) of an id<MTLDevice>.
void LoadAll(void* mtlDevice);

// Returns the ImTextureID (really an (intptr_t)(__bridge void*)id<MTLTexture>) for a hero's mlbb.io slug,
// or 0 if that slug has no icon (unknown hero, decode failure, or LoadAll() was never called/not finished).
// 0 is never a valid texture id, so callers can treat it as "draw nothing, fall back to text".
uintptr_t Get(const std::string& slug);

} // namespace hero_icons
