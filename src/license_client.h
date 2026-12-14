// Online license check for the overlay. Every function must be called on the main thread.
#pragma once
#include <string>

namespace licclient {

void Start();                              // load device id and saved key, check a saved key
void Tick();                               // once per frame: periodic re-check / retry
void Activate(const std::string& key);     // the key the user typed
void Logout();                             // lock and forget the saved key
bool Unlocked();
bool Busy();
const std::string& DeviceId();
std::string StatusText();
std::string TimeLeftText();                // empty while locked

} // namespace licclient
