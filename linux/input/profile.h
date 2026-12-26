#pragma once

#include "app/app.h"
#include <charconv>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// Input section names, keys and values are ASCII. Keep unrelated INI data
// (including localized text) as bytes and replace only the requested values.
class Profile {
    const std::filesystem::path file = app::ExeDir() / "xboxrecomp.ini";
    std::string data;
    bool writable = false;
    using Key = std::pair<std::string, std::string>;
    std::map<Key, std::string> values, changes;

    static std::string ascii(std::wstring_view text) { return {text.begin(), text.end()}; }
    static std::string fold(std::string_view s) {
        auto start = s.find_first_not_of(" \t\r");
        if (start == s.npos) return {};
        std::string result(s.substr(start, s.find_last_not_of(" \t\r") - start + 1));
        for (char& c : result) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        return result;
    }
    static Key id(std::wstring_view section, std::wstring_view key) {
        return {fold(ascii(section)), fold(ascii(key))};
    }
    std::string scan(bool write) {
        std::string output, section;
        auto pending = changes;
        auto append_missing = [&] {
            auto iter = pending.lower_bound({section, {}});
            while (iter != pending.end() && iter->first.first == section) {
                output += iter->first.second + "=" + iter->second + "\n";
                iter = pending.erase(iter);
            }
        };
        for (size_t start = 0; start < data.size();) {
            size_t end = data.find('\n', start);
            auto line = data.substr(start, end - start);
            start = end == data.npos ? data.size() : end + 1;
            auto trimmed = fold(line);
            if (trimmed.starts_with('[') && trimmed.ends_with(']')) {
                if (write) append_missing();
                section = trimmed.substr(1, trimmed.size() - 2);
            } else if (auto eq = trimmed.find('='); eq != trimmed.npos && !trimmed.starts_with(';')) {
                Key key{section, fold(trimmed.substr(0, eq))};
                if (write) {
                    if (auto iter = changes.find(key); iter != changes.end()) {
                        line = line.substr(0, line.find('=') + 1) + iter->second;
                        pending.erase(key);
                    }
                } else values[key] = fold(trimmed.substr(eq + 1));
            }
            if (write) output += line + "\n";
        }
        if (write) append_missing();
        while (!pending.empty()) {
            section = pending.begin()->first.first;
            output += "[" + section + "]\n";
            append_missing();
        }
        return output;
    }
public:
    Profile() {
        struct stat status{};
        if (lstat(file.c_str(), &status) != 0) { writable = errno == ENOENT; return; }
        if (!S_ISREG(status.st_mode) || status.st_size > 1024 * 1024) return;
        std::ifstream stream(file, std::ios::binary);
        data.resize(status.st_size);
        if (!stream.read(data.data(), status.st_size) || data.find('\0') != data.npos) return;
        scan(false);
        writable = true;
    }
    bool has(const wchar_t* section, const wchar_t* key) const { return values.contains(id(section, key)); }
    unsigned read(const wchar_t* section, const wchar_t* key, unsigned fallback, unsigned max = ~0u) const {
        auto found = values.find(id(section, key));
        if (found == values.end()) return fallback;
        const auto& text = found->second;
        unsigned number;
        auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, number);
        return result.ec == std::errc{} && result.ptr == end && number <= max ? number : fallback;
    }
    bool set(std::wstring_view section, std::wstring_view key, std::wstring_view value) {
        changes[id(section, key)] = ascii(value);
        return writable;
    }
    bool commit() {
        if (!writable) return false;
        auto contents = scan(true);
        auto name = file.string() + ".XXXXXX";
        int fd = mkstemp(name.data());
        if (fd < 0) return false;
        size_t offset = 0;
        while (offset < contents.size()) {
            auto written = write(fd, contents.data() + offset, contents.size() - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written < 1) break;
            offset += written;
        }
        bool ok = offset == contents.size() && fsync(fd) == 0;
        if (close(fd) == 0 && ok && rename(name.c_str(), file.c_str()) == 0) return true;
        unlink(name.c_str());
        return false;
    }
};

unsigned read_value(const wchar_t* section, const wchar_t* key, unsigned fallback, const Profile& file) {
    return file.read(section, key, fallback);
}
bool set_value(const wchar_t* section, const wchar_t* key, const wchar_t* value, Profile& file) {
    return file.set(section, key, value);
}
bool set_section(const wchar_t* section, const wchar_t* entries, Profile& file) {
    while (*entries) {
        std::wstring_view entry(entries);
        auto sep = entry.find(L'=');
        if (sep == entry.npos || !file.set(section, entry.substr(0, sep), entry.substr(sep + 1))) return false;
        entries += entry.size() + 1;
    }
    return true;
}
}
