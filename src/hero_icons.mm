#include "hero_icons.h"
#include "icon_data.h"

#import <Metal/Metal.h>
#import <Foundation/Foundation.h>

#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb/stb_image.h"

#include <unordered_map>
#include <mutex>

namespace hero_icons {
namespace {

std::mutex g_mutex;
bool g_loaded = false;
std::unordered_map<std::string, uintptr_t> g_bySlug;   // slug -> (intptr_t)(__bridge void*)id<MTLTexture>
NSMutableArray* g_retain = nil;   // keeps every id<MTLTexture> alive for the dylib's lifetime (ARC)

} // namespace

void LoadAll(void* mtlDevice) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_loaded) return;
    id<MTLDevice> device = (__bridge id<MTLDevice>)mtlDevice;
    if (!device) return;
    g_retain = [NSMutableArray new];
    for (const icon_data::Entry& e : icon_data::Table()) {
        int w = 0, h = 0, channels = 0;
        unsigned char* pixels = stbi_load_from_memory(e.data, static_cast<int>(e.size), &w, &h, &channels, 4);
        if (!pixels || w <= 0 || h <= 0) {
            if (pixels) stbi_image_free(pixels);
            continue;   // a decode failure skips this one icon; it is simply absent from g_bySlug
        }
        MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                          width:static_cast<NSUInteger>(w)
                                                                                         height:static_cast<NSUInteger>(h)
                                                                                      mipmapped:NO];
        desc.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> tex = [device newTextureWithDescriptor:desc];
        if (!tex) { stbi_image_free(pixels); continue; }
        [tex replaceRegion:MTLRegionMake2D(0, 0, static_cast<NSUInteger>(w), static_cast<NSUInteger>(h))
                mipmapLevel:0
                  withBytes:pixels
                bytesPerRow:static_cast<NSUInteger>(w) * 4];
        stbi_image_free(pixels);
        [g_retain addObject:tex];
        g_bySlug[e.slug] = static_cast<uintptr_t>(reinterpret_cast<intptr_t>((__bridge void*)tex));
    }
    g_loaded = true;
}

uintptr_t Get(const std::string& slug) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto it = g_bySlug.find(slug);
    return it == g_bySlug.end() ? 0 : it->second;
}

} // namespace hero_icons
