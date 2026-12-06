"""Map the guest configuration disk to an existing per-instance image.

Run after release-assets preparation. Never create, truncate, rename or delete
the image through guest file APIs. Account provisioning remains a separate step.
"""
from pathlib import Path


def patch_source(source):
    def replace(old, new, count=1):
        nonlocal source
        if source.count(old) != count:
            raise ValueError("Unqualified config-disk source: " + old[:90])
        source = source.replace(old, new)

    replace('constexpr char kCdRom[]', 'fs::path g_config_disk;\nconstexpr char kCdRom[]')
    replace('    fs::path d = data_dir;', '    fs::path d = data_dir;\n    g_config_disk = d / "Partition0.img";')
    replace('struct File : Object {', 'struct File : Object {\n    bool raw_disk = false;')
    replace('    bool read_only = false;             // local data mounted as read-only DVD content',
            '    bool read_only = false;             // local data mounted as read-only DVD content\n    bool raw_disk = false;')
    replace('    const std::pair<const std::string, fs::path>* best = nullptr;', r'''
    const std::string raw = "\\DEVICE\\HARDDISK0\\PARTITION0";
    if (up == raw) {
        // Even a missing image stays a raw target: creation must fail closed.
        return {g_config_disk.string(), false, nullptr, false, true};
    }
    if (up.compare(0, raw.size() + 1, raw + "\\") == 0) return {};
    const std::pair<const std::string, fs::path>* best = nullptr;''')
    replace('    return {MatchCase(best->second, parts).string()};', '''    const auto host = MatchCase(best->second, parts);
    // The image has the same protections through save-root aliases and '..'.
    const bool raw_disk = Upper(fs::absolute(host).lexically_normal().string()) ==
        Upper(fs::absolute(g_config_disk).lexically_normal().string());
    return {host.string(), false, nullptr, false, raw_disk};''')
    replace('    if (t.disc) return OpenOnDisc(t.entry, name, handle_out, iosb, disposition, options);', '''    if (t.raw_disk && (disposition != 1 || (options & 0x1001))) {
        IoStatus(iosb, kAccessDenied, 0); return kAccessDenied;
    }
    if (t.disc) return OpenOnDisc(t.entry, name, handle_out, iosb, disposition, options);''')
    replace('    if (t.disc) return OpenOnDisc(t.entry, name, handle_out, iosb, 1, options);', '''    if (t.raw_disk && (options & 0x1001)) {
        IoStatus(iosb, kAccessDenied, 0); return kAccessDenied;
    }
    if (t.disc) return OpenOnDisc(t.entry, name, handle_out, iosb, 1, options);''')
    replace('    const std::string& host = t.host;', '''    if (t.raw_disk) {
        std::error_code disk_error;
        if (!fs::is_regular_file(t.host, disk_error)) {
            IoStatus(iosb, kObjectNameNotFound, 0); return kObjectNameNotFound;
        }
    }
    const std::string& host = t.host;''', 2)
    replace('    f->read_only = t.read_only;', '    f->read_only = t.read_only;\n    f->raw_disk = t.raw_disk;', 3)
    replace('    if (f->fp) Seek(f->fp, pos);', '''    if (f->raw_disk) {
        std::error_code disk_error;
        const auto size = fs::file_size(f->host, disk_error);
        if (disk_error || pos > size || len > size - pos)
            return Finish(*f, kInvalidParameter, 0, event, apc, apc_ctx, iosb);
    }
    if (f->fp) Seek(f->fp, pos);''')
    replace('    if ((f->entry||f->read_only) && cls != 14 && cls != 4)',
            '    if ((f->entry||f->read_only||f->raw_disk) && cls != 14 && cls != 4)')
    replace('if(destination.disc||destination.read_only)', 'if(destination.disc||destination.read_only||destination.raw_disk)')
    replace('if(target.disc||target.read_only)', 'if(target.disc||target.read_only||target.raw_disk)')
    return source


def prepare(area):
    path = Path(area) / 'src/compat/files.cpp'
    path.write_text(patch_source(path.read_text()))
