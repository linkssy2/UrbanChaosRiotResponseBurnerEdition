#pragma once
#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace trial_online {
struct File {
    int fd;
    explicit File(int fd):fd(fd){}
    File(const File&)=delete;
    File& operator=(const File&)=delete;
    ~File() { if (fd>=0) close(fd); }
};

template<class Container>
inline bool ReadFile(const std::filesystem::path& path, size_t limit, Container& result, bool owned,
                     int directory=AT_FDCWD, bool private_mode=false) {
    File file{openat(directory,path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK)};
    struct stat st{};
    if (file.fd < 0 || fstat(file.fd,&st) || !S_ISREG(st.st_mode) ||
        (owned && (st.st_uid != geteuid() || st.st_nlink != 1)) ||
        (private_mode && (st.st_mode&0777)!=0600) ||
        st.st_size <= 0 || size_t(st.st_size) > limit) return false;
    result.resize(st.st_size);
    for (size_t offset=0; offset < result.size();) {
        auto n = read(file.fd,result.data()+offset,result.size()-offset);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return false;
        offset += size_t(n);
    }
    char extra;
    return read(file.fd,&extra,1) == 0;
}

inline void WriteNewFile(const std::filesystem::path& path, const char* bytes, size_t size,
                         int directory=AT_FDCWD) {
    File file{openat(directory,path.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600)};
    if (file.fd<0) throw std::runtime_error("Cannot create Guide file");
    while (size) {
        const auto n = write(file.fd,bytes,size);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) throw std::runtime_error("Cannot write Guide file");
        size -= n;
        bytes += n;
    }
    if (fsync(file.fd)!=0) throw std::runtime_error("Cannot save Guide file");
}
}
