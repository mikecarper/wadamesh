#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
extern std::vector<uint8_t> fake_key, fake_native;
extern bool fake_motion_only;
class Preferences {
 public:
  bool begin(const char*, bool) { return true; }
  void end() {}
  size_t getBytesLength(const char* key) { return data(key).size(); }
  bool isKey(const char* key) { return !data(key).empty(); }
  size_t getBytes(const char* key, void* out, size_t n) {
    auto& value = data(key);
    if (n < value.size()) return 0;
    memcpy(out, value.data(), value.size());
    return value.size();
  }
  size_t putBytes(const char* key, const void* input, size_t n) {
    const uint8_t* bytes = static_cast<const uint8_t*>(input);
    data(key).assign(bytes, bytes + n);
    return n;
  }
  bool remove(const char* key) { auto& value = data(key); bool existed = !value.empty(); value.clear(); return existed; }
  bool getBool(const char*, bool = false) { return fake_motion_only; }
  size_t putBool(const char*, bool value) { fake_motion_only = value; return 1; }
  bool clear() { fake_key.clear(); fake_native.clear(); fake_motion_only = false; return true; }
 private:
  static std::vector<uint8_t>& data(const char* key) { return !std::strcmp(key, "native") ? fake_native : fake_key; }
};
