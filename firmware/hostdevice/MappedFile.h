#pragma once
#include <cstddef>
#include <string>

namespace ubisum::hostdevice {

// A file mapped into memory: the host device's RTC_NOINIT memory (FW-55,
// K-124). What the code writes is in the file at once, so a killed or
// restarted process (a reset) finds it again; deleting the file is the power
// off. A new file reads as zeros - as good as garbage: every record checks
// its magic and CRC.
class MappedFile {
public:
    MappedFile(const std::string& path, size_t size);
    ~MappedFile();
    MappedFile(const MappedFile&)            = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    void* data() const { return data_; }

private:
    void*  data_ = nullptr;
    size_t size_;
#ifdef _WIN32
    void* file_    = nullptr;
    void* mapping_ = nullptr;
#else
    int fd_ = -1;
#endif
};

} // namespace ubisum::hostdevice
