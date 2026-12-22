#pragma once
// Cloud Database and Files for a game's own server code (server/*.cpp): the same calls in
// a call from the game, a match and a Runtime instance. The server has full access to its
// game's data in the current environment; collection rules guard players only.
//
//   arc::Task award(arc::Call &call) {
//     arc::Document<256> best;
//     auto got = co_await arc::database.get("scores", "best", best);
//     best.set("score", best.integer("score") + 1);
//     co_await arc::database.put("scores", "best", best);
//     call.reply(1);
//   }
//   ARC_SERVER_CALL(call) { return award(call); }
//
// co_await never blocks: a match keeps receiving packets and ticks until the reply is here.
// Everything a call from the game writes is saved together, or not at all if it is refused.
// In a match or Runtime each request is saved on its own.
#include <arclet/server.h>

#ifndef __cpp_impl_coroutine
#error "arclet/cloud_server.h needs C++20"
#endif
#ifndef ARC_CLOUD_MAILBOX
#define ARC_CLOUD_MAILBOX 8192  // the largest document plus 192 bytes; 1 to 128 KiB
#endif
#ifndef ARC_CLOUD_MEMORY
#define ARC_CLOUD_MEMORY 32768  // locals of all running tasks
#endif

namespace std {
template <class R, class...> struct coroutine_traits { using promise_type = typename R::promise_type; };
template <class P = void> struct coroutine_handle;
template <> struct coroutine_handle<void> {
  void *frame = nullptr;
  constexpr explicit operator bool() const { return frame; }
  static coroutine_handle from_address(void *p) { coroutine_handle h; h.frame = p; return h; }
  void *address() const { return frame; }
  bool done() const { return __builtin_coro_done(frame); }
  void resume() const { __builtin_coro_resume(frame); }
  void destroy() const { __builtin_coro_destroy(frame); }
};
template <class P> struct coroutine_handle : coroutine_handle<> {
  static coroutine_handle from_address(void *p) { coroutine_handle h; h.frame = p; return h; }
  static coroutine_handle from_promise(P &p) {
    return from_address(__builtin_coro_promise((char *)&p, alignof(P), true));
  }
  P &promise() const { return *(P *)__builtin_coro_promise(frame, alignof(P), false); }
};
}  // namespace std

namespace arc {
namespace detail {
struct alignas(16) Block { unsigned size; bool used; };
alignas(16) inline constinit unsigned char taskMemory[ARC_CLOUD_MEMORY]{};

// First fit. A module that runs out stops, instead of silently losing a save.
inline void *allocate(unsigned long n) {
  constexpr unsigned End = sizeof taskMemory;
  const unsigned need = unsigned(n + 15) / 16 * 16 + sizeof(Block);
  auto at = [](unsigned i) { return (Block *)(taskMemory + i); };
  if (!at(0)->size) at(0)->size = End;
  for (unsigned i = 0; i < End; i += at(i)->size) {
    Block *b = at(i);
    if (b->used) continue;
    while (i + b->size < End && !at(i + b->size)->used) b->size += at(i + b->size)->size;
    if (b->size < need) continue;
    if (b->size - need > sizeof(Block)) {
      Block *rest = at(i + need);
      rest->size = b->size - need;
      rest->used = false;
      b->size = need;
    }
    b->used = true;
    return b + 1;
  }
  __builtin_trap();
}
inline void release(void *p) { ((Block *)p - 1)->used = false; }
}  // namespace detail

// A function that uses co_await. It starts at once. Await it, or drop it and it finishes on
// its own; its arguments must then be values, not references.
class Task {
 public:
  struct promise_type {
    std::coroutine_handle<> parent;
    bool dropped = false;
    struct Final {
      bool await_ready() noexcept { return false; }
      void await_suspend(std::coroutine_handle<promise_type> h) noexcept {
        auto &p = h.promise();
        if (p.dropped) h.destroy();
        else if (p.parent) p.parent.resume();
      }
      void await_resume() noexcept {}
    };
    struct Start {
      bool await_ready() noexcept { return true; }
      void await_suspend(std::coroutine_handle<>) noexcept {}
      void await_resume() noexcept {}
    };
    static void *operator new(unsigned long n) { return detail::allocate(n); }
    static void operator delete(void *p) { detail::release(p); }
    Task get_return_object() { return Task(std::coroutine_handle<promise_type>::from_promise(*this)); }
    Start initial_suspend() noexcept { return {}; }
    Final final_suspend() noexcept { return {}; }
    void return_void() {}
    void unhandled_exception() { __builtin_trap(); }
  };

  Task() = default;
  Task(Task &&other) : h_(other.h_) { other.h_ = {}; }
  Task &operator=(Task &&other) {
    if (this != &other) { drop(); h_ = other.h_; other.h_ = {}; }
    return *this;
  }
  ~Task() { drop(); }
  bool done() const { return !h_ || h_.done(); }

  bool await_ready() const { return done(); }
  void await_suspend(std::coroutine_handle<> parent) { h_.promise().parent = parent; }
  void await_resume() const {}

 private:
  explicit Task(std::coroutine_handle<promise_type> h) : h_(h) {}
  void drop() {
    if (!h_) return;
    if (h_.done()) h_.destroy();
    else h_.promise().dropped = true;
    h_ = {};
  }
  std::coroutine_handle<promise_type> h_;
};

// One JSON object in a fixed buffer: the Database document format. The setters replace a
// field. Text and numbers of nested objects are reached through raw().
class Json {
 public:
  Json(const Json &) = delete;
  Json &operator=(const Json &) = delete;
  const char *data() const { return text_; }
  unsigned size() const { return size_; }
  // False after a field did not fit. Such a document is never sent.
  bool ok() const { return ok_; }
  void clear() { text_[0] = '{'; text_[1] = '}'; size_ = 2; ok_ = true; }

  bool raw(const char *name, const char *&value, unsigned &length) const {
    Span f;
    if (!find(name, f)) return false;
    value = text_ + f.value;
    length = f.end - f.value;
    return true;
  }
  bool has(const char *name) const { Span f; return find(name, f); }
  long long integer(const char *name, long long fallback = 0) const {
    Span f;
    if (!find(name, f)) return fallback;
    unsigned i = f.value;
    const bool minus = text_[i] == '-';
    i += minus;
    if (!digit(i)) return fallback;
    unsigned long long n = 0;
    for (; i < f.end && digit(i); ++i) n = n * 10 + unsigned(text_[i] - '0');
    return minus ? -(long long)n : (long long)n;
  }
  double number(const char *name, double fallback = 0) const {
    Span f;
    if (!find(name, f)) return fallback;
    unsigned i = f.value;
    const bool minus = text_[i] == '-';
    i += minus;
    if (!digit(i)) return fallback;
    double n = 0;
    int power = 0;
    for (; i < f.end && digit(i); ++i) n = n * 10 + (text_[i] - '0');
    if (i < f.end && text_[i] == '.')
      for (++i; i < f.end && digit(i); ++i, --power) n = n * 10 + (text_[i] - '0');
    if (i < f.end && (text_[i] | 32) == 'e') {
      const bool down = text_[++i] == '-';
      if (down || text_[i] == '+') ++i;
      int e = 0;
      for (; i < f.end && digit(i) && e < 1000; ++i) e = e * 10 + (text_[i] - '0');
      power += down ? -e : e;
    }
    for (; power > 0; --power) n *= 10;
    double scale = 1;
    for (; power < 0 && power > -308; ++power) scale *= 10;
    n /= scale;
    return minus ? -n : n;
  }
  bool boolean(const char *name, bool fallback = false) const {
    Span f;
    if (!find(name, f) || (text_[f.value] != 't' && text_[f.value] != 'f')) return fallback;
    return text_[f.value] == 't';
  }
  // Copies UTF-8 with a final zero. False if it is not text or does not fit.
  bool text(const char *name, char *out, unsigned capacity) const {
    if (capacity) out[0] = 0;
    Span f;
    if (!find(name, f) || text_[f.value] != '"') return false;
    unsigned n = 0;
    auto put = [&](unsigned c) { if (n < capacity) out[n] = char(c); ++n; };
    for (unsigned i = f.value + 1; i + 1 < f.end; ++i) {
      if (text_[i] != '\\') { put((unsigned char)text_[i]); continue; }
      const char c = text_[++i];
      if (c != 'u') {
        put(c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c);
        continue;
      }
      unsigned code = 0;
      for (int k = 0; k < 4; ++k) {
        const unsigned h = (unsigned char)text_[++i];
        code = code * 16 + (h <= '9' ? h - '0' : (h | 32) - 'a' + 10);
      }
      if (code < 0x80) put(code);
      else if (code < 0x800) { put(0xc0 | code >> 6); put(0x80 | (code & 63)); }
      else { put(0xe0 | code >> 12); put(0x80 | (code >> 6 & 63)); put(0x80 | (code & 63)); }
    }
    if (n >= capacity) { if (capacity) out[0] = 0; return false; }
    out[n] = 0;
    return true;
  }

  template <class T> requires(__is_integral(T))
  void set(const char *name, T value) {
    begin(name);
    integerText(value < 0, value < 0 ? 0 - (unsigned long long)value : (unsigned long long)value);
    finish();
  }
  // Up to six decimals.
  void set(const char *name, double value) {
    begin(name);
    if (!(value > -9e12 && value < 9e12)) ok_ = false;
    else {
      const bool minus = value < 0;
      const auto n = (unsigned long long)((minus ? -value : value) * 1e6 + 0.5);
      integerText(minus && n, n / 1000000);
      unsigned rest = unsigned(n % 1000000);
      if (rest) add('.');
      for (unsigned place = 100000; rest; place /= 10) { add(char('0' + rest / place)); rest %= place; }
    }
    finish();
  }
  void set(const char *name, bool value) { begin(name); addText(value ? "true" : "false"); finish(); }
  void set(const char *name, const char *value) { begin(name); quoted(value); finish(); }
  // Ready JSON, for example an array or an object.
  void setRaw(const char *name, const char *json) { begin(name); addText(json); finish(); }
  void remove(const char *name) {
    Span f;
    if (!find(name, f)) return;
    unsigned from = f.name, to = f.end;
    if (text_[to] == ',') ++to;
    else if (text_[from - 1] == ',') --from;
    __builtin_memmove(text_ + from, text_ + to, size_ - to);
    size_ -= to - from;
  }

  // For the cloud client: a received document is kept without spaces around its tokens.
  bool load(const unsigned char *json, unsigned length) {
    clear();
    unsigned n = 0;
    bool quote = false;
    for (unsigned i = 0; i < length; ++i) {
      const char c = char(json[i]);
      if (!quote && (c == ' ' || c == '\n' || c == '\t' || c == '\r')) continue;
      if (n == capacity_) { clear(); return ok_ = false; }
      text_[n++] = c;
      if (quote && c == '\\' && i + 1 < length) {
        if (n == capacity_) { clear(); return ok_ = false; }
        text_[n++] = char(json[++i]);
      } else if (c == '"') quote = !quote;
    }
    size_ = n;
    return true;
  }

 protected:
  constexpr Json(char *text, unsigned capacity) : text_(text), capacity_(capacity) {}

 private:
  struct Span { unsigned name, value, end; };
  bool digit(unsigned i) const { return text_[i] >= '0' && text_[i] <= '9'; }
  unsigned skipText(unsigned i) const {
    for (++i; i < size_ && text_[i] != '"'; ++i) i += text_[i] == '\\';
    return i + 1;
  }
  bool find(const char *name, Span &f) const {
    for (unsigned i = 1; i < size_ && text_[i] == '"';) {
      f.name = i;
      unsigned k = 0;
      while (name[k] && text_[i + 1 + k] == name[k]) ++k;
      const bool same = !name[k] && text_[i + 1 + k] == '"';
      i = skipText(i) + 1;
      f.value = i;
      for (int depth = 0; i < size_; ++i) {
        const char c = text_[i];
        if (c == '"') { i = skipText(i) - 1; continue; }
        if (c == '{' || c == '[') ++depth;
        else if (c == '}' || c == ']') { if (!depth--) break; }
        else if (c == ',' && !depth) break;
      }
      f.end = i;
      if (same) return true;
      ++i;
    }
    return false;
  }
  void add(char c) {
    if (size_ < capacity_) text_[size_++] = c;
    else ok_ = false;
  }
  void addText(const char *s) { while (*s) add(*s++); }
  void quoted(const char *s) {
    add('"');
    for (; *s; ++s) {
      const unsigned char c = (unsigned char)*s;
      if (c == '"' || c == '\\') { add('\\'); add(char(c)); }
      else if (c < 32) { addText("\\u00"); add(char('0' + c / 16)); add("0123456789abcdef"[c % 16]); }
      else add(char(c));
    }
    add('"');
  }
  void integerText(bool minus, unsigned long long n) {
    char digits[20];
    unsigned count = 0;
    do digits[count++] = char('0' + n % 10); while (n /= 10);
    if (minus) add('-');
    while (count) add(digits[--count]);
  }
  void begin(const char *name) {
    remove(name);
    --size_;
    if (size_ > 1) add(',');
    quoted(name);
    add(':');
  }
  void finish() { add('}'); }

  char *text_;
  unsigned capacity_, size_ = 2;
  bool ok_ = true;
};
template <unsigned Capacity> class Document : public Json {
  static_assert(Capacity >= 16 && Capacity <= 65536);
 public:
  constexpr Document() : Json(buffer_, Capacity) {}
 private:
  char buffer_[Capacity]{'{', '}'};
};

struct CloudItem {
  long long owner;  // 0 in a shared collection
  long long revision;
  unsigned bytes;
  char key[52];
};

struct CloudResult {
  // 200, 400 invalid, 403 no such collection or access, 404 missing, 409 another revision,
  // 413 does not fit, 422 refused file, 429 out of space, 503 try again
  int status = 400;
  long long revision = 0;
  int schema = 0;
  unsigned size = 0;  // of the document or the whole file; items in a list
  bool more = false;  // another page of a list follows
  explicit operator bool() const { return status == 200; }
  bool missing() const { return status == 404; }
  bool conflict() const { return status == 409; }
};

namespace detail {
// The mailbox layout, little endian.
struct Request {
  unsigned char operation, kind, flags, reserved;
  int schema;
  long long owner, revision;
  unsigned offset, size;
  char collection[52], key[52], after[52];
};
struct Reply {
  long long revision;
  int schema;
  unsigned bytes, count, flags;
};
struct CallFrame {
  long long account;
  char method[28];
  unsigned size;
};
static_assert(sizeof(Request) == 192 && sizeof(Reply) == 24 && sizeof(CallFrame) == 40 && sizeof(CloudItem) == 72);
enum { Get = 1, Put, Delete, List };
enum { HasRevision = 1, More = 2, All = 4 };
static_assert(ARC_CLOUD_MAILBOX >= 1024 && ARC_CLOUD_MAILBOX <= 131072);
alignas(16) inline constinit unsigned char mailbox[ARC_CLOUD_MAILBOX]{};
}  // namespace detail

// One request. co_await it to get its CloudResult.
class CloudRequest {
 public:
  // Write only over this revision; 0 only creates. Without it a write replaces what is there.
  CloudRequest &at(long long revision) { revision_ = revision; flags_ |= detail::HasRevision; return *this; }
  CloudRequest &schema(int version) { schema_ = version; return *this; }

  bool await_ready() {
    if (operation_ == detail::Put && (json_ ? !json_->ok() : !size_)) return true;
    if (!fits(collection_) || !fits(key_) || !fits(after_)) return true;
    const unsigned room = ARC_CLOUD_MAILBOX - sizeof(detail::Request);
    if (operation_ == detail::Put && json_ && json_->size() > room) { result_.status = 413; return true; }
    return false;
  }
  void await_suspend(std::coroutine_handle<> h) {
    waiter_ = h;
    CloudRequest **p = &first;
    while (*p) p = &(*p)->next_;
    *p = this;
  }
  CloudResult await_resume() const { return result_; }

  // The host side of the mailbox: the next request, or 0.
  static int issue() {
    if (!first || sent) return 0;
    sent = true;
    return first->encode();
  }
  static void receive(unsigned length, int status) {
    CloudRequest *r = first;
    if (!r || !sent) __builtin_trap();
    sent = false;
    if (r->decode(length, status)) return;  // another part of the same file
    first = r->next_;
    r->waiter_.resume();
  }

 private:
  friend class Database;
  friend class Files;
  static inline constinit CloudRequest *first = nullptr;
  static inline constinit bool sent = false;

  static bool fits(const char *s) {
    for (unsigned i = 0; i < sizeof detail::Request::key; ++i) if (!s[i]) return true;
    return false;
  }
  static void copy(char (&to)[52], const char *s) { for (unsigned i = 0; (to[i] = s[i]); ++i) {} }

  unsigned part() const {
    const unsigned room = ARC_CLOUD_MAILBOX - sizeof(detail::Request), left = size_ - offset_;
    const unsigned most = room < 49152 ? room : 49152;
    return left < most ? left : most;
  }
  int encode() {
    detail::Request q{};
    q.operation = (unsigned char)operation_;
    q.kind = (unsigned char)kind_;
    q.flags = (unsigned char)flags_;
    q.schema = schema_;
    q.owner = owner_;
    q.revision = revision_;
    copy(q.collection, collection_);
    copy(q.key, key_);
    copy(q.after, after_);
    unsigned length = 0;
    if (operation_ == detail::Put) {
      const void *from = json_ ? (const void *)json_->data() : (const char *)source_ + offset_;
      length = json_ ? json_->size() : part();
      if (!json_ && offset_ + length < size_) q.flags |= detail::More;
      __builtin_memcpy(detail::mailbox + sizeof q, from, length);
    } else if (operation_ == detail::List) {
      constexpr unsigned most = (ARC_CLOUD_MAILBOX - sizeof(detail::Reply)) / sizeof(CloudItem);
      q.size = size_ < most ? size_ : most;
    } else if (operation_ == detail::Get && kind_ == 2) {
      q.offset = offset_;
      q.size = part();
    }
    __builtin_memcpy(detail::mailbox, &q, sizeof q);
    return int(sizeof q + length);
  }
  bool decode(unsigned length, int status) {
    detail::Reply r{};
    result_.status = status;
    if (status != 200) return false;
    if (length < sizeof r) __builtin_trap();
    __builtin_memcpy(&r, detail::mailbox, sizeof r);
    const unsigned char *body = detail::mailbox + sizeof r;
    length -= sizeof r;
    result_.revision = r.revision;
    result_.schema = r.schema;
    result_.size = r.bytes;
    if (operation_ == detail::List) {
      result_.size = r.count;
      result_.more = r.flags & 1;
      __builtin_memcpy(items_, body, length);
    } else if (operation_ == detail::Get && json_) {
      result_.size = length;
      if (!json_->load(body, length)) result_.status = 413;
    } else if (operation_ == detail::Get) {
      __builtin_memcpy((char *)target_ + offset_, body, length);
      offset_ += length;
      if (length && offset_ < size_ && offset_ < r.bytes) { at(r.revision); return true; }
    } else if (operation_ == detail::Put && !json_) {
      offset_ += part();
      if (offset_ < size_) return true;
      result_.size = size_;
    }
    return false;
  }

  CloudRequest(int kind, int operation, long long owner, const char *collection, const char *key)
      : kind_(kind), operation_(operation), owner_(owner), collection_(collection), key_(key) {}

  int kind_, operation_, flags_ = 0, schema_ = 0;
  long long owner_, revision_ = 0;
  const char *collection_, *key_, *after_ = "";
  Json *json_ = nullptr;
  union { const void *source_ = nullptr; void *target_; CloudItem *items_; };
  unsigned size_ = 0, offset_ = 0;
  CloudResult result_;
  CloudRequest *next_ = nullptr;
  std::coroutine_handle<> waiter_;
};

class Database {
 public:
  // A player's own objects in a private collection. In a call from the game that player is
  // the default; a match and Runtime must name one.
  constexpr Database of(long long account) const { Database d; d.owner_ = account; return d; }

  CloudRequest get(const char *collection, const char *key, Json &out) const {
    CloudRequest r{1, detail::Get, owner_, collection, key};
    out.clear();
    r.json_ = &out;
    return r;
  }
  CloudRequest put(const char *collection, const char *key, const Json &document) const {
    CloudRequest r{1, detail::Put, owner_, collection, key};
    r.json_ = const_cast<Json *>(&document);
    return r;
  }
  CloudRequest erase(const char *collection, const char *key) const {
    return {1, detail::Delete, owner_, collection, key};
  }
  // Ordered by key. For the next page pass the last key.
  CloudRequest list(const char *collection, CloudItem *items, unsigned count, const char *after = "") const {
    return page(1, owner_, collection, items, count, after);
  }
  // Every player's objects of a private collection, ordered by player and key.
  CloudRequest all(const char *collection, CloudItem *items, unsigned count, const CloudItem *after = nullptr) const {
    auto r = page(1, after ? after->owner : 0, collection, items, count, after ? after->key : "");
    r.flags_ |= detail::All;
    return r;
  }

 private:
  friend class Files;
  static CloudRequest page(int kind, long long owner, const char *collection, CloudItem *items, unsigned count, const char *after) {
    CloudRequest r{kind, detail::List, owner, collection, ""};
    r.items_ = items;
    r.size_ = count;
    r.after_ = after;
    return r;
  }
  long long owner_ = 0;
};

// Raw bytes, for example a saved world. A file larger than the mailbox moves in parts.
class Files {
 public:
  constexpr Files of(long long account) const { Files f; f.owner_ = account; return f; }

  // result.size is the size of the whole file, also when only its start fits.
  CloudRequest read(const char *collection, const char *key, void *out, unsigned capacity) const {
    CloudRequest r{2, detail::Get, owner_, collection, key};
    r.target_ = out;
    r.size_ = capacity;
    return r;
  }
  // The bytes must not change before the reply.
  CloudRequest write(const char *collection, const char *key, const void *data, unsigned size) const {
    CloudRequest r{2, detail::Put, owner_, collection, key};
    r.source_ = data;
    r.size_ = size;
    return r;
  }
  CloudRequest erase(const char *collection, const char *key) const {
    return {2, detail::Delete, owner_, collection, key};
  }
  CloudRequest list(const char *collection, CloudItem *items, unsigned count, const char *after = "") const {
    return Database::page(2, owner_, collection, items, count, after);
  }
  CloudRequest all(const char *collection, CloudItem *items, unsigned count, const CloudItem *after = nullptr) const {
    auto r = Database::page(2, after ? after->owner : 0, collection, items, count, after ? after->key : "");
    r.flags_ |= detail::All;
    return r;
  }

 private:
  long long owner_ = 0;
};
inline constexpr Database database{};
inline constexpr Files files{};

// A call from the game: arc::Services::rpc(method, nonce, data, size). It lives until the
// answer is sent.
class Call {
 public:
  long long account = 0;  // the verified player
  char method[28]{};
  unsigned char input[64]{};
  unsigned size = 0;

  bool is(const char *name) const {
    for (unsigned i = 0; i < sizeof method; ++i) {
      if (method[i] != name[i]) return false;
      if (!name[i]) return true;
    }
    return false;
  }
  template <class T> bool read(T &out) const {
    static_assert(__is_trivially_copyable(T) && sizeof(T) <= sizeof input);
    if (size != sizeof(T)) return false;
    __builtin_memcpy(&out, input, sizeof(T));
    return true;
  }
  // At most 128 bytes. A call without a reply is refused and nothing it wrote is saved.
  template <class T> void reply(const T &value) {
    static_assert(__is_trivially_copyable(T) && sizeof(T) <= sizeof answer);
    __builtin_memcpy(answer, &value, sizeof(T));
    answerSize = sizeof(T);
  }
  void refuse() { answerSize = -1; }

  unsigned char answer[128]{};
  int answerSize = -1;
};
}  // namespace arc

// The handler of calls from the game. Return a Task, or arc::Task{} to refuse.
#define ARC_SERVER_CALL(call) arc::Task arc_server_call(arc::Call &call)
__attribute__((weak)) ARC_SERVER_CALL(call);  // a server without calls refuses them

namespace arc::detail {
inline constinit Call call{};
inline constinit bool calling = false;
inline Task &callTask() {
  alignas(Task) static constinit unsigned char room[sizeof(Task)]{};
  return *(Task *)room;
}
}  // namespace arc::detail

extern "C" __attribute__((export_name("arc_cloud_buffer"))) unsigned char *arc_cloud_buffer() { return arc::detail::mailbox; }
extern "C" __attribute__((export_name("arc_cloud_size"))) int arc_cloud_size() { return ARC_CLOUD_MAILBOX; }
// Status 0 starts a call and 1 only asks for a request; otherwise it is the reply to the
// last one. Returns the length of the next request, 0 for none, or -1 - length of the
// call's answer.
extern "C" __attribute__((export_name("arc_cloud_rpc"))) int arc_cloud_rpc(int length, int status) {
  using namespace arc::detail;
  if (status == 0) {
    CallFrame f;
    __builtin_memcpy(&f, mailbox, sizeof f);
    call.account = f.account;
    __builtin_memcpy(call.method, f.method, sizeof f.method);
    if (f.size > sizeof call.input) __builtin_trap();
    call.size = f.size;
    __builtin_memcpy(call.input, mailbox + sizeof f, f.size);
    calling = true;
    if (arc_server_call) callTask() = arc_server_call(call);
  } else if (status != 1) {
    arc::CloudRequest::receive(unsigned(length), status);
  }
  if (const int n = arc::CloudRequest::issue()) return n;
  if (!calling || !callTask().done() || call.answerSize < 0) return 0;
  __builtin_memcpy(mailbox, call.answer, unsigned(call.answerSize));
  return -1 - call.answerSize;
}
