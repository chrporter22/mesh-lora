#include "envelope.h"

namespace contract {

const char* envelope_kind_to_string(Envelope::Kind k) {
    switch (k) {
        case Envelope::Kind::PACKET:            return "packet";
        case Envelope::Kind::DRIFT:             return "drift";
        case Envelope::Kind::BACKTEST_PROGRESS: return "backtest_progress";
        case Envelope::Kind::BACKTEST_DONE:     return "backtest_done";
        case Envelope::Kind::MODEL_PROMOTED:    return "model_promoted";
        case Envelope::Kind::INCIDENT:          return "incident";
        case Envelope::Kind::NOTIFICATION:      return "notification";
    }
    return "packet";
}

Envelope::Kind envelope_kind_from_string(const std::string& s) {
    if (s == "packet")             return Envelope::Kind::PACKET;
    if (s == "drift")              return Envelope::Kind::DRIFT;
    if (s == "backtest_progress")  return Envelope::Kind::BACKTEST_PROGRESS;
    if (s == "backtest_done")      return Envelope::Kind::BACKTEST_DONE;
    if (s == "model_promoted")     return Envelope::Kind::MODEL_PROMOTED;
    if (s == "incident")           return Envelope::Kind::INCIDENT;
    if (s == "notification")       return Envelope::Kind::NOTIFICATION;
    return Envelope::Kind::PACKET;
}

}  // namespace contract
