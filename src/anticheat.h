// Stealth layer API (implemented in anticheat.mm). Call AcInit() once from the dylib entry
// (main.mm) before anything else; AcStatus() is a one-line state for the diagnostics page.
#pragma once
#include <string>

void AcInit();
std::string AcStatus();
// Sticky once true: a loaded image or DYLD_INSERT_LIBRARIES entry matched the same evasion list used for the
// game's own jailbreak file checks (stealth_logic.h), which also covers Frida/Cycript/Substrate/libhooker
// names. Best effort: a tool that is injected without a matching image name or env var is not covered.
bool AcInstrumentationSuspected();
