#pragma once
#include <map>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#define FILE_O_READ 0
#define FILE_O_WRITE 1
struct MockFS;
namespace Adafruit_LittleFS_Namespace {
class File {
  MockFS* _fs; std::string _name; size_t _pos = 0; bool _open = false; int _mode = 0;
public:
  File(MockFS& fs) : _fs(&fs) {}
  File(MockFS& fs, const char* name, int mode);
  bool open(const char* name, int mode);
  int read(uint8_t* buf, size_t len);
  size_t write(const uint8_t* buf, size_t len);
  uint32_t size();
  bool seek(uint32_t pos);
  void close() { _open = false; }
  operator bool() const { return _open; }
};
}
struct MockFS {
  std::map<std::string, std::vector<uint8_t>> files;
  Adafruit_LittleFS_Namespace::File open(const char* name, int mode) { return Adafruit_LittleFS_Namespace::File(*this, name, mode); }
  bool remove(const char* name) { return files.erase(name) > 0; }
  bool rename(const char* a, const char* b) { auto it = files.find(a); if (it == files.end()) return false; files[b] = it->second; files.erase(a); return true; }
  bool exists(const char* name) { return files.count(name) > 0; }
};
namespace Adafruit_LittleFS_Namespace {
inline File::File(MockFS& fs, const char* name, int mode) : _fs(&fs) { open(name, mode); }
inline bool File::open(const char* name, int mode) {
  _name = name; _mode = mode;
  if (mode == FILE_O_READ) { _open = _fs->files.count(name) > 0; _pos = 0; }
  else { _open = true; _pos = _fs->files[name].size(); }
  return _open;
}
inline int File::read(uint8_t* buf, size_t len) {
  if (!_open) return -1; auto& v = _fs->files[_name]; size_t n = std::min(len, v.size() - _pos);
  memcpy(buf, v.data() + _pos, n); _pos += n; return (int)n; }
inline size_t File::write(const uint8_t* buf, size_t len) {
  if (!_open || _mode == FILE_O_READ) return 0; auto& v = _fs->files[_name];
  if (_pos + len > v.size()) v.resize(_pos + len);       // writes over what's there, growing the file as needed
  memcpy(v.data() + _pos, buf, len); _pos += len; return len; }
inline bool File::seek(uint32_t pos) { if (!_open || pos > _fs->files[_name].size()) return false; _pos = pos; return true; }
inline uint32_t File::size() { return _fs->files[_name].size(); }
}
extern MockFS InternalFS;
