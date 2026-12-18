#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>

// Canonical Envelope union shared between apps/gateway (sender), apps/web
// (REST caller of /api endpoints, where applicable), and apps/web-frontend
// via the TS mirror at contract/web/envelope.ts (PRD §4 shared-code
// organization: contract/ is header-only types).
//
// PRD §8 WebSocket protocol: each envelope is one of:
//   { t: 'packet';            data: PacketView }
//   { t: 'drift';             data: DriftScoreView }
//   { t: 'backtest_progress'; data: { fold, total, metrics } }
//   { t: 'backtest_done';     data: { run_id } }
//   { t: 'model_promoted';    data: { version } }
//
// PRD §10 Phase 3 adds:
//   { t: 'incident';          data: IncidentView }
//   { t: 'notification';      data: NotificationView }
//
// The C++ side models this as a single struct with a `kind` discriminator
// and one member per payload variant. All members are present so a single
// Envelope can carry any of the seven wire shapes; only `kind` says which
// member is meaningful. Wire encoding uses `to_json` / `from_json`
// (nlohmann/json or hand-rolled) so the JSON wire format matches the TS
// shape exactly.

namespace contract {

struct PacketView {
    int64_t     packet_id;
    int64_t     received_at_ms;        // unix epoch ms
    uint32_t    source_addr;
    uint32_t    dest_addr;
    uint8_t     channel_idx;
    int32_t     rssi;                  // dBm, may be negative
    float       snr;                   // dB
    float       freq_hz;
    uint8_t     spreading_factor;
    uint32_t    bandwidth_hz;
    float       coding_rate;
    float       airtime_ms;
    bool        crc_ok;
    bool        decrypted_ok;
    std::string payload_json;          // already-decoded sensor payload
};

struct DriftScoreView {
    int64_t  packet_id;
    int64_t  received_at_ms;
    float    t2_statistic;
    float    p_value;
    std::string drift_label;           // "normal" | "drift_90" | "drift_95" | "drift_99"
    float    risk_score;
    float    latency_ms;
    std::string model_version;
};

struct BacktestProgressData {
    int32_t fold;
    int32_t total;
    // Metrics intentionally kept as a JSON string here; the dashboard
    // parses it into a typed shape. Keeping the wire-level escape avoids
    // dragging every metric field into this header.
    std::string metrics_json;
};

struct BacktestDoneData {
    std::string run_id;
};

struct ModelPromotedData {
    std::string version;
};

struct IncidentView {
    int64_t     incident_id;
    std::string incident_uuid;
    int64_t     created_at_ms;
    std::string event_type;
    std::string severity;
    std::string status;
    std::optional<uint8_t>   channel_idx;
    std::optional<int64_t>   packet_id;
    std::optional<int64_t>   drift_score_id;
    std::optional<std::string> model_version;
    std::string context_json;          // see PRD §10.6
    std::string ai_summary;            // may be the deterministic fallback
};

struct NotificationView {
    int64_t     notification_id;
    std::optional<int64_t> incident_id;
    int64_t     created_at_ms;
    std::string channel;               // "telegram"
    std::string recipient_id;
    std::string severity;
    std::string message;
    std::string delivery_status;
    int32_t     attempts;
    std::optional<int64_t> last_attempt_at_ms;
    std::optional<int64_t> delivered_at_ms;
};

// The Envelope itself.
struct Envelope {
    enum class Kind {
        PACKET,
        DRIFT,
        BACKTEST_PROGRESS,
        BACKTEST_DONE,
        MODEL_PROMOTED,
        INCIDENT,            // P3
        NOTIFICATION,        // P3
    };

    Kind         kind = Kind::PACKET;
    PacketView              packet;
    DriftScoreView          drift;
    BacktestProgressData    backtest_progress;
    BacktestDoneData        backtest_done;
    ModelPromotedData       model_promoted;
    IncidentView            incident;     // P3
    NotificationView        notification; // P3
};

const char* envelope_kind_to_string(Envelope::Kind k);
Envelope::Kind envelope_kind_from_string(const std::string& s);

}  // namespace contract
