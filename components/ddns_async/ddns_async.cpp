#include "ddns_async.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/network/util.h"

#ifdef USE_ESP32
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <lwip/sockets.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#endif

namespace esphome {
namespace ddns_async {

static const char *const TAG = "ddns_async";

void DdnsAsync::setup() {
  // http://host[:port]/path?query
  const std::string prefix = "http://";
  if (this->url_.compare(0, prefix.size(), prefix) != 0) {
    ESP_LOGE(TAG, "URL must start with http://");
    this->mark_failed();
    return;
  }
  std::string rest = this->url_.substr(prefix.size());
  size_t slash = rest.find('/');
  std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
  this->path_ = slash == std::string::npos ? "/" : rest.substr(slash);
  size_t colon = hostport.find(':');
  if (colon == std::string::npos) {
    this->host_ = hostport;
    this->port_ = 80;
  } else {
    this->host_ = hostport.substr(0, colon);
    this->port_ = (uint16_t) atoi(hostport.substr(colon + 1).c_str());
  }
  if (this->host_.empty() || this->port_ == 0) {
    ESP_LOGE(TAG, "Bad URL host/port");
    this->mark_failed();
    return;
  }
  this->url_ok_ = true;

#ifdef USE_ESP32
  // One persistent task: first update shortly after boot (Wi-Fi + DNS up), then
  // every interval. Same stack as before (5 KB), allocated once.
  TaskHandle_t th = nullptr;
  BaseType_t ok = xTaskCreate(&DdnsAsync::task_fn_, "ddns", 5120, this, 1, &th);
  if (ok != pdPASS) {
    ESP_LOGW(TAG, "could not start update task (low memory?)");
    this->mark_failed();
    return;
  }
  this->task_ = th;
#endif
}

void DdnsAsync::dump_config() {
  ESP_LOGCONFIG(TAG, "DDNS (async, non-blocking):");
  ESP_LOGCONFIG(TAG, "  Host: %s:%u", this->host_.c_str(), (unsigned) this->port_);
  ESP_LOGCONFIG(TAG, "  Interval: %u s, timeout: %u ms", (unsigned) (this->interval_ms_ / 1000),
                (unsigned) this->timeout_ms_);
}

void DdnsAsync::update_now() {
#ifdef USE_ESP32
  if (this->task_ != nullptr) xTaskNotifyGive(static_cast<TaskHandle_t>(this->task_));
#endif
}

void DdnsAsync::task_fn_(void *arg) {
  static_cast<DdnsAsync *>(arg)->task_loop_();
  vTaskDelete(nullptr);  // not reached
}

void DdnsAsync::task_loop_() {
#ifdef USE_ESP32
  // Wait first_delay (or an early update_now()), then run, then wait interval.
  uint32_t wait_ms = this->first_delay_ms_;
  uint32_t cycle = 0;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms));
    wait_ms = this->interval_ms_;
    if (!network::is_connected()) continue;

    const uint32_t before = esp_get_free_heap_size();
    this->run_once_();
    const uint32_t after = esp_get_free_heap_size();
    // Leak probe: the task stack is already allocated, so before/after differ
    // only by what one update failed to give back (plus noise from other tasks).
    // Logged at WARN so it reaches the MQTT debug topic; limited to the first
    // 48 cycles (8 h).
    if (++cycle <= 48) {
      ESP_LOGW(TAG, "heap probe #%u: before=%u after=%u delta=%d stack_hwm=%u B", (unsigned) cycle,
               (unsigned) before, (unsigned) after, (int) after - (int) before,
               (unsigned) uxTaskGetStackHighWaterMark(nullptr));
    }
  }
#endif
}

#ifdef USE_ESP32
void DdnsAsync::run_once_() {
  const uint32_t t0 = millis();

  struct addrinfo hints {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = nullptr;
  char portstr[8];
  snprintf(portstr, sizeof(portstr), "%u", (unsigned) this->port_);
  int gai = getaddrinfo(this->host_.c_str(), portstr, &hints, &res);
  if (gai != 0 || res == nullptr) {
    ESP_LOGW(TAG, "DNS lookup of %s failed (err=%d) after %u ms", this->host_.c_str(), gai,
             (unsigned) (millis() - t0));
    if (res != nullptr) freeaddrinfo(res);
    return;
  }

  int fd = socket(res->ai_family, res->ai_socktype, 0);
  if (fd < 0) {
    ESP_LOGW(TAG, "socket() failed errno=%d", errno);
    freeaddrinfo(res);
    return;
  }
  int nb = 1;
  ioctl(fd, FIONBIO, &nb);

  int rc = connect(fd, res->ai_addr, res->ai_addrlen);
  freeaddrinfo(res);
  if (rc != 0 && errno != EINPROGRESS) {
    ESP_LOGW(TAG, "connect() failed errno=%d", errno);
    close(fd);
    return;
  }
  if (rc != 0) {
    fd_set wfds, efds;
    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    FD_SET(fd, &wfds);
    FD_SET(fd, &efds);
    struct timeval tv;
    tv.tv_sec = this->timeout_ms_ / 1000;
    tv.tv_usec = (this->timeout_ms_ % 1000) * 1000;
    int s = ::select(fd + 1, nullptr, &wfds, &efds, &tv);
    int err = 0;
    socklen_t el = sizeof(err);
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
    if (s <= 0 || err != 0) {
      ESP_LOGW(TAG, "connect to %s %s (err=%d) after %u ms", this->host_.c_str(),
               s == 0 ? "timed out" : "failed", err, (unsigned) (millis() - t0));
      close(fd);
      return;
    }
  }

  std::string req = "GET " + this->path_ + " HTTP/1.0\r\nHost: " + this->host_ +
                    "\r\nUser-Agent: esphome-ddns\r\nConnection: close\r\n\r\n";
  size_t sent = 0;
  while (sent < req.size()) {
    int n = send(fd, req.data() + sent, req.size() - sent, 0);
    if (n > 0) {
      sent += (size_t) n;
    } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && (millis() - t0) < this->timeout_ms_) {
      vTaskDelay(pdMS_TO_TICKS(20));
    } else {
      ESP_LOGW(TAG, "send() failed errno=%d", errno);
      close(fd);
      return;
    }
  }

  char buf[160];
  size_t have = 0;
  while (have < sizeof(buf) - 1 && (millis() - t0) < this->timeout_ms_) {
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(fd, &rfds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 200000;
    int s = ::select(fd + 1, &rfds, nullptr, nullptr, &tv);
    if (s < 0) break;
    if (s == 0) continue;
    int n = recv(fd, buf + have, sizeof(buf) - 1 - have, 0);
    if (n > 0) {
      have += (size_t) n;
      if (memchr(buf, '\n', have) != nullptr) break;  // status line is enough
    } else if (n == 0) {
      break;
    } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
      break;
    }
  }
  close(fd);
  buf[have] = '\0';

  int status = 0;
  if (have >= 12 && strncmp(buf, "HTTP/", 5) == 0) status = atoi(buf + 9);
  const unsigned took = (unsigned) (millis() - t0);
  if (status >= 200 && status < 300) {
    ESP_LOGI(TAG, "update ok status=%d in %u ms (background task, main loop not blocked)", status, took);
  } else {
    ESP_LOGW(TAG, "update failed status=%d after %u ms", status, took);
  }
}
#else
void DdnsAsync::run_once_() {}
#endif

}  // namespace ddns_async
}  // namespace esphome
