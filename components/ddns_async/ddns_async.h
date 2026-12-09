#pragma once

#include <atomic>
#include <string>

#include "esphome/core/component.h"

namespace esphome {
namespace ddns_async {

// Dynamic-DNS updater that never blocks the ESPHome main loop.
//
// ESPHome's http_request.get is synchronous: DNS + connect + reply (~0.7 s,
// up to the timeout) stall jk_modbus, CAN and MQTT. Here the request runs in a
// short-lived FreeRTOS task (plain lwip sockets, HTTP/1.0, no TLS) and the main
// loop only starts it. The URL carries the token, so it is never logged.
class DdnsAsync : public Component {
 public:
  void set_url(const std::string &url) { this->url_ = url; }
  void set_interval_ms(uint32_t v) { this->interval_ms_ = v; }
  void set_timeout_ms(uint32_t v) { this->timeout_ms_ = v; }
  void set_first_delay_ms(uint32_t v) { this->first_delay_ms_ = v; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Start one update now (ignored if one is already running or Wi-Fi is down).
  void update_now();

 protected:
  static void task_fn_(void *arg);
  void run_once_();
  void tick_();

  std::string url_;
  std::string host_;
  std::string path_;
  uint16_t port_{80};
  uint32_t interval_ms_{600000};
  uint32_t timeout_ms_{8000};
  uint32_t first_delay_ms_{60000};
  bool url_ok_{false};
  std::atomic<bool> running_{false};
};

}  // namespace ddns_async
}  // namespace esphome
