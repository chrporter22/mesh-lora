#pragma once

// RADIO_SILENT gates every code path that can energize the SX1262 radio.
//
// Phase 1 bring-up runs without the HAT powered (or with it powered but no
// AT+SEND issued). The build default is RADIO_SILENT=1 so a flashed Pico
// can never key the radio by accident. Production builds pass
// -DRADIO_SILENT=0 via CMake (see firmware/*/CMakeLists.txt).
//
// Sites that must be guarded:
//   - AT+SEND in firmware/pico-tx (not yet written; will be guarded from day 1)
//   - HAT UART bring-up in firmware/pico-tx (skipped when silent, so the
//     firmware can't even talk to the STM32WLE5)
//   - Anything else in either tree that would otherwise put energy on the air

#ifndef RADIO_SILENT
#define RADIO_SILENT 1
#endif
