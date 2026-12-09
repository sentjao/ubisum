#include "MappedFile.h"
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace ubisum::hostdevice {

#ifdef _WIN32

MappedFile::MappedFile(const std::string& path, size_t size) : size_(size)
{
    file_ = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_ == INVALID_HANDLE_VALUE)
        throw std::runtime_error("cannot open " + path);
    mapping_ = CreateFileMappingA(file_, nullptr, PAGE_READWRITE, 0, static_cast<DWORD>(size), nullptr);
    if (mapping_ == nullptr)
        throw std::runtime_error("cannot map " + path);
    data_ = MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, size);
    if (data_ == nullptr)
        throw std::runtime_error("cannot view " + path);
}

MappedFile::~MappedFile()
{
    if (data_)
        UnmapViewOfFile(data_);
    if (mapping_)
        CloseHandle(mapping_);
    if (file_ && file_ != INVALID_HANDLE_VALUE)
        CloseHandle(file_);
}

#else

MappedFile::MappedFile(const std::string& path, size_t size) : size_(size)
{
    fd_ = open(path.c_str(), O_RDWR | O_CREAT, 0600);
    if (fd_ < 0 || ftruncate(fd_, static_cast<off_t>(size)) != 0)
        throw std::runtime_error("cannot open " + path);
    data_ = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (data_ == MAP_FAILED)
        throw std::runtime_error("cannot map " + path);
}

MappedFile::~MappedFile()
{
    if (data_ && data_ != MAP_FAILED)
        munmap(data_, size_);
    if (fd_ >= 0)
        close(fd_);
}

#endif

} // namespace ubisum::hostdevice
