#pragma once
#include "Arduino.h"
#include <map>
#include <vector>
#define FILE_O_READ 0
#define FILE_O_WRITE 1
namespace Adafruit_LittleFS_Namespace {
struct FS { std::map<std::string, std::vector<uint8_t>> files; bool begin() { return true; }
  bool remove(const char* p) { return files.erase(p) > 0; } };
class File {
 public:
  File(FS& f) : fs(f) {}
  bool open(const char* p, int m) { path = p; mode = m; pos = 0;
    if (m == FILE_O_READ) return fs.files.count(p) > 0;
    fs.files[p]; return true; }
  int read(uint8_t* b, size_t n) { auto& v = fs.files[path]; size_t k = std::min(n, v.size() - pos);
    memcpy(b, v.data() + pos, k); pos += k; return (int)k; }
  size_t write(const uint8_t* b, size_t n) { auto& v = fs.files[path]; v.insert(v.end(), b, b + n); return n; }
  void close() {}
 private:
  FS& fs; std::string path; int mode = 0; size_t pos = 0;
};
}
