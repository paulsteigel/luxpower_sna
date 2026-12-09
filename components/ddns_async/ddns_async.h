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
// FreeRTOS task (plain lwip sockets, HTTP/1.0, no TLS). The task is created
// ONCE and lives forever (it sleeps between updates): creating and deleting a
// 5 KB task every 10 minutes cost a 6 KB heap dip each time and a few bytes of
// permanent loss per cycle (9 Dec 2026 heap trend on homehna). The URL carries
// the token, so it is never logged.
class DdnsAsync : public Component {
 public:
  void set_url(const std::string &url) { this->url_ = url; }
  void set_interval_ms(uint32_t v) { this->interval_ms_ = v; }
  void set_timeout_ms(uint32_t v) { this->timeout_ms_ = v; }
  void set_first_delay_ms(uint32_t v) { this->first_delay_ms_ = v; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Ask the task to run one update now (ignored if Wi-Fi is down).
  void update_now();

 protected:
  static void task_fn_(void *arg);
  void run_once_();
  void task_loop_();

  std::string url_;
  std::string host_;
  std::string path_;
  uint16_t port_{80};
  uint32_t interval_ms_{600000};
  uint32_t timeout_ms_{8000};
  uint32_t first_delay_ms_{60000};
  bool url_ok_{false};
  void *task_{nullptr};  // TaskHandle_t, kept opaque so the header needs no FreeRTOS include
};

}  // namespace ddns_async
}  // namespace esphome
