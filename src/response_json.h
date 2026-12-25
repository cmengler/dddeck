// Bound retained JSON separately from the number of bytes read from Bambuddy.
#pragma once
#include <ArduinoJson.h>
#include <cstdlib>
#include <cstddef>

class ResponseAllocator : public ArduinoJson::Allocator {
  struct alignas(std::max_align_t) Block { size_t size; };
  size_t used = 0;
  static constexpr size_t LIMIT = 40 * 1024;
public:
  void *allocate(size_t size) override { return reallocate(nullptr, size); }
  void deallocate(void *ptr) override {
    if (!ptr) return;
    Block *block = static_cast<Block *>(ptr) - 1;
    used -= sizeof(Block) + block->size;
    free(block);
  }
  void *reallocate(void *ptr, size_t size) override {
    Block *old = ptr ? static_cast<Block *>(ptr) - 1 : nullptr;
    const size_t retained = used - (old ? sizeof(Block) + old->size : 0);
    if (LIMIT - retained < sizeof(Block) || size > LIMIT - retained - sizeof(Block)) return nullptr;
    Block *block = static_cast<Block *>(realloc(old, sizeof(Block) + size));
    if (!block) return nullptr;
    block->size = size;
    used = retained + sizeof(Block) + size;
    return block + 1;
  }
};

class ResponseDocument : private ResponseAllocator, public JsonDocument {
public:
  ResponseDocument() : JsonDocument(static_cast<ResponseAllocator *>(this)) {}
  ResponseDocument(const ResponseDocument &) = delete;
};

// Reads a JSON list from `in` one object at a time, so its length doesn't matter: each comes to
// `each` and is then forgotten. `in` has int read(), as ArduinoJson's readers do; `filter` is for
// one object. False when it isn't such a list, or was cut off.
typedef void (*EachFn)(JsonObjectConst item, void *ctx);

template <typename Reader>
class PeekReader {
  Reader &in;
  int kept = -1;
public:
  explicit PeekReader(Reader &reader) : in(reader) {}
  int read() {
    if (kept < 0) return in.read();
    const int c = kept;
    kept = -1;
    return c;
  }
  size_t readBytes(char *out, size_t n) {
    size_t i = 0;
    for (int c; i < n && (c = read()) >= 0; i++) out[i] = static_cast<char>(c);
    return i;
  }
  int next() { // past any white space
    int c;
    do c = read();
    while (c == ' ' || c == '\n' || c == '\r' || c == '\t');
    return c;
  }
  void put_back(int c) { kept = c; }
};

template <typename Reader>
bool read_each(Reader &reader, const JsonDocument &filter, EachFn each, void *ctx) {
  PeekReader<Reader> in(reader);
  if (in.next() != '[') return false;
  int c = in.next();
  if (c == ']') return true;
  for (;;) {
    if (c != '{') return false;
    in.put_back(c);
    ResponseDocument doc;
    if (deserializeJson(doc, in, DeserializationOption::Filter(filter))) return false;
    each(doc.as<JsonObjectConst>(), ctx);
    c = in.next();
    if (c == ']') return true;
    if (c != ',') return false;
    c = in.next();
  }
}
