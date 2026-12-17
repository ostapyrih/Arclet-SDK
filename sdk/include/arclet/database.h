#pragma once
#include <arclet/arclet.h>
#include <arclet/database_abi.h>
#include <string.h>

namespace arc {
// One active request per game. Call poll() from ticks, never wait on the radio.
// The OS copies uploads before put() returns; read into your own buffers.
class Database {
 public:
  ArcDatabaseResult result{};
  Database() = default;
  Database(const Database &) = delete;
  Database &operator=(const Database &) = delete;

  bool available() const {
    const auto *c = sys().caps ? sys().caps() : nullptr;
    return sys().local && c && (c->flags & ARC_CAP_CLOUD_DATABASE);
  }
  bool busy() const { return state_ != Idle; }
  int32_t get(const char *collection, const char *key) {
    return begin(ARC_DATABASE_GET, collection, key, 0, 0, nullptr, 0);
  }
  // Revision 0 creates a row; otherwise use the exact positive revision returned
  // by a prior read/write. On 409 the caller resolves and explicitly tries again.
  int32_t put(const char *collection, const char *key, uint32_t schema,
              uint64_t revision, const char *json, size_t length) {
    return begin(ARC_DATABASE_PUT, collection, key, schema, revision, json, length);
  }
  int32_t erase(const char *collection, const char *key, uint32_t schema, uint64_t revision) {
    return begin(ARC_DATABASE_DELETE, collection, key, schema, revision, nullptr, 0);
  }
  int32_t poll() {
    if (state_ != Waiting) return ARC_DATABASE_INVALID;
    ArcLocal msg{};
    const auto code = sys().local(ARC_CLOUD_DATABASE_POLL, 0, &msg);
    if (!code) return 0;
    state_ = Idle;
    if (code != 200 && code != 204) return code;
    if (msg.size != sizeof result) {
      sys().local(ARC_CLOUD_DATABASE_CANCEL, 0, &msg);
      return ARC_DATABASE_PROTOCOL;
    }
    memcpy(&result, msg.data, sizeof result);
    const bool removed = code == 204 && method_ == ARC_DATABASE_DELETE;
    if (result.reserved || result.length > ARC_DATABASE_MAX_JSON ||
        (!removed && (!result.schema || !result.revision)) ||
        (removed && (result.schema || result.revision)) || (code == 200) != (result.length != 0)) {
      sys().local(ARC_CLOUD_DATABASE_CANCEL, 0, &msg);
      return ARC_DATABASE_PROTOCOL;
    }
    if (result.length) state_ = Reading;
    return code;
  }
  int32_t read(char *out, size_t capacity) {
    if (state_ != Reading || !out || !capacity) return ARC_DATABASE_INVALID;
    const auto wanted = capacity > ARC_LOCAL_MAX ? size_t(ARC_LOCAL_MAX) : capacity;
    ArcLocal msg{};
    msg.size = uint8_t(wanted);
    const auto n = sys().local(ARC_CLOUD_DATABASE_READ, offset_, &msg);
    if (n <= 0 || size_t(n) > wanted || size_t(n) + offset_ > result.length || n != msg.size) {
      cancel();
      return n < 0 ? n : ARC_DATABASE_PROTOCOL;
    }
    memcpy(out, msg.data, size_t(n));
    offset_ += uint16_t(n);
    if (offset_ == result.length) state_ = Idle;
    return n;
  }
  bool cancel() {
    if (state_ == Idle) return false;
    ArcLocal msg{};
    state_ = Idle;
    return sys().local(ARC_CLOUD_DATABASE_CANCEL, 0, &msg) == 0;
  }
 private:
  enum State : uint8_t { Idle, Waiting, Reading };
  State state_ = Idle;
  uint16_t offset_ = 0;
  uint8_t method_ = 0;
  template<size_t N> static bool copy(char (&dst)[N], const char *src) {
    if (!src) return false;
    size_t i = 0;
    for (; i < N && src[i]; ++i) dst[i] = src[i];
    return i > 0 && i < N;
  }
  int32_t begin(uint8_t method, const char *collection, const char *key, uint32_t schema,
                uint64_t revision, const char *data, size_t len) {
    ARCLET_MARK_USE(cloud_database);
    if (!available()) return ARC_DATABASE_UNAVAILABLE;
    if (state_ != Idle) return ARC_DATABASE_BUSY;
    if (len > ARC_DATABASE_MAX_JSON || (method == ARC_DATABASE_PUT && (!data || len < 2)) ||
        (method != ARC_DATABASE_GET && !schema) || (method == ARC_DATABASE_DELETE && !revision))
      return ARC_DATABASE_INVALID;
    ArcDatabaseRequest request{};
    request.method = method; request.schema = schema; request.revision = revision;
    request.length = uint16_t(len);
    if (!copy(request.collection, collection) || !copy(request.key, key)) return ARC_DATABASE_INVALID;
    result = {}; offset_ = 0; method_ = method;
    ArcLocal msg{};
    static_assert(sizeof request <= ARC_LOCAL_MAX, "Database header must fit ArcLocal");
    msg.size = uint8_t(sizeof request);
    memcpy(msg.data, &request, sizeof request);
    if (const auto status = sys().local(ARC_CLOUD_DATABASE_BEGIN, 0, &msg); status) return status;
    state_ = Waiting;
    for (size_t i = 0; i < len;) {
      const auto count = len - i > ARC_LOCAL_MAX ? size_t(ARC_LOCAL_MAX) : len - i;
      msg.size = uint8_t(count);
      memcpy(msg.data, data + i, count);
      const auto status = sys().local(ARC_CLOUD_DATABASE_WRITE, uint32_t(i), &msg);
      if (status) { cancel(); return status; }
      i += count;
    }
    return 0;
  }
};
}
