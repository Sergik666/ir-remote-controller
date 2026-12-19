#pragma once
#include <Arduino.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>

class File {
    std::vector<uint8_t>* bytes_ = nullptr;
    size_t position_ = 0;
    bool shortWrite_ = false;
public:
    File() = default;
    explicit File(std::vector<uint8_t>* bytes, bool shortWrite = false)
        : bytes_(bytes), shortWrite_(shortWrite) {}
    explicit operator bool() const { return bytes_ != nullptr; }
    size_t size() const { return bytes_ ? bytes_->size() : 0; }
    size_t read(uint8_t* dst, size_t len) {
        if (!bytes_) return 0;
        len = std::min(len, bytes_->size() - position_);
        std::memcpy(dst, bytes_->data() + position_, len);
        position_ += len;
        return len;
    }
    size_t write(const uint8_t* src, size_t len) {
        if (!bytes_) return 0;
        if (shortWrite_ && len) --len;
        bytes_->assign(src, src + len);
        return len;
    }
    void close() { bytes_ = nullptr; }
};

struct TestFS {
    std::map<std::string,std::vector<uint8_t>> files;
    unsigned writes = 0;
    bool failRename = false;
    bool shortWrite = false;
    bool failOpen = false;
    bool exists(const char* path) { return files.count(path) != 0; }
    File open(const char* path, const char* mode) {
        if (failOpen) return File();
        if (mode[0]=='w') {
            ++writes;
            auto& data = files[path];
            data.clear();
            return File(&data, shortWrite);
        }
        auto found = files.find(path);
        return found == files.end() ? File() : File(&found->second);
    }
    bool rename(const char* oldName, const char* newName) {
        if (failRename || !exists(oldName)) return false;
        files[newName] = files[oldName];
        files.erase(oldName);
        return true;
    }
    bool remove(const char* path) { return files.erase(path) != 0; }
};
extern TestFS LittleFS;
