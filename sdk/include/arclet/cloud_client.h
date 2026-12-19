#pragma once
#include <arclet/arclet.h>
#include <arclet/database_abi.h>
#include <string.h>

namespace arc::detail {
// The client behind arc::Database and arc::Files: one active request per game. Call poll()
// from ticks, never wait on the radio. The OS copies uploads before begin returns; read
// into your own buffers.
template <class Self, const ArcCloudApi *ArcSys::*Api, uint32_t MaxBytes, uint32_t MinPut>
class CloudClient {
 public:
  ArcDatabaseResult result{};
  CloudClient() = default;
  CloudClient(const CloudClient &) = delete;
  CloudClient &operator=(const CloudClient &) = delete;

  bool available() const { return api() != nullptr; }
  bool busy() const { return state_ != Idle; }
  int32_t get(const char *collection, const char *key) {
    return begin(ARC_DATABASE_GET, collection, key, 0, 0, nullptr, 0);
  }
  int32_t erase(const char *collection, const char *key, uint32_t schema, uint64_t revision) {
    return begin(ARC_DATABASE_DELETE, collection, key, schema, revision, nullptr, 0);
  }
  int32_t poll() {
    if (state_ != Waiting) return ARC_DATABASE_INVALID;
    ArcDatabaseResult r{};
    const auto code = api()->poll(&r);
    if (!code) return 0;
    state_ = Idle;
    if (code != 200 && code != 204) return code;
    result = r;
    const bool removed = code == 204 && method_ == ARC_DATABASE_DELETE;
    if (result.reserved || result.length > MaxBytes || (!removed && (!result.schema || !result.revision)) ||
        (removed && (result.schema || result.revision)) || (code == 200) != (result.length != 0)) {
      api()->cancel();
      return ARC_DATABASE_PROTOCOL;
    }
    if (result.length) state_ = Reading;
    return code;
  }
  int32_t read(void *out, size_t capacity) {
    if (state_ != Reading || !out || !capacity) return ARC_DATABASE_INVALID;
    const size_t left = result.length - offset_;
    const auto n = api()->read(offset_, out, uint32_t(capacity < left ? capacity : left));
    if (n <= 0 || size_t(n) > capacity || size_t(n) + offset_ > result.length) {
      cancel();
      return n < 0 ? n : ARC_DATABASE_PROTOCOL;
    }
    offset_ += uint32_t(n);
    if (offset_ == result.length) state_ = Idle;
    return n;
  }
  bool cancel() {
    if (state_ == Idle) return false;
    state_ = Idle;
    return api()->cancel() == 0;
  }

 protected:
  int32_t begin(uint8_t method, const char *collection, const char *key, uint32_t schema, uint64_t revision,
                const void *data, size_t len) {
    Self::mark();
    if (!available()) return ARC_DATABASE_UNAVAILABLE;
    if (state_ != Idle) return ARC_DATABASE_BUSY;
    if (len > MaxBytes || (method == ARC_DATABASE_PUT && (!data || len < MinPut)) ||
        (method != ARC_DATABASE_GET && !schema) || (method == ARC_DATABASE_DELETE && !revision))
      return ARC_DATABASE_INVALID;
    ArcDatabaseRequest request{};
    request.method = method;
    request.schema = schema;
    request.revision = revision;
    request.length = uint16_t(len);
    if (!copy(request.collection, collection) || !copy(request.key, key)) return ARC_DATABASE_INVALID;
    result = {};
    offset_ = 0;
    method_ = method;
    if (const auto status = api()->begin(&request)) return status;
    state_ = Waiting;
    if (len) {
      if (const auto status = api()->write(0, data, uint32_t(len))) {
        cancel();
        return status;
      }
    }
    return 0;
  }

 private:
  enum State : uint8_t { Idle, Waiting, Reading };
  State state_ = Idle;
  uint32_t offset_ = 0;
  uint8_t method_ = 0;
  static const ArcCloudApi *api() { return sys().*Api; }
  template <size_t N>
  static bool copy(char (&dst)[N], const char *src) {
    if (!src) return false;
    size_t i = 0;
    for (; i < N && src[i]; ++i) dst[i] = src[i];
    return i > 0 && i < N;
  }
};
}  // namespace arc::detail
