// The pictures of better_preview.pack (its layout: art/make_pack.py), and one figure put together from them.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace pictures {
// All positions are in the pixels of the art: the mannequin's picture, 614 x 922. Some shoes reach 5 pixels below it.
constexpr int width = 614, height = 932;

// One zlib stream (RFC 1950, 1951). False if it is broken or does not fill `out` exactly.
class Inflate {
public:
    static bool run(const uint8_t* from, size_t size, std::vector<uint8_t>& out)
    {
        Inflate z{from, size, out};
        return size > 2 && (from[0] & 15) == 8 && !(from[1] & 32) && z.all() && z.n_ == out.size();
    }

private:
    struct Codes {
        uint16_t count[16]{}, symbol[288]{};
        uint16_t quick[512]{}; // by the next 9 bits: the symbol * 16 + its length, 0 = longer than 9
        void make(const uint8_t* lengths, int n)
        {
            std::fill(std::begin(count), std::end(count), uint16_t{0});
            for (int i = 0; i < n; ++i)
                ++count[lengths[i]];
            count[0] = 0;
            uint16_t at[16]{};
            for (int i = 1; i < 15; ++i)
                at[i + 1] = at[i] + count[i];
            for (int i = 0; i < n; ++i)
                if (lengths[i])
                    symbol[at[lengths[i]]++] = static_cast<uint16_t>(i);
            std::fill(std::begin(quick), std::end(quick), uint16_t{0});
            for (int length = 1, code = 0, k = 0; length <= 9; ++length, code <<= 1)
                for (int i = 0; i < count[length]; ++i, ++code, ++k) {
                    int turned = 0; // the first bit of a code comes lowest
                    for (int b = 0; b < length; ++b)
                        turned |= (code >> b & 1) << (length - 1 - b);
                    for (; turned < 512; turned += 1 << length)
                        quick[turned] = static_cast<uint16_t>(symbol[k] << 4 | length);
                }
        }
    };

    const uint8_t* in_;
    size_t size_;
    std::vector<uint8_t>& out_;
    size_t at_ = 2, n_ = 0;
    uint64_t bits_ = 0;
    int have_ = 0;
    bool bad_ = false;

    Inflate(const uint8_t* in, size_t size, std::vector<uint8_t>& out) : in_(in), size_(size), out_(out) {}

    int take(int n)
    {
        while (have_ < n) {
            if (at_ >= size_) {
                bad_ = true;
                return 0;
            }
            bits_ |= static_cast<uint64_t>(in_[at_++]) << have_;
            have_ += 8;
        }
        const auto v = static_cast<int>(bits_ & ((1u << n) - 1));
        bits_ >>= n;
        have_ -= n;
        return v;
    }

    int next(const Codes& c)
    {
        while (have_ < 48 && at_ < size_) {
            bits_ |= static_cast<uint64_t>(in_[at_++]) << have_;
            have_ += 8;
        }
        const int found = c.quick[bits_ & 511], bits = found & 15;
        if (found && bits <= have_) {
            bits_ >>= bits;
            have_ -= bits;
            return found >> 4;
        }
        int code = 0, first = 0, index = 0;
        for (int length = 1; length < 16 && !bad_; ++length) {
            code |= take(1);
            const int count = c.count[length];
            if (code - count < first)
                return c.symbol[index + (code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        bad_ = true;
        return 0;
    }

    void block(const Codes& literal, const Codes& distance)
    {
        static constexpr uint16_t length_from[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static constexpr uint8_t length_more[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        static constexpr uint16_t back_from[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        static constexpr uint8_t back_more[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        while (!bad_) {
            const int s = next(literal);
            if (bad_ || s == 256)
                return;
            if (s < 256) {
                if (n_ >= out_.size())
                    bad_ = true;
                else
                    out_[n_++] = static_cast<uint8_t>(s);
                continue;
            }
            if (s > 285) {
                bad_ = true;
                return;
            }
            const size_t length = length_from[s - 257] + static_cast<size_t>(take(length_more[s - 257]));
            const int d = next(distance);
            if (bad_ || d > 29) {
                bad_ = true;
                return;
            }
            const size_t back = back_from[d] + static_cast<size_t>(take(back_more[d]));
            if (back > n_ || length > out_.size() - n_) {
                bad_ = true;
                return;
            }
            for (size_t i = 0; i < length; ++i, ++n_)
                out_[n_] = out_[n_ - back];
        }
    }

    bool stored()
    {
        at_ -= static_cast<size_t>(have_ / 8); // whole bytes read ahead
        bits_ = 0;
        have_ = 0;
        if (at_ + 4 > size_)
            return false;
        const size_t length = in_[at_] | in_[at_ + 1] << 8;
        at_ += 4;
        if (length > size_ - at_ || length > out_.size() - n_)
            return false;
        std::memcpy(out_.data() + n_, in_ + at_, length);
        at_ += length;
        n_ += length;
        return true;
    }

    bool all()
    {
        Codes literal, distance;
        for (bool last = false; !last;) {
            last = take(1) != 0;
            const int type = take(2);
            uint8_t lengths[320]{};
            if (bad_ || type == 3)
                return false;
            if (type == 0) {
                if (!stored())
                    return false;
                continue;
            }
            if (type == 1) {
                for (int i = 0; i < 288; ++i)
                    lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                literal.make(lengths, 288);
                std::fill_n(lengths, 30, uint8_t{5});
                distance.make(lengths, 30);
            } else {
                static constexpr uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                const int literals = take(5) + 257, distances = take(5) + 1, codes = take(4) + 4;
                if (literals > 286 || distances > 30)
                    return false;
                for (int i = 0; i < codes; ++i)
                    lengths[order[i]] = static_cast<uint8_t>(take(3));
                literal.make(lengths, 19);
                std::fill(std::begin(lengths), std::end(lengths), uint8_t{0});
                for (int i = 0; i < literals + distances;) {
                    const int s = next(literal);
                    if (bad_)
                        return false;
                    if (s < 16) {
                        lengths[i++] = static_cast<uint8_t>(s);
                        continue;
                    }
                    if (s == 16 && i == 0)
                        return false;
                    const uint8_t same = s == 16 ? lengths[i - 1] : uint8_t{0};
                    int n = s == 16 ? 3 + take(2) : s == 17 ? 3 + take(3) : 11 + take(7);
                    if (i + n > literals + distances)
                        return false;
                    while (n--)
                        lengths[i++] = same;
                }
                literal.make(lengths, literals);
                distance.make(lengths + literals, distances);
            }
            block(literal, distance);
            if (bad_)
                return false;
        }
        return true;
    }
};

struct Picture {
    int w = 0, h = 0;
    std::vector<uint8_t> data; // 256 colours, then the pixels
    int at(int x, int y) const { return data[1024 + static_cast<size_t>(y) * w + x]; }
};

// The file is mapped, not read: only what is shown gets into memory.
class Pack {
public:
    Pack() = default;
    Pack(const Pack&) = delete;
    Pack& operator=(const Pack&) = delete;
    ~Pack()
    {
        if (data_)
            UnmapViewOfFile(data_);
    }

    bool open(const std::wstring& path)
    {
        const auto file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        LARGE_INTEGER size{};
        GetFileSizeEx(file, &size);
        const auto map = size.QuadPart > 8 ? CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
        CloseHandle(file);
        if (!map)
            return false;
        data_ = static_cast<const uint8_t*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
        CloseHandle(map);
        size_ = static_cast<size_t>(size.QuadPart);
        if (!data_ || std::memcmp(data_, "BPP1", 4) != 0)
            return false;
        const auto n = number<uint32_t>(4);
        if (n > (size_ - 8) / entry)
            return false;
        count_ = n;
        return true;
    }

    size_t count() const { return count_; }

    bool load(const std::string& name, Picture& out) const
    {
        size_t low = 0, high = count_;
        while (low < high) {
            const auto mid = (low + high) / 2;
            const auto at = 8 + mid * entry;
            const auto order = std::strncmp(name.c_str(), reinterpret_cast<const char*>(data_ + at), 24);
            if (order == 0)
                return unpack(at, out);
            (order < 0 ? high : low) = order < 0 ? mid : mid + 1;
        }
        return false;
    }

private:
    static constexpr size_t entry = 36;
    const uint8_t* data_ = nullptr;
    size_t size_ = 0, count_ = 0;

    template <class T> T number(size_t at) const
    {
        T v;
        std::memcpy(&v, data_ + at, sizeof v);
        return v;
    }

    bool unpack(size_t at, Picture& out) const
    {
        out.w = number<uint16_t>(at + 24);
        out.h = number<uint16_t>(at + 26);
        const size_t from = number<uint32_t>(at + 28), length = number<uint32_t>(at + 32), pixels = static_cast<size_t>(out.w) * out.h;
        if (from > size_ || length > size_ - from || !pixels || pixels > 4u << 20)
            return false;
        out.data.resize(1024 + pixels);
        return Inflate::run(data_ + from, length, out.data);
    }
};

struct Part {
    std::string name;
    float x = 0, y = 0, w = 0, h = 0;
    float colour[4]{1, 1, 1, 1};
    // Trousers in boots: nothing of the leg left and right of `split` shows from these rows on. Below 0, for boots under trousers: only from there on.
    float split = 0, ends[2]{1e6f, 1e6f};
    bool hides(int column, int row) const
    {
        const float end = ends[column >= split];
        return end < 0 ? row < -end : row >= end;
    }
};

// "<name> <x> <y> <w> <h> <rrggbb> <alpha>[ <split> <left end> <right end>];..." in drawing order. False if any of it cannot be read.
inline bool parse(const std::string& text, std::vector<Part>& out)
{
    for (size_t from = 0; from < text.size();) {
        const auto to = (std::min)(text.find(';', from), text.size());
        char name[25]{};
        unsigned rgb = 0;
        Part p;
        const int read = std::sscanf(text.substr(from, to - from).c_str(), "%24s %f %f %f %f %6x %f %f %f %f", name, &p.x, &p.y, &p.w, &p.h, &rgb, &p.colour[3], &p.split, p.ends, p.ends + 1);
        if ((read != 7 && read != 10) ||
            !(p.w > 0 && p.h > 0 && p.w < 4096 && p.h < 4096 && std::fabs(p.x) < 4096 && std::fabs(p.y) < 4096 && p.colour[3] >= 0 && p.colour[3] <= 1))
            return false;
        p.name = name;
        for (int i = 0; i < 3; ++i)
            p.colour[i] = static_cast<float>(rgb >> (16 - 8 * i) & 255) / 255;
        out.push_back(p);
        from = to + 1;
    }
    return true;
}

// One picture of width x height, r, g, b, a: the parts over each other. The names of those that are not in the pack go into `missing`.
class Figure {
public:
    std::vector<uint8_t> pixels;

    void make(const Pack& pack, const std::vector<Part>& parts, std::string& missing)
    {
        sum_.resize(static_cast<size_t>(width) * height * 4); // colours times alpha, so that parts and edges mix rightly
        for (int y = top_; y < bottom_; ++y) // the figure before
            std::fill_n(&sum_[(static_cast<size_t>(y) * width + left_) * 4], (std::max)(0, right_ - left_) * 4, 0.f);
        left_ = width, top_ = height, right_ = bottom_ = 0;
        Picture picture;
        for (const auto& part : parts) {
            if (pack.load(part.name, picture))
                add(picture, part);
            else
                missing += " " + part.name;
        }
        finish();
    }

private:
    std::vector<float> sum_;
    int left_ = width, top_ = height, right_ = 0, bottom_ = 0; // what the parts cover

    void add(const Picture& from, const Part& p)
    {
        const int left = (std::max)(0, static_cast<int>(std::ceil(p.x - .5f))), right = (std::min)(width, static_cast<int>(std::ceil(p.x + p.w - .5f)));
        const int top = (std::max)(0, static_cast<int>(std::ceil(p.y - .5f))), bottom = (std::min)(height, static_cast<int>(std::ceil(p.y + p.h - .5f)));
        const float across = from.w / p.w, down = from.h / p.h;
        left_ = (std::min)(left_, left), top_ = (std::min)(top_, top), right_ = (std::max)(right_, right), bottom_ = (std::max)(bottom_, bottom);
        float colours[256][4]; // times alpha
        for (int k = 0; k < 256; ++k) {
            const auto* s = from.data.data() + k * 4;
            colours[k][3] = s[3] / 255.f;
            for (int i = 0; i < 3; ++i)
                colours[k][i] = s[i] / 255.f * colours[k][3];
        }
        const bool plain = across == 1 && down == 1 && p.x == std::floor(p.x) && p.y == std::floor(p.y); // pixel on pixel
        for (int y = top; plain && y < bottom; ++y) {
            const auto* row = from.data.data() + 1024 + static_cast<size_t>(y - static_cast<int>(p.y)) * from.w;
            auto* to = &sum_[(static_cast<size_t>(y) * width + left) * 4];
            for (int x = left; x < right; ++x, to += 4) {
                const auto* c = colours[row[x - static_cast<int>(p.x)]];
                if (c[3] <= 0 || p.hides(x, y))
                    continue;
                const float rest = 1 - c[3] * p.colour[3];
                for (int i = 0; i < 3; ++i)
                    to[i] = c[i] * p.colour[i] * p.colour[3] + to[i] * rest;
                to[3] = c[3] * p.colour[3] + to[3] * rest;
            }
        }
        for (int y = top; !plain && y < bottom; ++y) {
            const float v = (y + .5f - p.y) * down - .5f, fy = v - std::floor(v);
            const int y0 = std::clamp(static_cast<int>(std::floor(v)), 0, from.h - 1), y1 = (std::min)(y0 + (v > 0), from.h - 1);
            for (int x = left; x < right; ++x) {
                const float u = (x + .5f - p.x) * across - .5f, fx = u - std::floor(u);
                const int x0 = std::clamp(static_cast<int>(std::floor(u)), 0, from.w - 1), x1 = (std::min)(x0 + (u > 0), from.w - 1);
                float c[4]{};
                const auto mix = [&](int sx, int sy, float share) {
                    const auto* s = colours[from.at(sx, sy)];
                    for (int i = 0; i < 4; ++i)
                        c[i] += s[i] * share;
                };
                mix(x0, y0, (1 - fx) * (1 - fy));
                if (fx > 0)
                    mix(x1, y0, fx * (1 - fy));
                if (fy > 0)
                    mix(x0, y1, (1 - fx) * fy);
                if (fx > 0 && fy > 0)
                    mix(x1, y1, fx * fy);
                if (c[3] <= 0 || p.hides(x, y))
                    continue;
                auto* to = &sum_[(static_cast<size_t>(y) * width + x) * 4];
                const float alpha = c[3] * p.colour[3], rest = 1 - alpha;
                for (int i = 0; i < 3; ++i)
                    to[i] = c[i] * p.colour[i] * p.colour[3] + to[i] * rest;
                to[3] = alpha + to[3] * rest;
            }
        }
    }

    bool beside(size_t i) const
    {
        const auto row = static_cast<size_t>(width) * 4;
        const auto three = [&](size_t k) { return sum_[k - 1] + sum_[k + 3] + sum_[k + 7]; }; // the alpha of left, middle and right
        return three(i - row) + three(i) + three(i + row) > 0;
    }

    // The overlay wants plain colours. Empty pixels beside the figure take its colour, or its edge gets dark when it is scaled.
    void finish()
    {
        pixels.assign(static_cast<size_t>(width) * height * 4, 0);
        for (int y = top_; y < bottom_; ++y)
            for (int x = left_; x < right_; ++x) {
                const auto i = (static_cast<size_t>(y) * width + x) * 4;
                const auto* s = &sum_[i];
                if (s[3] <= 0)
                    continue;
                for (int k = 0; k < 3; ++k)
                    pixels[i + k] = static_cast<uint8_t>((std::min)(255.f, s[k] / s[3] * 255 + .5f));
                pixels[i + 3] = static_cast<uint8_t>((std::min)(255.f, s[3] * 255 + .5f));
            }
        for (int y = (std::max)(0, top_ - 1); y < (std::min)(height, bottom_ + 1); ++y)
            for (int x = (std::max)(0, left_ - 1); x < (std::min)(width, right_ + 1); ++x) {
                const auto here = (static_cast<size_t>(y) * width + x) * 4;
                if (sum_[here + 3] > 0 || (x > 1 && x < width - 2 && y > 0 && y < height - 1 && !beside(here)))
                    continue;
                unsigned total[3]{}, found = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (x + dx < 0 || x + dx >= width || y + dy < 0 || y + dy >= height)
                            continue;
                        const auto i = (static_cast<size_t>(y + dy) * width + x + dx) * 4;
                        if (sum_[i + 3] <= 0)
                            continue;
                        ++found;
                        for (int k = 0; k < 3; ++k)
                            total[k] += pixels[i + k];
                    }
                for (int k = 0; found && k < 3; ++k)
                    pixels[(static_cast<size_t>(y) * width + x) * 4 + k] = static_cast<uint8_t>(total[k] / found);
            }
    }
};
} // namespace pictures
