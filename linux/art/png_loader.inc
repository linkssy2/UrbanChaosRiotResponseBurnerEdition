// Included in uc_hd_ui::restored after the shared manifest and bounds checks.
struct PngImage {
    png_image info{};
    PngImage() { info.version = PNG_IMAGE_VERSION; }
    ~PngImage() { png_image_free(&info); }
};

// Pixel coverage in units of 1/(2*destination) source pixels. A one-pixel
// minimum footprint gives bilinear magnification and area-weighted reduction.
struct Coverage {
    uint32_t step, begin, end;
    Coverage(uint32_t i, uint32_t source, uint32_t destination) {
        const uint32_t pad = std::max(source, destination) - source;
        step = 2 * destination;
        begin = std::max(i * 2 * source, pad) - pad;
        end = std::min((i + 1) * 2 * source + pad, source * step);
    }
    uint32_t weight(uint32_t i) const {
        return std::min(end, (i + 1) * step) - std::max(begin, i * step);
    }
};

inline void Fit(const Image& src, Crop crop, Image& dst, Crop target) {
    for (uint32_t y = 0; y < target.height; ++y) {
        auto* row = dst.bgra.data() + ((target.y + y) * dst.width + target.x) * 4;
        if (crop.width == target.width && crop.height == target.height) {
            std::memcpy(row, src.bgra.data() + ((crop.y + y) * src.width + crop.x) * 4, crop.width * 4);
            continue;
        }
        const Coverage cy(y, crop.height, target.height);
        for (uint32_t x = 0; x < target.width; ++x) {
            const Coverage cx(x, crop.width, target.width);
            uint64_t alpha = 0, colors[3]{};
            for (uint32_t j = cy.begin / cy.step; j * cy.step < cy.end; ++j) {
                const auto* p = src.bgra.data() + ((crop.y + j) * src.width + crop.x) * 4;
                for (uint32_t i = cx.begin / cx.step; i * cx.step < cx.end; ++i) {
                    const uint64_t weight = uint64_t(cy.weight(j)) * cx.weight(i) * p[i * 4 + 3];
                    alpha += weight;
                    for (unsigned c = 0; c < 3; ++c) colors[c] += weight * p[i * 4 + c];
                }
            }
            const uint64_t area = uint64_t(cy.end - cy.begin) * (cx.end - cx.begin);
            row[4 * x + 3] = uint8_t((alpha + area / 2) / area);
            if (alpha) for (unsigned c = 0; c < 3; ++c)
                row[4 * x + c] = uint8_t((colors[c] + alpha / 2) / alpha);
        }
    }
}

inline bool DecodeApproved(const Artwork& row, std::span<const uint8_t> bytes,
                           std::span<const uint8_t> original, std::span<const uint8_t> source_alpha,
                           Image& image) {
    PngImage png;
    auto& info = png.info;
    if (!png_image_begin_read_from_memory(&info, bytes.data(), bytes.size())) return false;
    Crop crop{};
    if (!Bounds(row, info.width, info.height, crop)) return false;
    Crop target{0, 0, row.width * 4, row.height * 4};
    const size_t pixels = size_t(target.width) * target.height * 4;
    if (row.alpha == AlphaPolicy::Source && source_alpha.size() != pixels) return false;
    info.format = PNG_FORMAT_BGRA;
    Image decoded{info.width, info.height, std::vector<uint8_t>(PNG_IMAGE_SIZE(info))};
    if (!png_image_finish_read(&info, nullptr, decoded.bgra.data(), 0, nullptr)) return false;
    image = {target.width, target.height, std::vector<uint8_t>(pixels)};
    if (row.placement == Placement::SourceBounds) {
        Crop authored{}, restored{};
        if (!ContentBounds(row.width, row.height, original, authored)) return false;
        Image clipped{crop.width, crop.height, std::vector<uint8_t>(size_t(crop.width) * crop.height * 4)};
        Fit(decoded, crop, clipped, {0, 0, crop.width, crop.height});
        if (!ContentBounds(crop.width, crop.height, clipped.bgra, restored)) return false;
        const uint64_t a = uint64_t(restored.width) * authored.height;
        const uint64_t b = uint64_t(restored.height) * authored.width;
        if (a * 4 < b * 3 || a * 4 > b * 5) return false;
        crop = {crop.x + restored.x, crop.y + restored.y, restored.width, restored.height};
        target = {authored.x * 4, authored.y * 4, authored.width * 4, authored.height * 4};
    }
    Fit(decoded, crop, image, target);
    return true;
}
