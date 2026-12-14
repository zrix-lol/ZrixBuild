// Written by server/cloudflare/setup.mjs. Public values only: the private key stays in server/cloudflare/secrets/.
// OBF() (src/obfus.h) XOR-encodes these at compile time so a `strings` pass over the shipped dylib does not show them in plain text.
#pragma once
#include "obfus.h"
#define REZ_LICENSE_URL OBF("https://rez-license.rezkeyactivation.workers.dev/api")
#define REZ_LICENSE_PUBKEY_HEX OBF("04bf702f32f552bd20184288502d2e2d3a2c1c54910a82a03655e4d5ec3c7310a6c105811c94b789d618012a76aa486045a26a147ad3cd39056861fad3ff712f65")
