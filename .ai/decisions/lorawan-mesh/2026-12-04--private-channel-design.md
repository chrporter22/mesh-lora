# Decision — private channel design for Phase 1

- **Date:** 2026-12-04
- **Decided by:** user (request: "I need to create my private channel to transmit")
- **Topic:** lorawan-mesh

## Decision: adopt PRD §5 default — sync word `0x4D` + 8 Vault-stored PSKs; P1 uses channel 0

PRD §5 already specifies the "private channel" model: non-LoRaWAN sync word `0x4D` plus 8 per-subchannel AES-256-GCM keys stored in HashiCorp Vault. The user's request maps 1:1 to that design. No deviation needed; just execute the PRD.

### The model

- **Sync word.** `0x4D` (Meshtastic's public sync word) on US915 sub-band 1, channels 0–7. This alone excludes LoRaWAN receivers (which use `0x34`).
- **Encryption.** AES-256-GCM with a 32-byte per-channel PSK. Each frame encrypts `(header || payload)`; the 16-byte GCM tag is appended; CRC32 is added on top.
- **PSK storage.** Per-channel PSKs are stored in Vault KV v2 under `secret/lora/channel/<idx>/psk`. No firmware reads from Vault directly; PSKs are embedded at build time as `uint8_t[32]` arrays (no OTA, no runtime fetch on the Pico).
- **Replay protection.** Per-channel packet-id counter; the receiver keeps a sliding window to reject replays (per PRD §5).

### Channel rotation

- A channel is the pair `(channel_idx, psk)`. Rotation = changing the PSK on both sides and re-flashing.
- P1 ships with channel 0 only. Channels 1–7 are added later by Vault write + firmware reflash (no code change).
- Channel 0's build-time placeholder PSK must be rotated before first TX (PRD §5). This is captured in the next subtask (PSK/Vault).

### Why this matches the user's request

- **"Private"** = not decryptable by off-the-shelf Meshtastic / LoRaWAN clients. Sync word alone excludes LoRaWAN. AES-256-GCM excludes Meshtastic. Two layers of inaccessibility.
- **"Channel"** = sub-band 1 channel 0–7 with per-channel keys, so the system can run multiple independent TX→RX pairs in the same 915 MHz band without crosstalk.
- **"Transmit"** = both sides (Pico sensor+TX → Pi 5 receiver/gateway) use the same channel and same PSK.

### What this is NOT

- Not a frequency-hopping schedule. PRD §2 lists multi-hop / relay as P-stretch. Channel rotation is a manual Vault + flash operation, not an automatic hop.
- Not a custom sync word. PRD §5 calls for `0x4D`; the user has not asked for a different value. Adding a custom sync word would require AT-spec verification (some HATs hard-code `0x34`).
- Not authenticated at the LoRaWAN MAC layer. This is a payload-layer construct; there is no OTAA / DevEui / AppKey.

### Subtasks unblocked

1. **Generate channel-0 PSK** (32 random bytes; can be `head -c 32 /dev/urandom | base64`).
2. **Store in Vault** under `secret/lora/channel/0/psk`.
3. **Embed at build time** — add `-DLORA_PSK_HEX=...` to `firmware/pico-tx/CMakeLists.txt` and `firmware/pico-sensor/CMakeLists.txt`; convert hex string to `uint8_t[32]` in `firmware/lora_psk.h`.
4. **Document rotation** — `docs/PRIVATE_CHANNELS.md` (or a `firmware/CHANNELS.md`) describing the rotation procedure and the placeholder→real-PSK transition.
5. **Pi 5 side** — `apps/radio/` reads the same PSK from Vault at startup (mTLS + AppRole); P1 runtime will need this wired before any on-air test.

### Open follow-up

- Confirm that the WaveShare AT spec exposes sync-word configuration (`AT+SYNCWORD` or similar). If hard-coded to `0x34`, document the deviation (PRD §5 calls for `0x4D`).
- Confirm that the Pi-side SX1262 HAT (also STM32WLE5) accepts the same AT commands for sync-word and channel-frequency set; the Pico-side AT forwarder and the Pi-side `apps/radio/` driver must agree on the channel plan.
- P2 may add `apps/web/` channel-rotation UI; P1 ships with one channel.
