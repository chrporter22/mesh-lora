#include "lora_psk.h"
#include <string.h>

// LORA_PSK is defined in the auto-generated source file that CMake writes
// from firmware/lora_psk.cmake. We just declare it here so the placeholder
// check compiles.

extern const uint8_t LORA_PSK[32];

bool lora_psk_is_placeholder(void) {
    for (size_t i = 0; i < 32; i++) {
        if (LORA_PSK[i] != 0) return false;
    }
    return true;
}
