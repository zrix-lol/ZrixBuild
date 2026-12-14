// Stealth layer for the overlay. Best effort, UNVERIFIED on a device: the comments describe what this
// code does, not what a particular anti-cheat build checks.
//
// 1. dyld: this image's entry in dyld_all_image_infos gets the host app's executable path, its UUID
//    entry is zeroed, and _dyld_get_image_name / _dyld_get_image_header / dladdr / proc_regionfilename
//    report the app for this image. dyld rebuilds that array when a new image is loaded, so the patch
//    is re-applied by a watchdog and the name lookups filter the real path themselves.
// 2. Files: access / stat / lstat / fopen / open / openat / dlopen refuse the jailbreak paths listed in
//    stealth_logic.h; NSFileManager answers NO for the same paths.
// 3. ptrace(PT_DENY_ATTACH) is swallowed; sysctl(KERN_PROC_PID) never reports P_TRACED.
// 4. The game's Hades.* telemetry methods are replaced by block IMPs. No category methods are added,
//    so the runtime carries no hook_* selectors that a class dump could find.
//
// Limits: fishhook only rewrites Mach-O symbol pointers, so a caller that resolves these functions with
// dlsym (or lives in the dyld shared cache) is not covered. This dylib's own Mach-O header
// (LC_ID_DYLIB), its ObjC class names and its bundle files still identify it.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <sys/proc.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>
#include <uuid/uuid.h>

#include <mach/mach.h>
#include <mach/vm_map.h>
#include <mach/vm_region.h>
#include <mach-o/dyld.h>
#include <mach-o/dyld_images.h>
#include <mach-o/loader.h>

#include "anticheat.h"
#include "breadcrumb.h"
#include "fishhook.h"
#include "stealth_logic.h"
#include "obfus.h"

namespace {

constexpr const char* kSelfTag = "MLBBEsp";   // file name of this dylib, used to recognise its dyld entry
constexpr uint32_t kWatchdogMs = 2000;
constexpr int kGameHookRetries = 120;         // 0.5 s apart: about one minute after launch

uint64_t    g_selfHeader = 0;                 // Mach-O header of this image
uint64_t    g_selfStart = 0, g_selfEnd = 0;   // address range of this image (for proc_regionfilename)
char        g_disguise[PATH_MAX] = {};
const char* g_disguisePtr = nullptr;
bool        g_hiddenPath = false, g_uuidZeroed = false, g_initDone = false;
char        g_lastError[96] = {};

int  g_cHooks = 0;
bool g_gameHookDone[11] = {};
bool g_classesSeen = false;
bool g_instrumentationSuspected = false;   // sticky: sampled periodically, never cleared once set

// Originals are resolved with dlsym BEFORE any rebinding. A lazy symbol pointer still holds the
// stub-binder trampoline, and calling that as the function would jump into dyld with the wrong stack.
int   (*orig_access)(const char*, int) = nullptr;
int   (*orig_stat)(const char*, struct stat*) = nullptr;
int   (*orig_lstat)(const char*, struct stat*) = nullptr;
FILE* (*orig_fopen)(const char*, const char*) = nullptr;
int   (*orig_open)(const char*, int, ...) = nullptr;
int   (*orig_openat)(int, const char*, int, ...) = nullptr;
void* (*orig_dlopen)(const char*, int) = nullptr;
int   (*orig_ptrace)(int, pid_t, caddr_t, int) = nullptr;
int   (*orig_sysctl)(int*, u_int, void*, size_t*, void*, size_t) = nullptr;
int   (*orig_dladdr)(const void*, Dl_info*) = nullptr;
const char* (*orig_image_name)(uint32_t) = nullptr;
const struct mach_header* (*orig_image_header)(uint32_t) = nullptr;
int   (*orig_regionfilename)(int, uint64_t, void*, uint32_t) = nullptr;

BOOL (*orig_fileExists)(id, SEL, NSString*) = nullptr;
BOOL (*orig_fileExistsDir)(id, SEL, NSString*, BOOL*) = nullptr;

void SetError(const char* text) {
    std::strncpy(g_lastError, text ? text : "", sizeof g_lastError - 1);
    g_lastError[sizeof g_lastError - 1] = 0;
}

struct dyld_all_image_infos* AllImageInfos() {
    static struct dyld_all_image_infos* (*fn)(void);
    if (!fn) fn = reinterpret_cast<struct dyld_all_image_infos* (*)(void)>(dlsym(RTLD_DEFAULT, "_dyld_get_all_image_infos"));
    return fn ? fn() : nullptr;
}

// Writes to memory that is normally read-only (dyld's image list, __DATA_CONST): ask the kernel for
// write access on the covering pages, copy, then put the original protection back.
bool PatchMemory(void* dst, const void* src, size_t len) {
    if (!dst || !src || len == 0) return false;
    vm_size_t page = 0;
    if (host_page_size(mach_host_self(), &page) != KERN_SUCCESS || page == 0) page = 0x4000;
    const vm_address_t start = reinterpret_cast<vm_address_t>(dst) & ~(static_cast<vm_address_t>(page) - 1);
    const vm_address_t end = (reinterpret_cast<vm_address_t>(dst) + len + page - 1) & ~(static_cast<vm_address_t>(page) - 1);

    vm_address_t region = start;
    vm_size_t regionSize = 0;
    vm_region_basic_info_data_64_t info = {};
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    const bool haveProt = vm_region_64(mach_task_self(), &region, &regionSize, VM_REGION_BASIC_INFO_64,
                                       reinterpret_cast<vm_region_info_t>(&info), &count, &object) == KERN_SUCCESS;
    if (object != MACH_PORT_NULL) mach_port_deallocate(mach_task_self(), object);
    const vm_prot_t restore = haveProt ? info.protection : (VM_PROT_READ | VM_PROT_WRITE);

    if (vm_protect(mach_task_self(), start, end - start, false, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY) != KERN_SUCCESS)
        return false;
    std::memcpy(dst, src, len);
    vm_protect(mach_task_self(), start, end - start, false, restore);
    return true;
}

void ResolveOriginals() {
    orig_access = reinterpret_cast<int (*)(const char*, int)>(dlsym(RTLD_DEFAULT, "access"));
    orig_stat = reinterpret_cast<int (*)(const char*, struct stat*)>(dlsym(RTLD_DEFAULT, "stat"));
    orig_lstat = reinterpret_cast<int (*)(const char*, struct stat*)>(dlsym(RTLD_DEFAULT, "lstat"));
    orig_fopen = reinterpret_cast<FILE* (*)(const char*, const char*)>(dlsym(RTLD_DEFAULT, "fopen"));
    orig_open = reinterpret_cast<int (*)(const char*, int, ...)>(dlsym(RTLD_DEFAULT, "open"));
    orig_openat = reinterpret_cast<int (*)(int, const char*, int, ...)>(dlsym(RTLD_DEFAULT, "openat"));
    orig_dlopen = reinterpret_cast<void* (*)(const char*, int)>(dlsym(RTLD_DEFAULT, "dlopen"));
    orig_ptrace = reinterpret_cast<int (*)(int, pid_t, caddr_t, int)>(dlsym(RTLD_DEFAULT, "ptrace"));
    orig_sysctl = reinterpret_cast<int (*)(int*, u_int, void*, size_t*, void*, size_t)>(dlsym(RTLD_DEFAULT, "sysctl"));
    orig_dladdr = reinterpret_cast<int (*)(const void*, Dl_info*)>(dlsym(RTLD_DEFAULT, "dladdr"));
    orig_image_name = reinterpret_cast<const char* (*)(uint32_t)>(dlsym(RTLD_DEFAULT, "_dyld_get_image_name"));
    orig_image_header = reinterpret_cast<const struct mach_header* (*)(uint32_t)>(dlsym(RTLD_DEFAULT, "_dyld_get_image_header"));
    orig_regionfilename = reinterpret_cast<int (*)(int, uint64_t, void*, uint32_t)>(dlsym(RTLD_DEFAULT, "proc_regionfilename"));
}

// Own Mach-O header and address range, from dladdr on a function of this file (before any hook exists).
void ResolveSelf() {
    if (g_selfHeader) return;
    if (!orig_dladdr) { SetError("dladdr unavailable"); return; }
    Dl_info di = {};
    if (!orig_dladdr(reinterpret_cast<const void*>(&ResolveSelf), &di) || !di.dli_fbase) { SetError("own image not found"); return; }
    g_selfHeader = reinterpret_cast<uint64_t>(di.dli_fbase);

    // header address = slide + __TEXT.vmaddr; the segment walk below needs that slide, not dyld's API.
    const mach_header_64* mh = reinterpret_cast<const mach_header_64*>(g_selfHeader);
    uint64_t textVmaddr = 0;
    {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(mh) + sizeof(mach_header_64);
        for (uint32_t i = 0; i < mh->ncmds; ++i) {
            const load_command* lc = reinterpret_cast<const load_command*>(p);
            if (lc->cmdsize < sizeof(load_command)) break;
            if (lc->cmd == LC_SEGMENT_64 && std::strcmp(reinterpret_cast<const segment_command_64*>(lc)->segname, SEG_TEXT) == 0)
                textVmaddr = reinterpret_cast<const segment_command_64*>(lc)->vmaddr;
            p += lc->cmdsize;
        }
    }
    const uint64_t slide = g_selfHeader - textVmaddr;

    uint64_t lo = UINT64_MAX, hi = 0;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(mh) + sizeof(mach_header_64);
    for (uint32_t i = 0; i < mh->ncmds; ++i) {
        const load_command* lc = reinterpret_cast<const load_command*>(p);
        if (lc->cmdsize < sizeof(load_command)) break;
        if (lc->cmd == LC_SEGMENT_64) {
            const segment_command_64* seg = reinterpret_cast<const segment_command_64*>(lc);
            if (std::strcmp(seg->segname, SEG_PAGEZERO) != 0 && seg->vmsize != 0) {
                const uint64_t a = slide + seg->vmaddr;
                lo = std::min(lo, a);
                hi = std::max(hi, a + seg->vmsize);
            }
        }
        p += lc->cmdsize;
    }
    if (lo < hi) { g_selfStart = lo; g_selfEnd = hi; }
}

// Replaces this image's path in dyld's list (and its UUID) with the host app's.
// Safe to call repeatedly: when the slot already points at our string it does nothing.
bool HideDylibFromDyld() {
    if (!g_selfHeader) return false;
    struct dyld_all_image_infos* infos = AllImageInfos();
    if (!infos) { SetError("dyld info unavailable"); return false; }
    const struct dyld_image_info* arr = infos->infoArray;
    if (!arr) { SetError("dyld image array busy"); return false; }   // dyld is rebuilding it; the watchdog retries

    if (!g_disguisePtr) {
        NSString* exe = NSBundle.mainBundle.executablePath;
        if (exe && exe.fileSystemRepresentation) {
            std::strncpy(g_disguise, exe.fileSystemRepresentation, sizeof g_disguise - 1);
            g_disguise[sizeof g_disguise - 1] = 0;
            g_disguisePtr = g_disguise;
        } else {
            g_disguisePtr = "/usr/lib/libSystem.B.dylib";
        }
    }

    uint32_t index = UINT32_MAX;
    for (uint32_t i = 0; i < infos->infoArrayCount; ++i)
        if (reinterpret_cast<uint64_t>(arr[i].imageLoadAddress) == g_selfHeader) { index = i; break; }
    if (index == UINT32_MAX)
        for (uint32_t i = 0; i < infos->infoArrayCount; ++i)
            if (arr[i].imageFilePath && std::strstr(arr[i].imageFilePath, kSelfTag)) { index = i; break; }
    if (index == UINT32_MAX) { SetError("not in the dyld image list"); return false; }
    // dyld swaps the array pointer when it grows; patching the old copy would write into freed memory.
    if (infos->infoArray != arr) { SetError("dyld array changed"); return false; }

    if (arr[index].imageFilePath != g_disguisePtr) {
        const char* disguise = g_disguisePtr;
        if (PatchMemory(const_cast<const char**>(&arr[index].imageFilePath), &disguise, sizeof disguise)) g_hiddenPath = true;
        else SetError("dyld image list is not writable");
    }

    if (infos->uuidArray) {
        for (uintptr_t i = 0; i < infos->uuidArrayCount; ++i) {
            if (reinterpret_cast<uint64_t>(infos->uuidArray[i].imageLoadAddress) != g_selfHeader) continue;
            uuid_t zero = {};
            if (PatchMemory(const_cast<unsigned char*>(infos->uuidArray[i].imageUUID), zero, sizeof zero)) g_uuidZeroed = true;
            break;
        }
    }
    return g_hiddenPath;
}

// ---- dyld / libproc lookups: a rebuilt array (or a caller reading the array itself) still gets the app path ----
const char* my_image_name(uint32_t index) {
    const char* name = orig_image_name ? orig_image_name(index) : nullptr;
    if (name && g_disguisePtr && std::strstr(name, kSelfTag)) return g_disguisePtr;
    return name;
}

const struct mach_header* my_image_header(uint32_t index) {
    const struct mach_header* header = orig_image_header ? orig_image_header(index) : nullptr;
    if (header && g_selfHeader && reinterpret_cast<uint64_t>(header) == g_selfHeader && orig_image_header)
        return orig_image_header(0);   // this image is reported as the main executable
    return header;
}

int my_dladdr(const void* addr, Dl_info* info) {
    const int result = orig_dladdr ? orig_dladdr(addr, info) : 0;
    if (result && info && info->dli_fbase && reinterpret_cast<uint64_t>(info->dli_fbase) == g_selfHeader) {
        if (g_disguisePtr) info->dli_fname = g_disguisePtr;
        info->dli_sname = nullptr;
        info->dli_saddr = nullptr;
    }
    return result;
}

int my_regionfilename(int pid, uint64_t address, void* buffer, uint32_t buffersize) {
    if (address >= g_selfStart && address < g_selfEnd) {
        if (buffer && buffersize) static_cast<char*>(buffer)[0] = 0;
        return 0;
    }
    return orig_regionfilename ? orig_regionfilename(pid, address, buffer, buffersize) : 0;
}

// ---- file / process hooks -------------------------------------------------------------------
int my_access(const char* path, int mode) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return -1; }
    return orig_access ? orig_access(path, mode) : -1;
}

int my_stat(const char* path, struct stat* buf) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return -1; }
    return orig_stat ? orig_stat(path, buf) : -1;
}

int my_lstat(const char* path, struct stat* buf) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return -1; }
    return orig_lstat ? orig_lstat(path, buf) : -1;
}

FILE* my_fopen(const char* path, const char* mode) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return nullptr; }
    return orig_fopen ? orig_fopen(path, mode) : nullptr;
}

int my_open(const char* path, int flags, ...) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return -1; }
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = static_cast<mode_t>(va_arg(ap, int));   // mode_t is promoted to int in varargs
        va_end(ap);
    }
    return orig_open ? orig_open(path, flags, mode) : -1;
}

int my_openat(int fd, const char* path, int flags, ...) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return -1; }
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = static_cast<mode_t>(va_arg(ap, int));
        va_end(ap);
    }
    return orig_openat ? orig_openat(fd, path, flags, mode) : -1;
}

void* my_dlopen(const char* path, int mode) {
    if (ac::PathBlacklisted(path)) { errno = ENOENT; return nullptr; }
    return orig_dlopen ? orig_dlopen(path, mode) : nullptr;
}

int my_ptrace(int request, pid_t pid, caddr_t addr, int data) {
    if (request == 31) return 0;   // PT_DENY_ATTACH
    return orig_ptrace ? orig_ptrace(request, pid, addr, data) : -1;
}

// Only strips P_TRACED from a complete kinfo_proc: the old version wrote through whatever buffer the
// caller passed, which is an out-of-bounds write for a short or differently sized request.
int my_sysctl(int* name, u_int namelen, void* oldp, size_t* oldlenp, void* newp, size_t newlen) {
    const int result = orig_sysctl ? orig_sysctl(name, namelen, oldp, oldlenp, newp, newlen) : -1;
    if (result == 0 && oldp && oldlenp && name && namelen >= 4 && name[0] == CTL_KERN && name[1] == KERN_PROC &&
        name[2] == KERN_PROC_PID && *oldlenp == sizeof(struct kinfo_proc))
        reinterpret_cast<struct kinfo_proc*>(oldp)->kp_proc.p_flag &= ~P_TRACED;
    return result;
}

// ---- Objective-C ---------------------------------------------------------------------------
// Adds the replacement on `cls` when the implementation is inherited, otherwise replaces the class's
// own. Returns false when the selector does not exist (the caller retries later).
bool ReplaceInstanceMethod(Class cls, SEL sel, IMP replacement) {
    Method method = class_getInstanceMethod(cls, sel);
    if (!method) return false;
    const char* types = method_getTypeEncoding(method);
    if (class_addMethod(cls, sel, replacement, types)) return true;   // inherited: adding leaves the superclass alone
    method_setImplementation(method, replacement);
    return true;
}

void InstallFileHooks() {
    Class fileManager = objc_getClass("NSFileManager");
    if (!fileManager) return;
    Method exists = class_getInstanceMethod(fileManager, @selector(fileExistsAtPath:));
    Method existsDir = class_getInstanceMethod(fileManager, @selector(fileExistsAtPath:isDirectory:));
    if (exists) orig_fileExists = reinterpret_cast<BOOL (*)(id, SEL, NSString*)>(method_getImplementation(exists));
    if (existsDir) orig_fileExistsDir = reinterpret_cast<BOOL (*)(id, SEL, NSString*, BOOL*)>(method_getImplementation(existsDir));
    if (exists) {
        IMP imp = imp_implementationWithBlock(^BOOL(id self, NSString* path) {
            if (path && ac::PathBlacklisted(path.UTF8String)) return NO;
            return orig_fileExists ? orig_fileExists(self, @selector(fileExistsAtPath:), path) : NO;
        });
        ReplaceInstanceMethod(fileManager, @selector(fileExistsAtPath:), imp);
    }
    if (existsDir) {
        IMP imp = imp_implementationWithBlock(^BOOL(id self, NSString* path, BOOL* isDir) {
            if (path && ac::PathBlacklisted(path.UTF8String)) {
                if (isDir) *isDir = NO;
                return NO;
            }
            return orig_fileExistsDir ? orig_fileExistsDir(self, @selector(fileExistsAtPath:isDirectory:), path, isDir) : NO;
        });
        ReplaceInstanceMethod(fileManager, @selector(fileExistsAtPath:isDirectory:), imp);
    }
}

struct GameHook { const char* cls; const char* sel; bool boolean; };
const GameHook kGameHooks[] = {
    {"Hades.TGRPService", "Heartbeat", false},
    {"Hades.TGRPService", "ReportCheatAfkReportData:", false},
    {"Hades.TGRPService", "ReportDamageValidationData:", false},
    {"Hades.TGRPService", "ReportShowEntityReportData:", false},
    {"Hades.TGRPService", "SendMiniMapSignReport:", false},
    {"Hades.TGRPService", "SendReportWhenBattleEnd:", false},
    {"Hades.TGRPService", "Report_battle_input_behavior:", false},
    {"Hades.TGRPService", "Report_battleenddata_kickout:", false},
    {"Hades.TGRPService", "ReportCompliancePlan:", false},
    {"Hades.TGRPService", "checkOfflineHook", true},
    {"Hades.TgrpLoom", "OnSignReportData:", false},
};
constexpr size_t kGameHookCount = sizeof kGameHooks / sizeof kGameHooks[0];

// Installs the no-op overrides whose class and method are registered right now. True when all are in.
bool InstallGameHooks() {
    for (size_t i = 0; i < kGameHookCount; ++i) {
        if (g_gameHookDone[i]) continue;
        Class cls = objc_getClass(kGameHooks[i].cls);
        if (!cls) continue;
        g_classesSeen = true;
        const SEL sel = sel_registerName(kGameHooks[i].sel);
        if (!class_getInstanceMethod(cls, sel)) continue;   // not added yet; a retry picks it up
        IMP imp = kGameHooks[i].boolean
            ? imp_implementationWithBlock(^BOOL(__unused id self) { return NO; })
            : imp_implementationWithBlock(^(__unused id self, __unused id arg) {});
        if (ReplaceInstanceMethod(cls, sel, imp)) g_gameHookDone[i] = true;
    }
    bool all = true;
    for (size_t i = 0; i < kGameHookCount; ++i) if (!g_gameHookDone[i]) all = false;
    return all;
}

void ScheduleGameHookRetry(int attempt) {
    if (attempt > kGameHookRetries) return;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(0.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (!InstallGameHooks()) ScheduleGameHookRetry(attempt + 1);
    });
}

// Loaded-image and env-var scan for runtime instrumentation. Reuses the same evasion list the file hooks use
// (stealth_logic.h): a tool that is injected as a named dylib (FridaGadget.dylib, a Cycript/Substrate agent, ...)
// or via DYLD_INSERT_LIBRARIES shows up here even though it never touches the filesystem path checks.
// Limits: a tool injected under an unrelated name, or attached without an image/env-var footprint at all
// (for example over a debug port with no dylib load), is not covered by this scan.
// Only flag active reverse-engineering / instrumentation agents, NOT the jailbreak environment itself
// (var/jb, ellekit, dopamine, substrate, etc.), since this tweak is legitimately installed as a .deb there.
void ScanForInstrumentation() {
    if (g_instrumentationSuspected) return;   // sticky: no need to keep sampling once it fired
    static const std::vector<std::string> kAgentPatterns = {
        OBF("frida"), OBF("cycript"), OBF("objection"), OBF("reveal"), OBF("flex3"),
    };
    const char* inserted = getenv("DYLD_INSERT_LIBRARIES");
    if (inserted) {
        for (const std::string& pat : kAgentPatterns)
            if (ac::ContainsNoCase(inserted, pat.c_str())) { g_instrumentationSuspected = true; return; }
    }
    const uint32_t count = _dyld_image_count();
    for (uint32_t i = 0; i < count; ++i) {
        const char* name = orig_image_name ? orig_image_name(i) : _dyld_get_image_name(i);
        if (!name) continue;
        for (const std::string& pat : kAgentPatterns)
            if (ac::ContainsNoCase(name, pat.c_str())) { g_instrumentationSuspected = true; return; }
    }
}

void ScheduleWatchdog() {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(kWatchdogMs) * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        HideDylibFromDyld();
        ScanForInstrumentation();
        ScheduleWatchdog();
    });
}

void ApplyCRebinds() {
    rebinding rb[16] = {};
    size_t n = 0;
    auto add = [&](const char* name, void* replacement, bool present) {
        if (!present) return;
        rb[n].name = name;
        rb[n].replacement = replacement;
        rb[n].replaced = nullptr;
        ++n;
    };
    add("access", reinterpret_cast<void*>(&my_access), orig_access != nullptr);
    add("stat", reinterpret_cast<void*>(&my_stat), orig_stat != nullptr);
    add("lstat", reinterpret_cast<void*>(&my_lstat), orig_lstat != nullptr);
    add("fopen", reinterpret_cast<void*>(&my_fopen), orig_fopen != nullptr);
    add("open", reinterpret_cast<void*>(&my_open), orig_open != nullptr);
    add("openat", reinterpret_cast<void*>(&my_openat), orig_openat != nullptr);
    add("dlopen", reinterpret_cast<void*>(&my_dlopen), orig_dlopen != nullptr);
    add("ptrace", reinterpret_cast<void*>(&my_ptrace), orig_ptrace != nullptr);
    add("sysctl", reinterpret_cast<void*>(&my_sysctl), orig_sysctl != nullptr);
    add("dladdr", reinterpret_cast<void*>(&my_dladdr), orig_dladdr != nullptr);
    add("_dyld_get_image_name", reinterpret_cast<void*>(&my_image_name), orig_image_name != nullptr);
    add("proc_regionfilename", reinterpret_cast<void*>(&my_regionfilename), orig_regionfilename != nullptr);
    if (n) rebind_symbols(rb, n);
    g_cHooks = static_cast<int>(n);
}

// The header lookup is rebound separately: while rebind_symbols walks the image list it calls this
// function, and a hook installed in the middle of that walk would hide this image from itself.
void ApplyHeaderRebind() {
    if (!orig_image_header) return;
    rebinding rb = {"_dyld_get_image_header", reinterpret_cast<void*>(&my_image_header), nullptr};
    rebind_symbols(&rb, 1);
}

} // namespace

void AcInit() {
    if (g_initDone) return;
    g_initDone = true;
    @autoreleasepool {
        ResolveOriginals();
        ResolveSelf();
        HideDylibFromDyld();
        InstallFileHooks();
        ApplyCRebinds();
        ApplyHeaderRebind();
        if (!InstallGameHooks()) ScheduleGameHookRetry(1);
        ScanForInstrumentation();
        ScheduleWatchdog();
        Breadcrumb("stealth: %s", AcStatus().c_str());
    }
}

std::string AcStatus() {
    int installed = 0;
    for (size_t i = 0; i < kGameHookCount; ++i) if (g_gameHookDone[i]) ++installed;
    char b[260];
    std::snprintf(b, sizeof b, "dyld %s, uuid %s, C hooks %d, game %d/%zu%s%s%s%s", g_hiddenPath ? "renamed" : "visible",
                  g_uuidZeroed ? "zero" : "-", g_cHooks, installed, kGameHookCount,
                  g_classesSeen ? "" : " (game classes not seen)", g_lastError[0] ? ", last: " : "", g_lastError,
                  g_instrumentationSuspected ? ", INSTRUMENTATION SUSPECTED" : "");
    return b;
}

bool AcInstrumentationSuspected() { return g_instrumentationSuspected; }
