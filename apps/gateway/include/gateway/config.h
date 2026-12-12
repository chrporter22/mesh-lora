#pragma once

#include <cstdint>
#include <string>

namespace gateway {

inline constexpr const char *kServiceName = "gateway";

// Listen port. Caddy terminates TLS on 443 and reverse-proxies 443→8080
// internally (PRD §4 networking).
inline constexpr uint16_t kDefaultPort = 8080;

// Default Unix socket to read envelopes from apps/radio.
inline constexpr const char *kDefaultRadioSocket = "/run/mesh-lora/radio.sock";

// Postgres NOTIFY channels to subscribe to.
inline constexpr const char *kNotifyChannelPackets      = "packets";
inline constexpr const char *kNotifyChannelDriftScores  = "drift_scores";
inline constexpr const char *kNotifyChannelModelArtifacts = "model_artifacts";
inline constexpr const char *kNotifyChannelIncidents    = "incidents";   // P3
inline constexpr const char *kNotifyChannelNotifications = "notifications"; // P3

struct Config {
    uint16_t    port          = kDefaultPort;
    std::string radio_socket  = kDefaultRadioSocket;
};

}  // namespace gateway
