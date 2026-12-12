// TS mirror of contract/envelope.h. Hand-maintained; no codegen.
// When the canonical C++ changes, mirror here.

export type PacketView = {
  packet_id: number;
  received_at_ms: number;
  source_addr: number;
  dest_addr: number;
  channel_idx: number;
  rssi: number;
  snr: number;
  freq_hz: number;
  spreading_factor: number;
  bandwidth_hz: number;
  coding_rate: number;
  airtime_ms: number;
  crc_ok: boolean;
  decrypted_ok: boolean;
  payload_json: string;
};

export type DriftScoreView = {
  packet_id: number;
  received_at_ms: number;
  t2_statistic: number;
  p_value: number;
  drift_label: 'normal' | 'drift_90' | 'drift_95' | 'drift_99';
  risk_score: number;
  latency_ms: number;
  model_version: string;
};

export type BacktestProgressData = {
  fold: number;
  total: number;
  metrics_json: string;        // dashboard parses
};

export type BacktestDoneData = {
  run_id: string;
};

export type ModelPromotedData = {
  version: string;
};

export type IncidentView = {
  incident_id: number;
  incident_uuid: string;
  created_at_ms: number;
  event_type: string;
  severity: string;
  status: string;
  channel_idx?: number;
  packet_id?: number;
  drift_score_id?: number;
  model_version?: string;
  context_json: string;
  ai_summary: string;
};

export type NotificationView = {
  notification_id: number;
  incident_id?: number;
  created_at_ms: number;
  channel: 'telegram';
  recipient_id: string;
  severity: string;
  message: string;
  delivery_status: string;
  attempts: number;
  last_attempt_at_ms?: number;
  delivered_at_ms?: number;
};

export type Envelope =
  | { t: 'packet';            data: PacketView }
  | { t: 'drift';             data: DriftScoreView }
  | { t: 'backtest_progress'; data: BacktestProgressData }
  | { t: 'backtest_done';     data: BacktestDoneData }
  | { t: 'model_promoted';    data: ModelPromotedData }
  | { t: 'incident';          data: IncidentView }
  | { t: 'notification';      data: NotificationView };
