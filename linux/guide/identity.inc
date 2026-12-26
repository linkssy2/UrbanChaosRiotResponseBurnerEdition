// Included in trial_online. Resolve the owner-only directory once and
// perform profile I/O relative to that descriptor.
inline File ProfileDirectory(const std::filesystem::path& path) {
    if (!path.is_absolute() || std::filesystem::canonical(path)!=path)
        throw std::runtime_error("Invalid console directory");
    const int fd=open(path.c_str(),O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    struct stat st{};
    if (fd<0 || fstat(fd,&st)!=0 || st.st_uid!=geteuid() || (st.st_mode&0777)!=0700) {
        if (fd>=0) close(fd);
        throw std::runtime_error("Console directory is not private");
    }
    return File{fd};
}
inline ConsoleIdentity ReadIdentity(int fd) {
    std::string text;
    if (!ReadFile("console.txt",16384,text,true,fd,true) || ParseProfileFields(text).size()!=4)
        throw std::runtime_error("Cannot read console identity");
    return ParseConsole(text);
}
inline std::optional<ConsoleIdentity> LoadConsole(const std::filesystem::path& path) {
    if (path.empty()) return {};
    if (path.filename()!="console.txt") throw std::invalid_argument("Invalid console profile path");
    const auto directory=ProfileDirectory(path.parent_path());
    return ReadIdentity(directory.fd);
}
