#pragma once

#include <cstdint>
#include <string>

namespace radio {

// Service identity — emitted in every NDJSON log line as `service=radio`.
inline constexpr const char *kServiceName = "radio";

// Default Unix-socket path for handing parsed packets to apps/gateway.
inline constexpr const char *kDefaultGatewaySocket = "/run/mesh-lora/radio.sock";

// Default UART device for the Pi-side SX1262 HAT.
// On Pi 5, /dev/ttyAMA0 is the SoC UART0 after `dtparam=krnbt=off`
// (PRD §11 R3).
inline constexpr const char *kDefaultHatUart = "/dev/ttyAMA0";
inline constexpr uint32_t kDefaultHatBaud = 115200;

// PRD §5: P1 ships with channel 0 only. Channels 1–7 are Vault + reflash.
inline constexpr uint8_t kDefaultChannel = 0;

// PRD §5: sub-band 1, SF7/125 kHz default.
inline constexpr uint8_t kDefaultSpreadingFactor = 7;
inline constexpr uint32_t kDefaultBandwidthHz = 125000;

// Placeholder addresses. Real values come from Vault / build-time config.
inline constexpr uint32_t kGatewayAddress = 0x00000002UL;
inline constexpr uint32_t kPicoAddress    = 0x00000001UL;

struct Config {
    std::string hat_uart       = kDefaultHatUart;
    uint32_t    hat_baud       = kDefaultHatBaud;
    std::string gateway_socket = kDefaultGatewaySocket;
    uint8_t     channel        = kDefaultChannel;
};

}  // namespace radio
