#include "luxpower_sna.h"
#include "esphome/core/log.h"
#include "esphome/core/helpers.h"

#include <errno.h>
#include <cstring>
#include <algorithm>  // std::min, std::max

namespace esphome {
namespace luxpower_sna {

// ---------------------------------------------------------------------------
// Status text tables
// ---------------------------------------------------------------------------
const char *LuxpowerSNAComponent::STATUS_TEXTS[193] = {
    "Standby", "Error", "Inverting", "",
    "Solar > Load - Surplus > Grid", "Float", "", "Charger Off",
    "Supporting", "Selling", "Pass Through", "Offsetting",
    "Solar > Battery Charging", "", "", "",
    "Battery Discharging > Load - Surplus > Grid",
    "Temperature Over Range", "", "",
    "Solar + Battery Discharging > Load - Surplus > Grid",
    "", "", "", "", "", "", "",
    "AC Battery Charging", "", "", "", "", "",
    "Solar + Grid > Battery Charging",
    "", "", "", "", "", "", "", "", "",
    "No Grid : Battery > EPS",
    "", "", "", "", "", "", "", "",
    "No Grid : Solar > EPS - Surplus > Battery Charging",
    "", "", "", "",
    "No Grid : Solar + Battery Discharging > EPS"
    // remaining slots stay nullptr (zero-init)
};

// Inverter-side BMS status (bat_status_inv) is a bit field: bit 0 = charge allowed,
// bit 1 = discharge allowed (bit 4 = BMS force-charge request, not shown as text).
// Index = status & 3, so every combination decodes (the old whole-value table showed
// "Unknown" for value 1, and for any value with extra bits set such as 19).
const char *LuxpowerSNAComponent::BAT_STATUS_TEXTS[4] = {
    "Charge Forbidden & Discharge Forbidden",
    "Charge Allowed & Discharge Forbidden",
    "Charge Forbidden & Discharge Allowed",
    "Charge Allowed & Discharge Allowed"
};

// ---------------------------------------------------------------------------
// CRC-16/Modbus
// ---------------------------------------------------------------------------
uint16_t LuxpowerSNAComponent::crc16_(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    while (len--) {
        crc ^= *data++;
        for (int i = 0; i < 8; i++)
            crc = (crc >> 1) ^ (crc & 1 ? 0xA001 : 0);
    }
    return crc;
}

// ---------------------------------------------------------------------------
// Component lifecycle
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::setup() {
    ESP_LOGCONFIG(TAG, "LuxPower SNA setup…");
    memset(recv_buf_, 0, sizeof(recv_buf_));
    recv_buf_len_ = 0;
    last_input_poll_ms_ = millis();
    last_hold_poll_ms_  = millis();
    // Load persisted host from NVS — runs before MQTT can overwrite it
    load_host_prefs_();
}

void LuxpowerSNAComponent::dump_config() {
    ESP_LOGCONFIG(TAG, "LuxPower SNA:");
    ESP_LOGCONFIG(TAG, "  Host: %s:%u", host_.c_str(), port_);
    ESP_LOGCONFIG(TAG, "  Dongle:   %s", dongle_serial_.c_str());
    ESP_LOGCONFIG(TAG, "  Inverter: %s", inverter_serial_.c_str());
    ESP_LOGCONFIG(TAG, "  Poll interval: %ums, Hold interval: %ums",
                  update_interval_ms_, hold_interval_ms_);
    ESP_LOGCONFIG(TAG, "  Switches: %d, Numbers: %d",
                  (int)switches_.size(), (int)numbers_.size());
    ESP_LOGCONFIG(TAG, "  Scan: batch=%u, connect_timeout=%ums, verify_timeout=%ums",
                  (unsigned)LUX_SCAN_BATCH, LUX_SCAN_CONNECT_TIMEOUT,
                  LUX_SCAN_VERIFY_TIMEOUT);
}

// ---------------------------------------------------------------------------
// Main loop – non-blocking state machine
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::loop() {
    uint32_t now = esphome::millis();
    publish_link_health_(now);
#ifdef USE_ESP32
    tick_arp_kick_(now);
#endif

    // ── Watchdog + progress UI while the scan task is running ─────────────
    // Heartbeat-based: the task pulses scan_heartbeat_ms_ after every batch and
    // every verification attempt. We only complain if it goes truly silent.
    if (scanning_.load() && !scan_result_pending_.load()) {
        uint32_t hb = scan_heartbeat_ms_.load();
        if (hb != 0 && now - hb > SCAN_STALL_MS) {
            ESP_LOGW(TAG, "Scan watchdog: no heartbeat for %ums, aborting",
                     (unsigned)(now - hb));
            scan_abort_ = true;    // ask the task to exit cleanly
            scanning_   = false;
            pub(scan_status_text_, "Error: scan stalled");
        } else if (now - last_scan_ui_ms_ >= 3000) {
            last_scan_ui_ms_ = now;
            char b[40];
            snprintf(b, sizeof(b), "Scanning... %u/254",
                     (unsigned) scan_progress_.load());
            pub(scan_status_text_, std::string(b));
        }
    }

    // ── Step 1: pick up raw result flag set by FreeRTOS scan task ─────────
    if (scan_result_pending_.load()) {
        scan_result_pending_ = false;
        scanning_            = false;
        if (scan_found_.load()) {
            deferred_ip_    = std::string(found_ip_buf_);
            deferred_apply_ = true;
            pub(scan_status_text_, "Found: " + deferred_ip_);
            ESP_LOGI(TAG, "Scan queued for deferred apply: %s", deferred_ip_.c_str());
        } else {
            pub(scan_status_text_, "Not found");
        }
        // Return here so deferred_apply_ fires on NEXT tick.
        return;
    }

    // ── Step 2: deferred apply – one tick after scan_result_pending_ fired ─
    if (deferred_apply_) {
        deferred_apply_ = false;
        ESP_LOGI(TAG, "Deferred apply: host = %s", deferred_ip_.c_str());
        apply_scanned_host_(deferred_ip_);
        deferred_ip_.clear();
        return;
    }

    // ── Guard: skip normal polling while scan task is running ─────────────
    if (scanning_.load()) return;

    // ── Guard: do nothing until config is complete ────────────────────────
    if (!is_config_ready()) {
        if (now - last_connect_ms_ >= 10000) {
            last_connect_ms_ = now;
            ESP_LOGW(TAG, "Config incomplete – waiting for host/dongle/inverter serial via HA");
        }
        return;
    }

    // ── Queued hold-view publishing, a few entities per tick ──────────────
    run_hold_notify_slice_();

    // ── Handle disconnection / reconnect ──────────────────────────────────
    if (state_ == State::DISCONNECTED) {
        if (now - last_connect_ms_ >= connect_backoff_ms_ + retry_jitter_ms_) {
            last_connect_ms_ = now;
            ESP_LOGI(TAG, "Connecting to %s:%u…", host_.c_str(), port_);
            if (start_connect_()) {
                state_ = State::CONNECTING;
            }
        }
        return;
    }

    // ── Wait for async connect to complete ────────────────────────────────
    if (state_ == State::CONNECTING) {
        if (!check_connect_()) {
            if (now - last_connect_ms_ > 10000) {
                note_connect_failure_(ETIMEDOUT);
                close_socket_();
                state_ = State::DISCONNECTED;
            }
        }
        return;
    }

    // ── Connected – receive data first (always) ───────────────────────────
    try_recv_();
    // Time-boxed: a burst of dongle frames (each one publishes dozens of sensors)
    // must not hold loop() for long. Leftover frames wait in recv_buf_ for the
    // next tick (try_recv_ never reads more than the free space, so nothing is lost).
    while (try_process_packet_()) {
        if ((uint32_t)(esphome::millis() - now) >= 8) break;
    }

    // ── Response timeout guard ────────────────────────────────────────────
    if (awaiting_ && (now - req_sent_ms_ > RESPONSE_TIMEOUT_MS)) {
        ESP_LOGW(TAG, "Response timeout (bank %u)", bank_idx_);
        awaiting_ = false;
        bank_idx_++;
        if (state_ == State::POLLING_INPUT && bank_idx_ >= 5) {
            state_ = State::IDLE;
        } else if (state_ == State::POLLING_HOLD && bank_idx_ >= 6) {
            state_ = State::IDLE;
            initial_hold_done_ = true;
        } else if (state_ == State::WRITING) {
            state_ = State::IDLE;
        }
    }

    if (awaiting_) return;

    // ── State transitions ─────────────────────────────────────────────────
    switch (state_) {
        case State::IDLE: {
            if (!write_queue_.empty()) {
                auto cmd = write_queue_.front();
                write_queue_.pop();
                send_write_single_(cmd.reg, cmd.value);
                state_ = State::WRITING;
                awaiting_ = true;
                req_sent_ms_ = now;
                return;
            }
            if (!input_started_session_) {
                input_started_session_ = true;
                last_input_poll_ms_ = now;
                bank_idx_ = 0;
                state_ = State::POLLING_INPUT;
            } else if (!initial_hold_done_) {
                bank_idx_ = 0;
                state_ = State::POLLING_HOLD;
            } else if (now - last_input_poll_ms_ >= update_interval_ms_) {
                last_input_poll_ms_ = now;
                bank_idx_ = 0;
                state_ = State::POLLING_INPUT;
            } else if (now - last_hold_poll_ms_ >= hold_interval_ms_) {
                last_hold_poll_ms_ = now;
                bank_idx_ = 0;
                state_ = State::POLLING_HOLD;
            }
            break;
        }

        case State::POLLING_INPUT: {
            static const uint16_t INPUT_BANKS[5] = {0, 40, 80, 120, 160};
            if (bank_idx_ < 5) {
                send_read_input_(INPUT_BANKS[bank_idx_]);
                awaiting_ = true;
                req_sent_ms_ = now;
            } else {
                ESP_LOGI(TAG, "Input poll cycle complete.");
                connect_backoff_ms_ = RECONNECT_BASE_MS;
                state_ = State::IDLE;
            }
            break;
        }

        case State::POLLING_HOLD: {
            if (bank_idx_ < (hold_dump_ ? 7 : 6)) {   // block 240-279 only while dumping
                send_read_hold_(bank_idx_ * 40);
                awaiting_ = true;
                req_sent_ms_ = now;
            } else {
                ESP_LOGI(TAG, "Hold poll cycle complete.");
                initial_hold_done_ = true;
                last_hold_poll_ms_ = now;
                notify_hold_listeners_();
                state_ = State::IDLE;
            }
            break;
        }

        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// Socket helpers
// ---------------------------------------------------------------------------
bool LuxpowerSNAComponent::start_connect_() {
    close_socket_();
    sock_fd_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock_fd_ < 0) {
        ESP_LOGE(TAG, "socket() failed: %d", errno);
        return false;
    }

    int non_blocking = 1;
    ioctl(sock_fd_, FIONBIO, &non_blocking);

    int yes = 1;
    setsockopt(sock_fd_, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    // Detect a half-open session (dongle power-cycled / WiFi lost) instead of
    // holding a dead socket until the response timeout keeps failing.
    setsockopt(sock_fd_, SOL_SOCKET, SO_KEEPALIVE, &yes, sizeof(yes));
    int ka_idle = 30, ka_intvl = 10, ka_cnt = 3;
    setsockopt(sock_fd_, IPPROTO_TCP, TCP_KEEPIDLE,  &ka_idle,  sizeof(ka_idle));
    setsockopt(sock_fd_, IPPROTO_TCP, TCP_KEEPINTVL, &ka_intvl, sizeof(ka_intvl));
    setsockopt(sock_fd_, IPPROTO_TCP, TCP_KEEPCNT,   &ka_cnt,   sizeof(ka_cnt));

    struct addrinfo hints{};
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = nullptr;
    int gai = getaddrinfo(host_.c_str(), nullptr, &hints, &res);
    if (gai != 0 || res == nullptr) {
        ESP_LOGE(TAG, "DNS lookup failed for %s (err=%d)", host_.c_str(), gai);
        close_socket_();
        return false;
    }
    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port_);
    addr.sin_addr   = reinterpret_cast<struct sockaddr_in *>(res->ai_addr)->sin_addr;
    freeaddrinfo(res);

    int ret = connect(sock_fd_, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));
    if (ret == 0) {
        ESP_LOGI(TAG, "Connected immediately to %s:%u", host_.c_str(), port_);
        note_link_up_();
        connected_at_ms_ = esphome::millis();
        session_frames_ = 0;
        state_ = State::IDLE;
        return true;
    }
    if (errno == EINPROGRESS) {
        return true;
    }
    ESP_LOGE(TAG, "connect() failed: errno=%d", errno);
    close_socket_();
    return false;
}

bool LuxpowerSNAComponent::check_connect_() {
    fd_set wfds, efds;
    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    FD_SET(sock_fd_, &wfds);
    FD_SET(sock_fd_, &efds);
    struct timeval tv{0, 0};

    int ret = ::select(sock_fd_ + 1, nullptr, &wfds, &efds, &tv);
    if (ret < 0) {
        ESP_LOGE(TAG, "select() error %d during connect check", errno);
        close_socket_();
        return false;
    }
    if (ret == 0) return false;

    int err = 0;
    socklen_t errlen = sizeof(err);
    getsockopt(sock_fd_, SOL_SOCKET, SO_ERROR, &err, &errlen);
    if (err != 0) {
        note_connect_failure_(err);
        close_socket_();
        state_ = State::DISCONNECTED;
        return false;
    }

    ESP_LOGI(TAG, "Connected to %s:%u", host_.c_str(), port_);
    note_link_up_();
    connected_at_ms_ = esphome::millis();
    session_frames_ = 0;
    state_ = State::IDLE;
    return true;
}

// ---------------------------------------------------------------------------
// Link health: why is there no data? (refused / timeout / silent)
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::on_shutdown() {
    scan_abort_ = true;
    if (sock_fd_ >= 0) {
        close_socket_();      // shutdown(SHUT_RDWR) + close = FIN to the dongle
        delay(60);            // let lwIP put the FIN on the wire before the reboot
    }
}

void LuxpowerSNAComponent::note_connect_failure_(int err) {
    uint32_t now = esphome::millis();
    last_connect_err_ = err;
    if (link_down_since_ms_ == 0) link_down_since_ms_ = now ? now : 1;
    connect_fail_count_++;
    // Log the first failure, then only every 30th (a long outage retries every
    // ~10 s and would otherwise flood the MQTT debug topic).
    if (connect_fail_count_ == 1 || connect_fail_count_ % 30 == 0) {
        ESP_LOGW(TAG, "Connect to %s:%u failed (errno %d, attempt %u, down %u s)",
                 host_.c_str(), port_, err, (unsigned) connect_fail_count_,
                 (unsigned) ((now - link_down_since_ms_) / 1000));
    }
}

void LuxpowerSNAComponent::note_link_up_() {
    if (link_down_since_ms_ != 0) {
        ESP_LOGW(TAG, "Link restored after %u failed attempts, %u s down",
                 (unsigned) connect_fail_count_,
                 (unsigned) ((esphome::millis() - link_down_since_ms_) / 1000));
    }
    link_down_since_ms_ = 0;
    connect_fail_count_ = 0;
    last_connect_err_   = 0;
}

void LuxpowerSNAComponent::publish_link_health_(uint32_t now) {
    if (data_age_ && now - last_age_pub_ms_ >= 30000) {
        last_age_pub_ms_ = now;
        uint32_t ref = last_frame_ms_ ? last_frame_ms_ : 0;   // never = time since boot
        data_age_->publish_state((float) ((now - ref) / 1000));
    }
    if (!link_status_text_ || now - last_link_pub_ms_ < 10000) return;
    last_link_pub_ms_ = now;

    char buf[64];
    if (!is_config_ready()) {
        snprintf(buf, sizeof(buf), "No config");
    } else if (state_ == State::DISCONNECTED || state_ == State::CONNECTING) {
        uint32_t mins = link_down_since_ms_ ? (now - link_down_since_ms_) / 60000 : 0;
        if (link_down_since_ms_ == 0) {
            snprintf(buf, sizeof(buf), "Connecting");
        } else if (last_connect_err_ == ETIMEDOUT) {
            snprintf(buf, sizeof(buf), "No answer (timeout) %u min", (unsigned) mins);
        } else {
            snprintf(buf, sizeof(buf), "Refused (errno %d) %u min", last_connect_err_, (unsigned) mins);
        }
    } else if (last_frame_ms_ == 0 || now - last_frame_ms_ > 120000) {
        snprintf(buf, sizeof(buf), "Connected, no data");
    } else {
        snprintf(buf, sizeof(buf), "Connected");
    }
    if (last_link_text_ != buf) {
        last_link_text_ = buf;
        link_status_text_->publish_state(last_link_text_);
    }
}

void LuxpowerSNAComponent::close_socket_() {
    if (sock_fd_ >= 0) {
        // Orderly FIN so the dongle frees its single client slot at once.
        shutdown(sock_fd_, SHUT_RDWR);
        close(sock_fd_);
        sock_fd_ = -1;
    }
    recv_buf_len_ = 0;
    awaiting_ = false;
    input_started_session_ = false;
    state_ = State::DISCONNECTED;
}

// Called when the peer drops us (not on our own deliberate close). A session
// that dies young backs the next attempt off; a healthy one resets the wait.
void LuxpowerSNAComponent::on_session_lost_(const char *why) {
    uint32_t now = esphome::millis();
    uint32_t life = now - connected_at_ms_;
    if (life < SESSION_HEALTHY_MS) {
        connect_backoff_ms_ = std::min<uint32_t>(connect_backoff_ms_ * 2, RECONNECT_MAX_MS);
    } else {
        connect_backoff_ms_ = RECONNECT_BASE_MS;
    }
    retry_jitter_ms_ = esphome::random_uint32() % 3000;
    ESP_LOGW(TAG, "%s after %u ms, %u frames; next retry in %u s",
             why, (unsigned) life, (unsigned) session_frames_,
             (unsigned) ((connect_backoff_ms_ + retry_jitter_ms_) / 1000));
    close_socket_();
    last_connect_ms_ = now;
}

int LuxpowerSNAComponent::send_bytes_(const uint8_t *data, size_t len) {
    if (sock_fd_ < 0) return -1;
    int ret = send(sock_fd_, data, len, 0);
    if (ret < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
        ESP_LOGW(TAG, "send() failed: %d – reconnecting", errno);
        close_socket_();
    }
    return ret;
}

void LuxpowerSNAComponent::try_recv_() {
    if (sock_fd_ < 0) return;

    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sock_fd_, &rfds);
    struct timeval tv{0, 0};
    if (::select(sock_fd_ + 1, &rfds, nullptr, nullptr, &tv) <= 0) return;

    // Drain what is available (up to 4 reads) so a burst of dongle frames
    // (it pushes the hold bank by itself) does not queue across loop ticks.
    for (int i = 0; i < 4 && sock_fd_ >= 0; i++) {
        uint8_t tmp[256];
        const size_t space = sizeof(recv_buf_) - recv_buf_len_;
        if (space == 0) break;                       // wait until frames are processed
        const size_t want = space < sizeof(tmp) ? space : sizeof(tmp);
        int n = recv(sock_fd_, tmp, want, 0);
        if (n > 0) {
            memcpy(recv_buf_ + recv_buf_len_, tmp, (size_t) n);
            recv_buf_len_ += (size_t) n;
            if ((size_t) n < want) break;
        } else if (n == 0) {
            on_session_lost_("Connection closed by remote");
            return;
        } else {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                char why[40];
                snprintf(why, sizeof(why), "recv() error %d", errno);
                on_session_lost_(why);
            }
            return;
        }
    }
}

bool LuxpowerSNAComponent::try_process_packet_() {
    if (recv_buf_len_ < 6) return false;

    if (recv_buf_[0] != 0xA1 || recv_buf_[1] != 0x1A) {
        for (size_t i = 1; i + 1 < recv_buf_len_; i++) {
            if (recv_buf_[i] == 0xA1 && recv_buf_[i+1] == 0x1A) {
                memmove(recv_buf_, recv_buf_ + i, recv_buf_len_ - i);
                recv_buf_len_ -= i;
                return false;
            }
        }
        recv_buf_len_ = 0;
        return false;
    }

    uint16_t frame_length = (uint16_t)(recv_buf_[4] | (recv_buf_[5] << 8));
    size_t total = frame_length + 6;
    if (total > sizeof(recv_buf_)) {
        ESP_LOGE(TAG, "Packet too large (%u), discarding buffer", (unsigned)total);
        recv_buf_len_ = 0;
        return false;
    }
    if (recv_buf_len_ < total) return false;

    process_packet_(recv_buf_, total);

    memmove(recv_buf_, recv_buf_ + total, recv_buf_len_ - total);
    recv_buf_len_ -= total;
    return true;
}

void LuxpowerSNAComponent::process_packet_(const uint8_t *buf, size_t len) {
    if (len < 20) return;

    uint8_t tcp_fn = buf[7];
    ESP_LOGV(TAG, "Packet tcp_fn=0x%02X len=%u", tcp_fn, (unsigned)len);

    if (tcp_fn == LUX_TCP_HEARTBEAT) {
        // Online (default): the LuxPower cloud answers the dongle's heartbeat. Echoing it
        // as well gives the dongle two answers and can make it drop sessions (GuyBW's
        // LuxPython only echoes in "offline" mode for the same reason).
        if (++heartbeats_seen_ == 1)
            ESP_LOGW(TAG, "Heartbeat from dongle (echo %s)", respond_to_heartbeat_ ? "on" : "off");
        if (respond_to_heartbeat_) send_heartbeat_response_(buf, len);
        return;
    }

    if (tcp_fn != LUX_TCP_TRANSLATED_DATA) {
        ESP_LOGV(TAG, "Unknown tcp_function 0x%02X, ignoring", tcp_fn);
        return;
    }

    if (len < 22) return;

    const uint8_t *df = buf + 20;
    size_t df_len     = len - 20 - 2;

    uint16_t crc_calc = crc16_(df, df_len);
    uint16_t crc_recv = (uint16_t)(buf[len-2] | (buf[len-1] << 8));
    if (crc_calc != crc_recv) {
        ESP_LOGE(TAG, "CRC mismatch calc=0x%04X recv=0x%04X", crc_calc, crc_recv);
        return;
    }

    if (df_len < 14) return;
    uint8_t  dev_fn = df[1];
    uint16_t reg    = (uint16_t)(df[12] | (df[13] << 8));

    session_frames_++;
    last_frame_ms_ = esphome::millis();

    // The dongle also pushes frames nobody asked for (e.g. the hold bank right
    // after connect). Use their data, but only a reply that matches the request
    // in flight may advance the poll state machine.
    const bool is_reply = awaiting_ && dev_fn == req_fn_ && reg == req_reg_;
    if (!is_reply && (dev_fn == LUX_FN_READ_INPUT || dev_fn == LUX_FN_READ_HOLD)) {
        ESP_LOGV(TAG, "Unsolicited/stale frame fn=%u reg=%u (waiting fn=%u reg=%u)",
                 dev_fn, reg, req_fn_, req_reg_);
    }

    switch (dev_fn) {
        case LUX_FN_READ_INPUT: {
            if (df_len < 15) return;
            uint8_t  vlen = df[14];
            const uint8_t *data = df + 15;
            if (df_len < (size_t)(15 + vlen)) return;
            process_read_input_(reg, data, vlen);
            if (is_reply) { awaiting_ = false; bank_idx_++; }
            break;
        }
        case LUX_FN_READ_HOLD: {
            if (df_len < 15) return;
            uint8_t vlen = df[14];
            const uint8_t *data = df + 15;
            if (df_len < (size_t)(15 + vlen)) return;
            process_read_hold_(reg, data, vlen / 2);
            if (is_reply) { awaiting_ = false; bank_idx_++; }
            break;
        }
        case LUX_FN_WRITE_SINGLE: {
            if (df_len < 16) return;
            uint16_t val = (uint16_t)(df[14] | (df[15] << 8));
            process_write_single_(reg, val);
            awaiting_ = false;
            break;
        }
        default:
            ESP_LOGV(TAG, "Unhandled device_function 0x%02X", dev_fn);
            break;
    }
}

void LuxpowerSNAComponent::send_heartbeat_response_(const uint8_t *pkt, size_t len) {
    send_bytes_(pkt, len);
}

// ---------------------------------------------------------------------------
// Packet builders
// ---------------------------------------------------------------------------
static void build_header_(uint8_t *buf, const char *dongle, uint16_t data_length) {
    uint16_t fl = (uint16_t)(data_length + 14);
    buf[0] = 0xA1; buf[1] = 0x1A;
    buf[2] = 0x02; buf[3] = 0x00;
    buf[4] = fl & 0xFF; buf[5] = fl >> 8;
    buf[6] = 0x01;
    buf[7] = LUX_TCP_TRANSLATED_DATA;
    memcpy(buf + 8, dongle, 10);
    buf[18] = data_length & 0xFF;
    buf[19] = data_length >> 8;
}

// Shared builder — used both by the poller (send_read_input_) and by the
// scanner (probe_lux_), so the probe is guaranteed to speak the exact same
// dialect the inverter already answers.
void LuxpowerSNAComponent::build_read_input_packet_(uint8_t *pkt, const char *dongle,
                                                    const char *inverter,
                                                    uint16_t start_reg, uint16_t count) {
    build_header_(pkt, dongle, 18);
    uint8_t *df = pkt + 20;
    df[0] = LUX_ACTION_WRITE;
    df[1] = LUX_FN_READ_INPUT;
    memcpy(df + 2, inverter, 10);
    df[12] = start_reg & 0xFF; df[13] = start_reg >> 8;
    df[14] = count & 0xFF;     df[15] = count >> 8;
    uint16_t crc = crc16_(df, 16);
    pkt[36] = crc & 0xFF; pkt[37] = crc >> 8;
}

void LuxpowerSNAComponent::send_read_input_(uint16_t start_reg, uint16_t count) {
    uint8_t pkt[38];
    build_read_input_packet_(pkt, dongle_serial_.c_str(),
                             inverter_serial_.c_str(), start_reg, count);
    ESP_LOGD(TAG, "READ_INPUT reg=%u count=%u", start_reg, count);
    req_fn_ = LUX_FN_READ_INPUT; req_reg_ = start_reg;
    send_bytes_(pkt, 38);
}

void LuxpowerSNAComponent::send_read_hold_(uint16_t start_reg, uint16_t count) {
    uint8_t pkt[38];
    build_header_(pkt, dongle_serial_.c_str(), 18);
    uint8_t *df = pkt + 20;
    df[0] = LUX_ACTION_WRITE;
    df[1] = LUX_FN_READ_HOLD;
    memcpy(df + 2, inverter_serial_.c_str(), 10);
    df[12] = start_reg & 0xFF; df[13] = start_reg >> 8;
    df[14] = count & 0xFF;     df[15] = count >> 8;
    uint16_t crc = crc16_(df, 16);
    pkt[36] = crc & 0xFF; pkt[37] = crc >> 8;
    ESP_LOGD(TAG, "READ_HOLD reg=%u count=%u", start_reg, count);
    req_fn_ = LUX_FN_READ_HOLD; req_reg_ = start_reg;
    send_bytes_(pkt, 38);
}

void LuxpowerSNAComponent::send_write_single_(uint16_t reg, uint16_t value) {
    uint8_t pkt[38];
    build_header_(pkt, dongle_serial_.c_str(), 18);
    uint8_t *df = pkt + 20;
    df[0] = LUX_ACTION_WRITE;
    df[1] = LUX_FN_WRITE_SINGLE;
    memcpy(df + 2, inverter_serial_.c_str(), 10);
    df[12] = reg & 0xFF;   df[13] = reg >> 8;
    df[14] = value & 0xFF; df[15] = value >> 8;
    uint16_t crc = crc16_(df, 16);
    pkt[36] = crc & 0xFF; pkt[37] = crc >> 8;
    ESP_LOGI(TAG, "WRITE_SINGLE reg=%u value=%u", reg, value);
    req_fn_ = LUX_FN_WRITE_SINGLE; req_reg_ = reg;
    send_bytes_(pkt, 38);
}

// Write queue bounded — drop with warning when full
void LuxpowerSNAComponent::queue_write(uint16_t reg, uint16_t value) {
    if (write_queue_.size() >= LUX_WRITE_QUEUE_MAX) {
        ESP_LOGW(TAG, "queue_write: queue full (%u), dropping reg=%u value=%u",
                 (unsigned)LUX_WRITE_QUEUE_MAX, reg, value);
        return;
    }
    ESP_LOGD(TAG, "queue_write reg=%u value=%u (depth=%u)", reg, value,
             (unsigned)write_queue_.size() + 1);
    write_queue_.push(WriteCmd{reg, value});
}

// ---------------------------------------------------------------------------
// Process READ_INPUT response
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::process_read_input_(uint16_t start_reg,
                                               const uint8_t *data, size_t data_len) {
    if (data_len < 80) {
        ESP_LOGW(TAG, "READ_INPUT start=%u too small (%u)", start_reg, (unsigned)data_len);
        return;
    }
    // Use memcpy instead of reinterpret_cast to avoid unaligned access on
    // Xtensa when the raw packet buffer offset is not naturally aligned.
    switch (start_reg) {
        case 0: {
            Bank0 bank;
            memcpy(&bank, data, sizeof(Bank0));
            process_bank0_(bank);
            break;
        }
        case 40: {
            Bank1 bank;
            memcpy(&bank, data, sizeof(Bank1));
            process_bank1_(bank);
            break;
        }
        case 80: {
            Bank2 bank;
            memcpy(&bank, data, sizeof(Bank2));
            process_bank2_(bank);
            break;
        }
        case 120: {
            Bank3 bank;
            memcpy(&bank, data, sizeof(Bank3));
            process_bank3_(bank);
            break;
        }
        case 160: {
            Bank4 bank;
            memcpy(&bank, data, sizeof(Bank4));
            process_bank4_(bank);
            break;
        }
        default:
            // The dongle also pushes its native 127-register blocks (start 127, 254)
            // every few minutes; they are not decoded, so keep them off the WARN log.
            ESP_LOGD(TAG, "Unknown INPUT bank start_reg=%u", start_reg);
            break;
    }
}

void LuxpowerSNAComponent::process_read_hold_(uint16_t start_reg,
                                              const uint8_t *data, uint8_t count) {
    for (uint8_t i = 0; i < count; i++) {
        uint16_t reg = start_reg + i;
        if (reg >= 280) break;
        uint16_t val = (uint16_t)(data[i*2] | (data[i*2+1] << 8));
        if (hold_dump_ && hold_ready(reg) && hold_regs_[reg] != val) {
            ESP_LOGW("luxpower_sna.dump", "HOLD CHANGED reg %u: 0x%04X -> 0x%04X (%u -> %u)",
                     reg, hold_regs_[reg], val, hold_regs_[reg], val);
        }
        hold_regs_[reg] = val;
        hold_seen_[reg >> 3] |= (uint8_t)(1u << (reg & 7));
    }
    if (hold_dump_) {
        // print a block as rows of 16 registers (hex): first time, then every 5 min
        uint16_t first = start_reg, last = (uint16_t)(start_reg + count);
        if (last > 280) last = 280;
        if (hold_dump_due_(first)) {
            for (uint16_t r = first; r < last; r += 16) {
                char line[16 * 5 + 1]; line[0] = 0; size_t n = 0;
                for (uint16_t k = r; k < r + 16 && k < last; k++)
                    n += snprintf(line + n, sizeof(line) - n, "%04X ", hold_regs_[k]);
                ESP_LOGW("luxpower_sna.dump", "HOLDDUMP %3u: %s", r, line);
            }
            hold_dumped_mark_(first);
        }
    }
    ESP_LOGD(TAG, "READ_HOLD reg=%u count=%u cached", start_reg, count);
}

void LuxpowerSNAComponent::process_write_single_(uint16_t reg, uint16_t value) {
    ESP_LOGI(TAG, "WRITE_SINGLE confirmed reg=%u value=%u", reg, value);
    if (reg < 280) {
        hold_regs_[reg] = value;
        hold_seen_[reg >> 3] |= (uint8_t)(1u << (reg & 7));
        notify_hold_listeners_();
    }
    state_ = State::IDLE;
}

void LuxpowerSNAComponent::notify_hold_listeners_() {
    // Publishing every hold view (switches, numbers, selects, ~100 sensors) in one
    // go meant 100+ MQTT publishes inside a single loop() pass every hold poll,
    // which stalls when the MQTT task holds its lock ("luxpower_sna took a long
    // time"). Nothing changed in the registers most of the time, so skip then, and
    // spread the work over several ticks when something did.
    const uint32_t now = esphome::millis();
    const bool unchanged = hold_notified_once_
        && memcmp(hold_notified_regs_, hold_regs_, sizeof(hold_regs_)) == 0
        && memcmp(hold_notified_seen_, hold_seen_, sizeof(hold_seen_)) == 0
        && (uint32_t)(now - hold_notified_at_ms_) < HOLD_REFRESH_MS;
    if (unchanged) return;
    memcpy(hold_notified_regs_, hold_regs_, sizeof(hold_regs_));
    memcpy(hold_notified_seen_, hold_seen_, sizeof(hold_seen_));
    hold_notified_once_  = true;
    hold_notified_at_ms_ = now;
    hold_notify_pending_ = true;
    hold_notify_stage_   = 0;
    hold_notify_idx_     = 0;
}

void LuxpowerSNAComponent::run_hold_notify_slice_() {
    if (!hold_notify_pending_) return;
    const uint32_t t0 = esphome::millis();
    for (int n = 0; n < 12; n++) {
        if (!step_hold_notify_()) break;
        if ((uint32_t)(esphome::millis() - t0) >= 5) break;   // time budget per tick
    }
}

// One entity per call. Returns false once everything has been published.
bool LuxpowerSNAComponent::step_hold_notify_() {
    const size_t i = hold_notify_idx_;
    switch (hold_notify_stage_) {
        case 0:
            if (i < switches_.size()) { switches_[i]->on_hold_update(hold_regs_); hold_notify_idx_++; return true; }
            break;
        case 1:
            if (i < numbers_.size())  { numbers_[i]->on_hold_update(hold_regs_);  hold_notify_idx_++; return true; }
            break;
        case 2:
            if (i < times_.size())    { times_[i]->on_hold_update(hold_regs_);    hold_notify_idx_++; return true; }
            break;
        case 3:
            if (i < selects_.size())  { selects_[i]->on_hold_update(hold_regs_);  hold_notify_idx_++; return true; }
            break;
        case 4:
            if (i < hold_sensors_.size()) {
                hold_notify_idx_++;
                // Read-only views: skip registers the inverter has not answered yet
                auto &b = hold_sensors_[i];
                if (b.sensor && hold_ready(b.reg)) {
                    uint16_t raw = hold_regs_[b.reg];
                    float v = b.is_signed ? (float)(int16_t)raw : (float)((raw & b.mask) >> b.shift);
                    b.sensor->publish_state(v * b.scale);
                }
                return true;
            }
            break;
        case 5:
            if (i < hold_texts_.size()) {
                hold_notify_idx_++;
                auto &b = hold_texts_[i];
                if (b.sensor && hold_ready(b.reg)) {
                    uint16_t raw = hold_regs_[b.reg];
                    char buf[24];
                    if (b.time) {
                        unsigned hh = raw & 0xFF, mm = (raw >> 8) & 0xFF;
                        if (hh > 23 || mm > 59) snprintf(buf, sizeof(buf), "--:--");
                        else snprintf(buf, sizeof(buf), "%02u:%02u", hh, mm);
                        b.sensor->publish_state(buf);
                    } else if ((raw & b.req_mask) != b.req_value) {
                        b.sensor->publish_state("n/a");
                    } else {
                        unsigned v = (raw & b.mask) >> b.shift;
                        if (v < b.options.size()) b.sensor->publish_state(b.options[v]);
                        else { snprintf(buf, sizeof(buf), "unknown (%u)", v); b.sensor->publish_state(buf); }
                    }
                }
                return true;
            }
            break;
        case 6:
            if (i < hold_flags_.size()) {
                hold_notify_idx_++;
                auto &b = hold_flags_[i];
                if (b.sensor && hold_ready(b.reg))
                    b.sensor->publish_state((hold_regs_[b.reg] & b.mask) == b.mask);
                return true;
            }
            break;
        default:
            hold_notify_pending_ = false;
            return false;
    }
    hold_notify_stage_++;
    hold_notify_idx_ = 0;
    return true;
}

// ---------------------------------------------------------------------------
// Bank 0 processing
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::process_bank0_(const Bank0 &d) {
    pub(pv_v1_, d.v_pv_1 / 10.0f);
    pub(pv_v2_, d.v_pv_2 / 10.0f);
    pub(pv_v3_, d.v_pv_3 / 10.0f);
    pub(bat_v_,    d.v_bat / 10.0f);
    pub(bat_soc_,  d.soc);
    pub(bat_soh_,  d.soh);
    pub(internal_fault_, (float)d.internal_fault);
    pub(pv_p1_, d.p_pv_1);
    pub(pv_p2_, d.p_pv_2);
    pub(pv_p3_, d.p_pv_3);
    pub(pv_total_, (float)(d.p_pv_1 + d.p_pv_2 + d.p_pv_3));
    pub(bat_chg_,    d.p_charge);
    pub(bat_dischg_, d.p_discharge);
    pub(grid_v_r_,    d.v_ac_r / 10.0f);
    pub(grid_v_s_,    d.v_ac_s / 10.0f);
    pub(grid_v_t_,    d.v_ac_t / 10.0f);
    pub(grid_v_live_, d.v_ac_r / 10.0f);
    pub(grid_freq_,   d.f_ac / 100.0f);
    pub(p_inv_,        d.p_inv);
    pub(p_rec_,        d.p_rec);
    pub(rms_current_,  d.rms_current / 100.0f);
    pub(pf_,           d.pf / 1000.0f);
    pub(eps_v_r_,  d.v_eps_r / 10.0f);
    pub(eps_v_s_,  d.v_eps_s / 10.0f);
    pub(eps_v_t_,  d.v_eps_t / 10.0f);
    pub(eps_freq_, d.f_eps / 100.0f);
    pub(p_to_eps_, d.p_to_eps);
    pub(p_to_grid_, d.p_to_grid);
    pub(p_to_user_, d.p_to_user);
    pub(e_pv1_day_,     d.e_pv_1_day / 10.0f);
    pub(e_pv2_day_,     d.e_pv_2_day / 10.0f);
    pub(e_pv3_day_,     d.e_pv_3_day / 10.0f);
    pub(e_pv_day_total_, (d.e_pv_1_day + d.e_pv_2_day + d.e_pv_3_day) / 10.0f);
    pub(e_inv_day_,     d.e_inv_day / 10.0f);
    pub(e_rec_day_,     d.e_rec_day / 10.0f);
    pub(e_chg_day_,     d.e_chg_day / 10.0f);
    pub(e_dischg_day_,  d.e_dischg_day / 10.0f);
    pub(e_eps_day_,     d.e_eps_day / 10.0f);
    pub(e_to_grid_day_, d.e_to_grid_day / 10.0f);
    pub(e_to_user_day_, d.e_to_user_day / 10.0f);
    pub(v_bus1_, d.v_bus_1 / 10.0f);
    pub(v_bus2_, d.v_bus_2 / 10.0f);
    float home_live = (float)d.p_to_user - d.p_rec + d.p_inv - d.p_to_grid;
    float home_day  = (d.e_to_user_day - d.e_rec_day + d.e_inv_day - d.e_to_grid_day) / 10.0f;
    pub(p_home_,   (float)(d.p_to_user - d.p_rec));
    pub(bat_flow_, (d.p_discharge > 0) ? -(float)d.p_discharge : (float)d.p_charge);
    pub(grid_flow_,(d.p_to_user > 0)   ? -(float)d.p_to_user   : (float)d.p_to_grid);
    pub(home_live_, home_live);
    pub(home_day_,  home_day);
    if (d.status < 193 && STATUS_TEXTS[d.status] && strlen(STATUS_TEXTS[d.status]) > 0) {
        pub(lux_status_text_, STATUS_TEXTS[d.status]);
    } else {
        pub(lux_status_text_, "Unknown Status");
    }
}

// ---------------------------------------------------------------------------
// Bank 1 processing
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::process_bank1_(const Bank1 &d) {
    pub(e_pv1_all_,      d.e_pv_1_all / 10.0f);
    pub(e_pv2_all_,      d.e_pv_2_all / 10.0f);
    pub(e_pv3_all_,      d.e_pv_3_all / 10.0f);
    pub(e_pv_all_total_, (d.e_pv_1_all + d.e_pv_2_all + d.e_pv_3_all) / 10.0f);
    pub(e_inv_all_,      d.e_inv_all / 10.0f);
    pub(e_rec_all_,      d.e_rec_all / 10.0f);
    pub(e_chg_all_,      d.e_chg_all / 10.0f);
    pub(e_dischg_all_,   d.e_dischg_all / 10.0f);
    pub(e_eps_all_,      d.e_eps_all / 10.0f);
    pub(e_to_grid_all_,  d.e_to_grid_all / 10.0f);
    pub(e_to_user_all_,  d.e_to_user_all / 10.0f);
    pub(fault_code_,   (float)d.fault_code);
    pub(warning_code_, (float)d.warning_code);
    pub(t_inner_, (float)d.t_inner);
    pub(t_rad1_,  (float)d.t_rad_1);
    pub(t_rad2_,  (float)d.t_rad_2);
    pub(t_bat_,   (float)d.t_bat);
    pub(uptime_,  (float)d.uptime);
    float home_total = (d.e_to_user_all - d.e_rec_all + d.e_inv_all - d.e_to_grid_all) / 10.0f;
    pub(home_total_, home_total);
}

// ---------------------------------------------------------------------------
// Bank 2 processing
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::process_bank2_(const Bank2 &d) {
    pub(bms_max_chg_,   d.max_chg_curr / 10.0f);
    pub(bms_max_dischg_,d.max_dischg_curr / 10.0f);
    pub(chg_volt_ref_,  d.charge_volt_ref / 10.0f);
    pub(dischg_cut_v_,  d.dischg_cut_volt / 10.0f);
    pub(bat_status_inv_,(float)d.bat_status_inv);
    pub(bat_count_,     (float)d.bat_count);
    pub(bat_cap_ah_,    (float)d.bat_capacity);
    int16_t bc = d.bat_current;
    pub(bat_curr_, bc / 10.0f);
    pub(max_cell_v_, d.max_cell_volt / 1000.0f);
    pub(min_cell_v_, d.min_cell_volt / 1000.0f);
    int16_t max_t = d.max_cell_temp;
    int16_t min_t = d.min_cell_temp;
    if (max_t & 0x8000) max_t -= 0x10000;
    if (min_t & 0x8000) min_t -= 0x10000;
    pub(max_cell_t_, max_t / 10.0f);
    pub(min_cell_t_, min_t / 10.0f);
    pub(bat_cycles_, (float)d.bat_cycle_count);
    pub(p_load2_,    (float)d.p_load2);
    pub(lux_bat_status_text_, BAT_STATUS_TEXTS[d.bat_status_inv & 0x03]);
}

// ---------------------------------------------------------------------------
// Bank 3 processing
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::process_bank3_(const Bank3 &d) {
    pub(gen_v_,     d.gen_input_volt / 10.0f);
    pub(gen_freq_,  d.gen_input_freq / 100.0f);
    int16_t gen_p = (d.gen_power_watt < 125) ? 0 : d.gen_power_watt;
    pub(gen_p_,     (float)gen_p);
    pub(gen_p_day_, d.gen_power_day / 10.0f);
    pub(gen_p_all_, d.gen_power_all / 10.0f);
    pub(eps_l1_v_,  d.eps_L1_volt / 10.0f);
    pub(eps_l2_v_,  d.eps_L2_volt / 10.0f);
    pub(eps_l1_w_,  (float)d.eps_L1_watt);
    pub(eps_l2_w_,  (float)d.eps_L2_watt);
}

// ---------------------------------------------------------------------------
// Bank 4 processing
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::process_bank4_(const Bank4 &d) {
    pub(p_load_ongrid_, (float)d.p_load_ongrid);
    pub(e_load_day_,    d.e_load_day / 10.0f);
    pub(e_load_all_,    d.e_load_all_l / 10.0f);
}

// ---------------------------------------------------------------------------
// LuxpowerSNASwitch
// ---------------------------------------------------------------------------
void LuxpowerSNASwitch::write_state(bool state) {
    if (!parent_) return;
    // Read-modify-write: without a real reading the other bits would be zeroed.
    if (!parent_->hold_ready(register_addr_)) {
        ESP_LOGW(TAG, "Switch reg %u: hold register not read yet, refusing to write", register_addr_);
        return;
    }
    uint16_t cur = parent_->get_hold_register(register_addr_);
    uint16_t new_val = state ? (cur | bitmask_) : (cur & ~bitmask_);
    parent_->queue_write(register_addr_, new_val);
    publish_state(state);
}

void LuxpowerSNASwitch::on_hold_update(const uint16_t *hold_regs) {
    if (register_addr_ >= 240) return;
    bool state = (hold_regs[register_addr_] & bitmask_) == bitmask_;
    publish_state(state);
}

// ---------------------------------------------------------------------------
// LuxpowerSNANumber
// ---------------------------------------------------------------------------
void LuxpowerSNANumber::control(float value) {
    if (!parent_) return;
    uint16_t cur = parent_->get_hold_register(register_addr_);
    uint16_t new_val;
    if (is_signed_) {
        int16_t sv = (int16_t)roundf(value * divisor_);
        new_val = to_unsigned(sv);
    } else {
        uint16_t ival = (uint16_t)roundf(value * divisor_);
        new_val = (cur & ~bitmask_) | ((ival << bitshift_) & bitmask_);
    }
    parent_->queue_write(register_addr_, new_val);
    publish_state(value);
}

// Clamp displayed value to number traits range before publishing. Prevents HA
// log errors when the inverter reports out-of-range sentinel values (e.g. 101
// meaning "disabled/unlimited" on some Luxpower firmware versions).
void LuxpowerSNANumber::on_hold_update(const uint16_t *hold_regs) {
    if (register_addr_ >= 240) return;
    uint16_t raw = hold_regs[register_addr_];
    float displayed;
    if (is_signed_) {
        int16_t sv = to_signed(raw);
        displayed = (float)sv / divisor_;
    } else {
        displayed = (float)((raw & bitmask_) >> bitshift_) / divisor_;
    }
    float min_v = this->traits.get_min_value();
    float max_v = this->traits.get_max_value();
    if (displayed < min_v) displayed = min_v;
    if (displayed > max_v) displayed = max_v;
    publish_state(displayed);
}

// ---------------------------------------------------------------------------
// LuxpowerSNASelect
// ---------------------------------------------------------------------------
void LuxpowerSNASelect::control(size_t index) {
    if (!parent_) return;
    if (!parent_->hold_ready(register_addr_)) {
        ESP_LOGW(TAG, "Select reg %u: hold register not read yet, refusing to write", register_addr_);
        return;
    }
    uint16_t cur = parent_->get_hold_register(register_addr_);
    if ((cur & req_mask_) != req_value_) {
        ESP_LOGW(TAG, "Select reg %u: precondition not met (reg=%04X mask=%04X need=%04X), refusing to write",
                 register_addr_, cur, req_mask_, req_value_);
        return;
    }
    uint16_t field = values_.empty() ? (uint16_t)index : (index < values_.size() ? values_[index] : 0xFFFF);
    if (field == 0xFFFF || ((field << bitshift_) & ~bitmask_)) {
        ESP_LOGW(TAG, "Select reg %u: option %u does not fit the field, refusing to write",
                 register_addr_, (unsigned)index);
        return;
    }
    uint16_t new_val = (cur & ~bitmask_) | ((field << bitshift_) & bitmask_);
    ESP_LOGI(TAG, "Select reg %u: %04X -> %04X (option %u, field %u)", register_addr_, cur, new_val,
             (unsigned)index, (unsigned)field);
    parent_->queue_write(register_addr_, new_val);
    publish_state(index);
}

void LuxpowerSNASelect::on_hold_update(const uint16_t *hold_regs) {
    if (register_addr_ >= 240 || !parent_ || !parent_->hold_ready(register_addr_)) return;
    if ((hold_regs[register_addr_] & req_mask_) != req_value_) return;   // field means something else now
    uint16_t field = (uint16_t)((hold_regs[register_addr_] & bitmask_) >> bitshift_);
    size_t idx = field;
    if (!values_.empty()) {
        idx = values_.size();
        for (size_t i = 0; i < values_.size(); i++) if (values_[i] == field) { idx = i; break; }
    }
    if (idx < this->traits.get_options().size()) publish_state(idx);
}

// ---------------------------------------------------------------------------
// LuxpowerSNAButton – just delegates to parent
// ---------------------------------------------------------------------------
void LuxpowerSNAButton::press_action() {
    if (!parent_) return;
    switch (action_) {
        case Action::RESTART:    parent_->action_restart();      break;
        case Action::RESET_ALL:  parent_->action_reset_all();    break;
        case Action::SCAN_DONGLE:parent_->action_scan_dongle();  break;
        case Action::ARP_KICK_DONGLE: parent_->action_arp_kick_dongle(); break;
    }
}

// ---------------------------------------------------------------------------
// Hub button actions
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::action_restart() {
    ESP_LOGW(TAG, "Inverter RESTART – writing reg 11 = 128");
    queue_write(11, 128);
}

void LuxpowerSNAComponent::action_reset_all() {
    ESP_LOGW(TAG, "Inverter RESET ALL SETTINGS – writing reg 11 = 2");
    queue_write(11, 2);
}

// ---------------------------------------------------------------------------
// ARP kick (manual diagnostic, owner-triggered only – never called automatically)
//
// Some LUX dongles are reported to refuse every new local TCP connection until
// they are power-cycled, even though nothing else on the local port 8000 side
// changed. One theory: the dongle only resets its own network stack once it
// notices it has lost its path to the LuxPower cloud for a while. This action
// tests that without touching the router: it tells the dongle (and ONLY the
// dongle — a single unicast frame, nothing broadcast) that the default
// gateway now lives at our own MAC address, which black-holes its
// outbound-to-cloud traffic while leaving our own LAN-local polling of the
// dongle on port 8000 untouched (that never crosses the gateway). After a
// bounded window it always restores the real gateway MAC, whether or not
// anything else happened — never left to the dongle's own ARP cache timeout.
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::action_arp_kick_dongle() {
#ifdef USE_ESP32
    if (arp_kick_phase_ != ArpKickPhase::DONE) {
        ESP_LOGW(TAG, "ARP kick: already running, ignoring press");
        return;
    }
    if (host_.empty()) {
        ESP_LOGW(TAG, "ARP kick: no dongle host configured");
        return;
    }
    struct in_addr dongle_addr{};
    if (inet_pton(AF_INET, host_.c_str(), &dongle_addr) != 1) {
        ESP_LOGW(TAG, "ARP kick: host '%s' is not a plain IPv4 address", host_.c_str());
        return;
    }
    esp_netif_ip_info_t ip_info{};
    if (esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip_info) != ESP_OK
        || ip_info.gw.addr == 0) {
        ESP_LOGW(TAG, "ARP kick: could not read our own gateway IP");
        return;
    }
    if (esp_wifi_get_mac(WIFI_IF_STA, arp_kick_my_mac_) != ESP_OK) {
        ESP_LOGW(TAG, "ARP kick: could not read our own MAC");
        return;
    }
    arp_kick_dongle_ip_.addr = dongle_addr.s_addr;
    arp_kick_gw_ip_.addr     = ip_info.gw.addr;
    arp_kick_attempts_       = 0;
    arp_kick_phase_          = ArpKickPhase::RESOLVING;
    arp_kick_next_action_ms_ = millis();
    ESP_LOGW(TAG, "ARP kick: starting — will cut %s off its gateway for %u min, then restore",
             host_.c_str(), (unsigned) arp_kick_minutes_);
#else
    ESP_LOGW(TAG, "ARP kick: not supported on this platform");
#endif
}

#ifdef USE_ESP32
void LuxpowerSNAComponent::build_arp_reply_frame_(uint8_t *frame, const uint8_t *eth_dst,
                                                   const uint8_t *arp_sender_mac,
                                                   const ip4_addr_t &arp_sender_ip,
                                                   const ip4_addr_t &arp_target_ip) const {
    // Ethernet header: dst = the one host we're talking to, src = our REAL radio MAC
    // (never forged at layer 2 — only the ARP payload below carries the lie, or the fix).
    memcpy(frame + 0, eth_dst, 6);
    memcpy(frame + 6, arp_kick_my_mac_, 6);
    frame[12] = 0x08; frame[13] = 0x06;              // EtherType: ARP
    // ARP payload (28 bytes)
    frame[14] = 0x00; frame[15] = 0x01;              // htype: Ethernet
    frame[16] = 0x08; frame[17] = 0x00;              // ptype: IPv4
    frame[18] = 6; frame[19] = 4;                    // hlen, plen
    frame[20] = 0x00; frame[21] = 0x02;              // opcode: reply
    memcpy(frame + 22, arp_sender_mac, 6);
    memcpy(frame + 28, &arp_sender_ip.addr, 4);
    memcpy(frame + 32, eth_dst, 6);
    memcpy(frame + 38, &arp_target_ip.addr, 4);
}

void LuxpowerSNAComponent::tick_arp_kick_(uint32_t now) {
    if (arp_kick_phase_ == ArpKickPhase::DONE) return;
    if ((int32_t)(now - arp_kick_next_action_ms_) < 0) return;

    switch (arp_kick_phase_) {
    case ArpKickPhase::RESOLVING: {
        struct netif *nif = netif_default;
        struct eth_addr *gw_eth = nullptr, *dongle_eth = nullptr;
        const ip4_addr_t *ip_ret = nullptr;
        bool gw_ok = nif && etharp_find_addr(nif, &arp_kick_gw_ip_, &gw_eth, &ip_ret) >= 0;
        bool dg_ok = nif && etharp_find_addr(nif, &arp_kick_dongle_ip_, &dongle_eth, &ip_ret) >= 0;
        if (gw_ok && dg_ok) {
            memcpy(arp_kick_gw_mac_, gw_eth->addr, 6);
            memcpy(arp_kick_dongle_mac_, dongle_eth->addr, 6);
            arp_kick_phase_          = ArpKickPhase::SPOOFING;
            arp_kick_deadline_ms_    = now + arp_kick_minutes_ * 60UL * 1000UL;
            arp_kick_sent_           = 0;
            arp_kick_next_action_ms_ = now;
            ESP_LOGW(TAG, "ARP kick: resolved MACs, spoofing dongle's gateway entry now");
        } else {
            if (++arp_kick_attempts_ > ARP_KICK_MAX_ATTEMPTS) {
                ESP_LOGW(TAG, "ARP kick: aborted — could not resolve MACs (gw=%d dongle=%d)",
                         (int) gw_ok, (int) dg_ok);
                arp_kick_phase_ = ArpKickPhase::DONE;
                return;
            }
            // Nudge lwIP into resolving both: a tiny, harmless UDP datagram to each
            // forces a normal ARP lookup, which lwIP then caches on its own — no
            // need for us to build or sniff ARP requests ourselves.
            int s = socket(AF_INET, SOCK_DGRAM, 0);
            if (s >= 0) {
                struct sockaddr_in a{};
                a.sin_family = AF_INET;
                a.sin_port   = htons(1);
                if (!gw_ok) { a.sin_addr.s_addr = arp_kick_gw_ip_.addr;
                              sendto(s, "", 0, 0, (struct sockaddr *) &a, sizeof(a)); }
                if (!dg_ok) { a.sin_addr.s_addr = arp_kick_dongle_ip_.addr;
                              sendto(s, "", 0, 0, (struct sockaddr *) &a, sizeof(a)); }
                close(s);
            }
            arp_kick_next_action_ms_ = now + 2000;
        }
        break;
    }
    case ArpKickPhase::SPOOFING: {
        uint8_t frame[42];
        // ARP reply: "the gateway's IP now lives at OUR mac" — sent unicast, only
        // the dongle ever sees this frame; nothing else on the LAN is touched.
        build_arp_reply_frame_(frame, arp_kick_dongle_mac_, arp_kick_my_mac_,
                                arp_kick_gw_ip_, arp_kick_dongle_ip_);
        esp_wifi_internal_tx(WIFI_IF_STA, frame, sizeof(frame));
        arp_kick_sent_++;
        if ((int32_t)(now - arp_kick_deadline_ms_) >= 0) {
            arp_kick_phase_          = ArpKickPhase::RESTORING;
            arp_kick_restore_count_  = 0;
            arp_kick_next_action_ms_ = now;
            ESP_LOGW(TAG, "ARP kick: %u min window over (%u frames sent) — restoring real gateway",
                     (unsigned) arp_kick_minutes_, (unsigned) arp_kick_sent_);
        } else {
            arp_kick_next_action_ms_ = now + ARP_KICK_SEND_MS;
        }
        break;
    }
    case ArpKickPhase::RESTORING: {
        uint8_t frame[42];
        // Corrective ARP reply with the REAL gateway MAC — always sent, win or lose,
        // so the dongle's cache is fixed immediately rather than left to time out.
        build_arp_reply_frame_(frame, arp_kick_dongle_mac_, arp_kick_gw_mac_,
                                arp_kick_gw_ip_, arp_kick_dongle_ip_);
        esp_wifi_internal_tx(WIFI_IF_STA, frame, sizeof(frame));
        if (++arp_kick_restore_count_ >= ARP_KICK_RESTORE_N) {
            arp_kick_phase_ = ArpKickPhase::DONE;
            ESP_LOGW(TAG, "ARP kick: done, dongle's gateway entry restored");
        } else {
            arp_kick_next_action_ms_ = now + 500;
        }
        break;
    }
    default:
        arp_kick_phase_ = ArpKickPhase::DONE;
        break;
    }
}
#endif  // USE_ESP32

// ---------------------------------------------------------------------------
// LuxpowerSNATime
// ---------------------------------------------------------------------------
void LuxpowerSNATime::on_hold_update(const uint16_t *hold_regs) {
    if (register_addr_ >= 240 || !parent_ || !parent_->hold_ready(register_addr_)) return;
    uint16_t raw = hold_regs[register_addr_];
    uint8_t hour   = raw & 0x00FF;
    uint8_t minute = (raw >> 8) & 0xFF;
    if (hour > 23) hour = 0;
    if (minute > 59) minute = 0;
    char buf[6];
    snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned) hour, (unsigned) minute);
    if (this->has_state() && this->state == buf) return;
    this->publish_state(buf);
}

void LuxpowerSNATime::control(const std::string &value) {
    if (!parent_ || register_addr_ >= 240) return;
    if (!parent_->hold_ready(register_addr_)) {
        ESP_LOGW(TAG, "Time reg=%u not read from the inverter yet, write refused", register_addr_);
        return;
    }
    unsigned hour = 99, minute = 99;
    if (value.size() != 5 || value[2] != ':' || sscanf(value.c_str(), "%2u:%2u", &hour, &minute) != 2 ||
        hour > 23 || minute > 59) {
        ESP_LOGW(TAG, "Time '%s' invalid, expected HH:MM (00:00-23:59)", value.c_str());
        return;
    }
    uint16_t encoded = encode_((uint8_t) hour, (uint8_t) minute);
    ESP_LOGI(TAG, "Set time reg=%u -> %02u:%02u (raw=0x%04X)", register_addr_, hour, minute, encoded);
    parent_->queue_write(register_addr_, encoded);
    this->publish_state(value);
}

// ===========================================================================
// SCAN – batched parallel connect + protocol verification
// ===========================================================================

void LuxpowerSNAComponent::action_scan_dongle() {
    ESP_LOGI(TAG, "Scan button pressed (scanning_=%d dongle_len=%u inv_len=%u)",
             (int)scanning_.load(),
             (unsigned)dongle_serial_.size(),
             (unsigned)inverter_serial_.size());

    if (scanning_.load()) {
        ESP_LOGW(TAG, "Scan already in progress, ignoring");
        return;
    }

    if (dongle_serial_.size() != 10) {
        ESP_LOGW(TAG, "Cannot scan: dongle_serial not configured (need 10 chars, got %u)",
                 (unsigned)dongle_serial_.size());
        pub(scan_status_text_, "Error: set dongle serial first");
        return;
    }
    if (inverter_serial_.size() != 10) {
        ESP_LOGW(TAG, "Cannot scan: inverter_serial not configured (need 10 chars, got %u)",
                 (unsigned)inverter_serial_.size());
        pub(scan_status_text_, "Error: set inverter serial first");
        return;
    }

    esp_netif_ip_info_t ip_info{};
    uint8_t a = 192, b = 168, c = 1, self_octet = 0;
    if (esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip_info) == ESP_OK
        && ip_info.ip.addr != 0) {
        a          = ip4_addr1(&ip_info.ip);
        b          = ip4_addr2(&ip_info.ip);
        c          = ip4_addr3(&ip_info.ip);
        self_octet = ip4_addr4(&ip_info.ip);
    } else {
        ESP_LOGW(TAG, "Cannot read STA IP, falling back to 192.168.1.0/24");
    }

    close_socket_();

    scanning_            = true;
    scan_abort_          = false;
    scan_result_pending_ = false;
    scan_found_          = false;
    scan_progress_       = 0;
    scan_heartbeat_ms_   = millis();
    deferred_apply_      = false;
    found_ip_buf_[0]     = '\0';
    last_scan_ui_ms_     = millis();

    pub(scan_status_text_, "Scanning...");
    ESP_LOGI(TAG, "Starting dongle scan on %u.%u.%u.0/24 port %u", a, b, c, port_);

    ScanParams *params = new ScanParams{a, b, c, self_octet, port_, this};

    // 8 KB stack: fd_set + batch array + probe buffers, with margin.
    // On dual-core parts, pin to core 1 so the scan never starves the ESPHome
    // main loop running on core 0.
#if defined(portNUM_PROCESSORS) && portNUM_PROCESSORS > 1
    BaseType_t ret = xTaskCreatePinnedToCore(
        scan_task_fn_, "lux_scan", 8192, params, 2, nullptr, 1);
#else
    BaseType_t ret = xTaskCreate(
        scan_task_fn_, "lux_scan", 8192, params, 2, nullptr);
#endif

    if (ret != pdPASS) {
        ESP_LOGE(TAG, "xTaskCreate failed for lux_scan");
        delete params;
        scanning_ = false;
        pub(scan_status_text_, "Error: task create failed");
    }
}

void LuxpowerSNAComponent::scan_task_fn_(void *param) {
    ScanParams *p = static_cast<ScanParams *>(param);
    LuxpowerSNAComponent *self = p->hub;
    uint8_t  a          = p->a;
    uint8_t  b          = p->b;
    uint8_t  c          = p->c;
    uint8_t  self_octet = p->self_octet;
    uint16_t port       = p->port;
    delete p;

    self->do_scan_(a, b, c, self_octet, port);
    vTaskDelete(nullptr);
}

// ---------------------------------------------------------------------------
// probe_lux_ — the actual identity check.
//
// Connecting successfully to port 8000 proves nothing: routers, cameras, NAS
// boxes and other ESP devices happily accept connections there. We therefore
// send a real READ_INPUT request and require:
//   1. a reply that starts with the LuxPower frame prefix A1 1A, and
//   2. a dongle serial in the header that matches ours.
// Only then do we call it a match.
// ---------------------------------------------------------------------------
bool LuxpowerSNAComponent::probe_lux_(const char *ip, uint16_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        ESP_LOGD(TAG, "[lux_scan] probe: socket() failed (errno=%d)", errno);
        return false;
    }

    int nb = 1;
    ioctl(fd, FIONBIO, &nb);

    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        close(fd);
        return false;
    }
    connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));

    // Generous connect window here — we already know the port is open, and a
    // false negative at this stage is expensive.
    fd_set wfds, efds;
    FD_ZERO(&wfds); FD_ZERO(&efds);
    FD_SET(fd, &wfds); FD_SET(fd, &efds);
    struct timeval tv{0, 800000};
    if (::select(fd + 1, nullptr, &wfds, &efds, &tv) <= 0 || !FD_ISSET(fd, &wfds)) {
        close(fd);
        return false;
    }
    int err = 0;
    socklen_t el = sizeof(err);
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
    if (err != 0) {
        close(fd);
        return false;
    }

    uint8_t pkt[38];
    build_read_input_packet_(pkt, dongle_serial_.c_str(),
                             inverter_serial_.c_str(), 0, 40);
    if (send(fd, pkt, sizeof(pkt), 0) != (int) sizeof(pkt)) {
        close(fd);
        return false;
    }

    uint8_t  buf[64];
    size_t   have  = 0;
    bool     ok    = false;
    uint32_t start = millis();

    while (millis() - start < LUX_SCAN_VERIFY_TIMEOUT && have < sizeof(buf)) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        struct timeval rt{0, 100000};
        int s = ::select(fd + 1, &rfds, nullptr, nullptr, &rt);
        if (s < 0) break;
        if (s == 0) continue;

        int n = recv(fd, buf + have, sizeof(buf) - have, 0);
        if (n <= 0) {
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue;
            break;   // peer closed or hard error
        }
        have += (size_t) n;

        // Header is 20 bytes; the dongle serial sits at offset 8..17.
        if (have >= 18) {
            if (buf[0] == 0xA1 && buf[1] == 0x1A) {
                if (memcmp(buf + 8, dongle_serial_.c_str(), 10) == 0) {
                    ok = true;
                } else {
                    char other[11] = {};
                    memcpy(other, buf + 8, 10);
                    ESP_LOGW(TAG, "[lux_scan] %s is a Lux dongle but serial is '%s', "
                                  "expected '%s'", ip, other, dongle_serial_.c_str());
                }
            } else {
                ESP_LOGD(TAG, "[lux_scan] %s replied but is not a Lux dongle", ip);
            }
            break;
        }
    }

    close(fd);
    return ok;
}

// ---------------------------------------------------------------------------
// do_scan_ — runs on the FreeRTOS scan task. Never touches ESPHome entities.
// ---------------------------------------------------------------------------
void LuxpowerSNAComponent::do_scan_(uint8_t a, uint8_t b, uint8_t c,
                                    uint8_t self_octet, uint16_t port) {
    char ipbuf[20];
    scan_found_        = false;
    found_ip_buf_[0]   = '\0';
    scan_progress_     = 0;
    scan_heartbeat_ms_ = millis();

    auto finish = [&](bool found) {
        scan_found_ = found;
        __sync_synchronize();   // publish found_ip_buf_ before the flag
        scan_result_pending_ = true;
    };

    // The dongle accepts ONE TCP client at a time. action_scan_dongle() just
    // closed our socket, but the dongle needs a moment to actually tear the
    // session down — probing too early makes it refuse US, which is exactly the
    // "sometimes not found" symptom.
    vTaskDelay(pdMS_TO_TICKS(LUX_SCAN_SETTLE_MS));
    scan_heartbeat_ms_ = millis();

    // Fast path: the host we already know is usually still correct. Verifying it
    // first turns the common case into a ~2 second operation.
    if (!host_.empty()) {
        ESP_LOGI(TAG, "[lux_scan] Verifying current host %s first", host_.c_str());
        if (probe_lux_(host_.c_str(), port)) {
            snprintf(found_ip_buf_, sizeof(found_ip_buf_), "%s", host_.c_str());
            ESP_LOGI(TAG, "[lux_scan] Current host confirmed, no sweep needed");
            finish(true);
            return;
        }
        ESP_LOGI(TAG, "[lux_scan] Current host did not answer, sweeping subnet");
        scan_heartbeat_ms_ = millis();
    }

    struct Probe { int fd; uint8_t octet; };
    Probe    batch[LUX_SCAN_BATCH];
    uint16_t next           = 1;
    uint16_t socket_starved = 0;

    while (next <= 254) {
        if (scan_abort_.load()) {
            ESP_LOGW(TAG, "[lux_scan] Abort requested, exiting");
            finish(false);
            return;
        }

        // ---- Open a batch of non-blocking connects ------------------------
        uint8_t n     = 0;
        int     maxfd = -1;
        fd_set  wfds, efds;
        FD_ZERO(&wfds); FD_ZERO(&efds);

        while (n < LUX_SCAN_BATCH && next <= 254) {
            uint8_t oct = (uint8_t) next;
            if (oct == self_octet) { next++; continue; }

            int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (fd < 0) break;   // lwip pool exhausted — fire what we have

            int nb = 1;
            ioctl(fd, FIONBIO, &nb);

            struct sockaddr_in addr{};
            addr.sin_family      = AF_INET;
            addr.sin_port        = htons(port);
            addr.sin_addr.s_addr = htonl(((uint32_t) a << 24) | ((uint32_t) b << 16) |
                                         ((uint32_t) c << 8)  | (uint32_t) oct);
            connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));

            FD_SET(fd, &wfds);
            FD_SET(fd, &efds);
            if (fd > maxfd) maxfd = fd;
            batch[n++] = Probe{fd, oct};
            next++;
        }

        if (n == 0) {
            // Could not obtain a single socket. Back off and retry rather than
            // spinning (the old code did `i--` and hammered socket() forever).
            if (++socket_starved > 100) {   // ~5 s with no socket at all
                ESP_LOGE(TAG, "[lux_scan] No sockets available, aborting scan. "
                              "Consider raising CONFIG_LWIP_MAX_SOCKETS or "
                              "lowering LUX_SCAN_BATCH.");
                finish(false);
                return;
            }
            scan_heartbeat_ms_ = millis();
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        socket_starved = 0;

        // ---- Wait once for the whole batch --------------------------------
        struct timeval tv{0, (long)(LUX_SCAN_CONNECT_TIMEOUT * 1000)};
        ::select(maxfd + 1, nullptr, &wfds, &efds, &tv);

        uint8_t candidates[LUX_SCAN_BATCH];
        uint8_t nc = 0;
        for (uint8_t i = 0; i < n; i++) {
            bool open_ = false;
            if (FD_ISSET(batch[i].fd, &wfds)) {
                int err = 0;
                socklen_t el = sizeof(err);
                getsockopt(batch[i].fd, SOL_SOCKET, SO_ERROR, &err, &el);
                open_ = (err == 0);
            }
            close(batch[i].fd);   // free the fd before we start verifying
            if (open_) candidates[nc++] = batch[i].octet;
        }

        scan_progress_     = (next > 254) ? 254 : next;
        scan_heartbeat_ms_ = millis();

        // ---- Verify candidates one at a time -------------------------------
        for (uint8_t i = 0; i < nc; i++) {
            snprintf(ipbuf, sizeof(ipbuf), "%u.%u.%u.%u", a, b, c, candidates[i]);
            ESP_LOGI(TAG, "[lux_scan] Port %u open at %s — verifying protocol",
                     port, ipbuf);
            if (probe_lux_(ipbuf, port)) {
                ESP_LOGI(TAG, "[lux_scan] Dongle CONFIRMED at %s", ipbuf);
                snprintf(found_ip_buf_, sizeof(found_ip_buf_), "%s", ipbuf);
                finish(true);
                return;
            }
            scan_heartbeat_ms_ = millis();
            if (scan_abort_.load()) {
                finish(false);
                return;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(5));   // yield to WiFi / lwip
    }

    ESP_LOGW(TAG, "[lux_scan] Scan complete: no dongle found on %u.%u.%u.0/24 port %u",
             a, b, c, port);
    finish(false);
}

// ---------------------------------------------------------------------------
// NVS host persistence
// ---------------------------------------------------------------------------
static const uint32_t LUX_HOST_PREF_KEY = 0x4C555848UL;  // "LUXH"

void LuxpowerSNAComponent::save_host_prefs_() {
    char buf[64] = {};
    strncpy(buf, host_.c_str(), sizeof(buf) - 1);
    auto pref = global_preferences->make_preference<char[64]>(LUX_HOST_PREF_KEY, true);
    pref.save(&buf);
    global_preferences->sync();
    ESP_LOGI(TAG, "Host saved to NVS: %s", buf);
}

void LuxpowerSNAComponent::load_host_prefs_() {
    char buf[64] = {};
    auto pref = global_preferences->make_preference<char[64]>(LUX_HOST_PREF_KEY, true);
    if (pref.load(&buf) && buf[0] != '\0') {
        host_ = std::string(buf);
        ESP_LOGI(TAG, "Host loaded from NVS: %s", host_.c_str());
    }
}

void LuxpowerSNAComponent::apply_scanned_host_(const std::string &ip) {
    ESP_LOGI(TAG, "Applying scanned host: %s", ip.c_str());
    this->set_host(ip);
    if (this->is_config_ready()) {
        this->reconnect();
    }
}

}  // namespace luxpower_sna
}  // namespace esphome