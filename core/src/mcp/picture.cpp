// SPDX-License-Identifier: AGPL-3.0-only
// The picture of render_preview (spec 5.2) for a client that can see: level over time on top, the played notes in the
// middle, a spectrogram with a logarithmic frequency axis below. Own PNG writer (indexed colours, fixed Huffman codes)
// and own small font: core/ has no image library.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "sound.h"
#include "sqn/fft.h"
#include "sqn/math.h"
#include "sqn/meter.h"

namespace sqn::mcp {
namespace {

// ---------------------------------------------------------------- PNG

uint32_t crc32(const std::string& s) {
    uint32_t c = 0xffffffffu;
    for (const char ch : s) {
        c ^= static_cast<unsigned char>(ch);
        for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

void big32(std::string& o, uint32_t v) {
    for (int i = 3; i >= 0; --i) o += static_cast<char>((v >> (8 * i)) & 0xffu);
}

void chunk(std::string& png, const char* type, const std::string& data) {
    big32(png, static_cast<uint32_t>(data.size()));
    const std::string body = type + data;
    png += body;
    big32(png, crc32(body));
}

// Deflate (RFC 1951): one block with the fixed codes; a repetition is looked for at the two distances that matter in a
// picture, the pixel to the left and the pixel above.
struct Bits {
    std::string out;
    uint32_t hold = 0;
    int count = 0;
    void put(uint32_t value, int n) {  // lowest bit first
        hold |= value << count;
        for (count += n; count >= 8; count -= 8, hold >>= 8) out += static_cast<char>(hold & 0xffu);
    }
    void code(uint32_t value, int n) {  // a Huffman code goes highest bit first
        uint32_t turned = 0;
        for (int i = 0; i < n; ++i) turned |= ((value >> i) & 1u) << (n - 1 - i);
        put(turned, n);
    }
    void symbol(uint32_t s) {
        if (s < 144) code(0x30 + s, 8);
        else if (s < 256) code(0x190 + s - 144, 9);
        else if (s < 280) code(s - 256, 7);
        else code(0xc0 + s - 280, 8);
    }
};

void repeat(Bits& b, size_t length, size_t distance) {
    static constexpr int kLength[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr int kDistance[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                          193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    int i = 28;
    while (static_cast<size_t>(kLength[i]) > length) --i;
    b.symbol(static_cast<uint32_t>(257 + i));
    b.put(static_cast<uint32_t>(length) - static_cast<uint32_t>(kLength[i]), i < 8 || i == 28 ? 0 : (i - 4) / 4);
    int d = 29;
    while (static_cast<size_t>(kDistance[d]) > distance) --d;
    b.code(static_cast<uint32_t>(d), 5);
    b.put(static_cast<uint32_t>(distance) - static_cast<uint32_t>(kDistance[d]), d < 4 ? 0 : (d - 2) / 2);
}

std::string zlib(const std::string& data, size_t row) {
    Bits b;
    b.out = "\x78\x01";
    b.put(1, 1);  // last block
    b.put(1, 2);  // fixed codes
    for (size_t at = 0; at < data.size();) {
        size_t best = 0, distance = 0;
        for (const size_t d : {size_t{1}, row}) {
            if (d > at || d > 32768) continue;
            size_t n = 0;
            while (n < 258 && at + n < data.size() && data[at + n] == data[at + n - d]) ++n;
            if (n > best) best = n, distance = d;
        }
        if (best >= 3) {
            repeat(b, best, distance);
            at += best;
        } else {
            b.symbol(static_cast<unsigned char>(data[at++]));
        }
    }
    b.symbol(256);
    b.put(0, 7);  // fill the last byte
    uint32_t a = 1, s = 0;
    for (const char c : data) a = (a + static_cast<unsigned char>(c)) % 65521u, s = (s + a) % 65521u;
    big32(b.out, (s << 16) | a);
    return b.out;
}

// ---------------------------------------------------------------- canvas

constexpr int kWidth = 760, kHeight = 490;
constexpr int kLeft = 58, kRight = 688;  // the time axis of all three parts
constexpr int kLevelTop = 22, kLevelBottom = 134;
constexpr int kNoteTop = 142, kNoteRow = 16, kNoteRows = 3;
constexpr int kSpecTop = 196, kSpecBottom = 464;
constexpr double kFloorDb = -80.0, kLevelFloorDb = -60.0, kLowHz = 30.0, kHighHz = 20000.0;

constexpr int kColours = 64;  // the spectrogram's, from silent to full scale
enum Colour : uint8_t { Back = kColours, Grid, Ink, Faint, Peak, Rms, NoteBar };

std::string palette() {
    // Black, blue, purple, red, orange, yellow, white: louder is always lighter.
    static constexpr int kStops[7][3] = {{0, 0, 0}, {20, 20, 110}, {95, 20, 140}, {185, 35, 90}, {240, 110, 20}, {250, 210, 40}, {255, 255, 235}};
    std::string o;
    for (int i = 0; i < kColours; ++i) {
        const int at = i * 6, k = std::min(at / (kColours - 1), 5), f = at - k * (kColours - 1);
        for (int c = 0; c < 3; ++c) o += static_cast<char>(kStops[k][c] + (kStops[k + 1][c] - kStops[k][c]) * f / (kColours - 1));
    }
    for (const uint32_t rgb : {0xffffffu, 0xd0d0d0u, 0x000000u, 0x707070u, 0x9ec5f0u, 0x1c5fb0u, 0xffd870u})
        for (int shift = 16; shift >= 0; shift -= 8) o += static_cast<char>((rgb >> shift) & 0xffu);
    return o;
}

// 5 x 7 dots per character, rows from the top.
struct Glyph {
    char c;
    const char* dots;
};
constexpr Glyph kFont[] = {
    {'0', ".###.#...##..###.#.###..##...#.###."}, {'1', "..#...##....#....#....#....#...###."},
    {'2', ".###.#...#....#...#...#...#...#####"}, {'3', "####.....#....#.###.....#....#####."},
    {'4', "...#...##..#.#.#..#.#####...#....#."}, {'5', "######....####.....#....##...#.###."},
    {'6', "..##..#...#....####.#...##...#.###."}, {'7', "#####....#...#...#...#....#....#..."},
    {'8', ".###.#...##...#.###.#...##...#.###."}, {'9', ".###.#...##...#.####....#...#..##.."},
    {'-', "...............#####..............."}, {'#', ".#.#..#.#.#####.#.#.#####.#.#..#.#."},
    {'A', ".###.#...##...#######...##...##...#"}, {'B', "####.#...##...#####.#...##...#####."},
    {'C', ".###.#...##....#....#....#...#.###."}, {'D', "####.#...##...##...##...##...#####."},
    {'E', "######....#....####.#....#....#####"}, {'F', "######....#....####.#....#....#...."},
    {'G', ".###.#...##....#.####...##...#.####"}, {'H', "#...##...##...#######...##...##...#"},
    {'L', "#....#....#....#....#....#....#####"}, {'V', "#...##...##...##...##...#.#.#...#.."},
    {'a', "...........###.....#.#####...#.####"}, {'d', "....#....#.##.##..###...##...#.####"},
    {'e', "...........###.#...#######.....###."}, {'f', "..##..#..#.#...###...#....#....#..."},
    {'i', "..#........##....#....#....#...###."}, {'k', "#....#....#..#.#.#..##...#.#..#..#."},
    {'l', ".##....#....#....#....#....#...###."}, {'m', "..........##.#.#.#.##.#.##.#.##.#.#"},
    {'n', "..........#.##.##..##...##...##...#"}, {'o', "...........###.#...##...##...#.###."},
    {'r', "..........#.##.##..##....#....#...."}, {'s', "...........#####.....###.....#####."},
    {'t', ".#....#...###...#....#....#..#..##."}, {'v', "..........#...##...##...#.#.#...#.."},
    {'z', "..........#####...#...#...#...#####"}};

struct Canvas {
    std::string pixels = std::string(static_cast<size_t>(kWidth) * kHeight, static_cast<char>(Back));
    void dot(int x, int y, uint8_t c) {
        if (x >= 0 && x < kWidth && y >= 0 && y < kHeight) pixels[static_cast<size_t>(y) * kWidth + static_cast<size_t>(x)] = static_cast<char>(c);
    }
    void fill(int x0, int y0, int x1, int y1, uint8_t c) {  // x1 and y1 not included
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) dot(x, y, c);
    }
    static int width(const std::string& s, int scale) { return static_cast<int>(s.size()) * 6 * scale - scale; }
    void text(int x, int y, const std::string& s, uint8_t c, int scale) {
        for (const char ch : s) {
            for (const Glyph& g : kFont)
                if (g.c == ch)
                    for (int i = 0; i < 35; ++i)
                        if (g.dots[i] == '#') fill(x + i % 5 * scale, y + i / 5 * scale, x + (i % 5 + 1) * scale, y + (i / 5 + 1) * scale, c);
            x += 6 * scale;
        }
    }
    void right(int x, int y, const std::string& s, uint8_t c, int scale) { text(x - width(s, scale), y, s, c, scale); }
};

int column(double seconds, double total) { return kLeft + static_cast<int>(seconds / total * (kRight - kLeft) + 0.5); }

int levelRow(double db) {
    return kLevelTop + static_cast<int>(std::clamp(db / kLevelFloorDb, 0.0, 1.0) * (kLevelBottom - 1 - kLevelTop) + 0.5);
}

void drawLevel(Canvas& c, const Signal& s) {
    for (int db = 0; db >= static_cast<int>(kLevelFloorDb); db -= 20) {
        c.fill(kLeft, levelRow(db), kRight, levelRow(db) + 1, Grid);
        c.right(kLeft - 6, levelRow(db) - 7, std::to_string(db), Ink, 2);
    }
    const size_t n = s.l.size(), columns = kRight - kLeft;
    for (size_t x = 0; x < columns; ++x) {
        const size_t from = n * x / columns, to = std::max(from + 1, n * (x + 1) / columns);
        const size_t a = to > 2400 ? to - 2400 : 0;
        double peak = 0, sum = 0;
        // Both over at least 25 and 50 ms, so that a low note does not comb.
        for (size_t i = to > 1200 ? std::min(from, to - 1200) : 0; i < to && i < n; ++i) peak = std::max({peak, std::fabs(s.l[i]), std::fabs(s.r[i])});
        for (size_t i = a; i < to && i < n; ++i) sum += s.l[i] * s.l[i] + s.r[i] * s.r[i];
        const int px = kLeft + static_cast<int>(x);
        const double p = meter::toDb(peak), r = 10.0 * meter::log10Of(sum / static_cast<double>(2 * (to - a)) + 1e-30);
        if (p > kLevelFloorDb) c.fill(px, levelRow(p), px + 1, kLevelBottom, Peak);
        if (r > kLevelFloorDb) c.fill(px, levelRow(r) - 1, px + 1, levelRow(r) + 2, Rms);
    }
}

double rowHz(double fromBottom) {  // 0 to 1
    static const double octaves = meter::log2Of(kHighHz / kLowHz);
    return kLowHz * static_cast<double>(math::exp2(static_cast<float>(fromBottom * octaves)));
}

int hzRow(double hz) {
    const double at = meter::log2Of(hz / kLowHz) / meter::log2Of(kHighHz / kLowHz);
    return kSpecBottom - 1 - static_cast<int>(at * (kSpecBottom - 1 - kSpecTop) + 0.5);
}

int shade(double db) { return static_cast<int>(std::clamp(1.0 - db / kFloorDb, 0.0, 1.0) * (kColours - 1) + 0.5); }

void drawSpectrogram(Canvas& c, const Signal& s) {
    constexpr int kSize = 4096, kRows = kSpecBottom - kSpecTop;
    static const Fft fft(kSize);
    const double binHz = s.rate / kSize, full = 2.0 * (kSize / 4.0) * (kSize / 4.0);  // a full scale sine reads 0 dB
    const long long frames = static_cast<long long>(s.l.size());
    std::vector<double> re(kSize), im(kSize), p(kSize / 2 + 1);
    for (int x = kLeft; x < kRight; ++x) {
        const long long at = frames * (2 * (x - kLeft) + 1) / (2 * (kRight - kLeft)) - kSize / 2;
        for (long long i = 0; i < kSize; ++i) {
            const long long j = at + i;
            const bool in = j >= 0 && j < frames;
            re[static_cast<size_t>(i)] = in ? s.l[static_cast<size_t>(j)] * fft.window[static_cast<size_t>(i)] : 0.0;
            im[static_cast<size_t>(i)] = in ? s.r[static_cast<size_t>(j)] * fft.window[static_cast<size_t>(i)] : 0.0;
        }
        fft.run(re, im);
        for (size_t k = 0; k <= kSize / 2; ++k) {
            const size_t j = (kSize - k) % kSize;
            p[k] = re[k] * re[k] + im[k] * im[k] + re[j] * re[j] + im[j] * im[j];
        }
        for (int row = 0; row < kRows; ++row) {
            const double lo = rowHz(static_cast<double>(row) / kRows) / binHz, hi = rowHz(static_cast<double>(row + 1) / kRows) / binHz;
            double v = 0;
            if (hi - lo < 1.0) {  // a row narrower than a bin: between the two around it
                const double mid = 0.5 * (lo + hi);
                const size_t k = static_cast<size_t>(mid);
                v = p[k] + (mid - static_cast<double>(k)) * (p[k + 1] - p[k]);
            } else {
                for (size_t k = static_cast<size_t>(lo + 0.5); k <= std::min<size_t>(static_cast<size_t>(hi + 0.5), kSize / 2); ++k) v = std::max(v, p[k]);
            }
            c.dot(x, kSpecBottom - 1 - row, static_cast<uint8_t>(shade(10.0 * meter::log10Of(v / full + 1e-30))));
        }
    }
    static constexpr std::pair<int, const char*> kTicks[] = {{50, "50"},     {100, "100"}, {200, "200"}, {500, "500"},
                                                             {1000, "1k"},   {2000, "2k"}, {5000, "5k"}, {10000, "10k"}};
    for (const auto& [hz, label] : kTicks) {
        for (int x = kLeft; x < kRight; x += 8) c.fill(x, hzRow(hz), x + 2, hzRow(hz) + 1, Faint);
        c.fill(kLeft - 5, hzRow(hz), kLeft, hzRow(hz) + 1, Ink);
        c.right(kLeft - 7, hzRow(hz) - 7, label, Ink, 2);
    }
    // The colour scale.
    constexpr int kBar = kRight + 14;
    for (int y = kSpecTop; y < kSpecBottom; ++y)
        c.fill(kBar, y, kBar + 12, y + 1, static_cast<uint8_t>(shade(kFloorDb * (y - kSpecTop) / (kRows - 1))));
    for (int db = 0; db >= static_cast<int>(kFloorDb); db -= 20) {
        const int y = kSpecTop + static_cast<int>(db / kFloorDb * (kRows - 1));
        c.text(kBar + 16, std::min(y, kSpecBottom - 14), std::to_string(db), Ink, 2);
    }
}

void drawNotes(Canvas& c, const std::vector<PlayedNote>& notes, double total) {
    // One bar per start and length; the notes of a chord share it.
    struct Bar {
        double start, hold;
        std::string names;
    };
    std::vector<Bar> bars;
    for (const PlayedNote& n : notes) {
        auto it = std::find_if(bars.begin(), bars.end(), [&n](const Bar& b) { return b.start == n.start && b.hold == n.hold; });
        if (it == bars.end())
            bars.push_back({n.start, n.hold, noteName(n.note)});
        else
            it->names += " " + noteName(n.note);
    }
    std::sort(bars.begin(), bars.end(), [](const Bar& a, const Bar& b) { return a.start < b.start; });
    std::array<double, kNoteRows> busy{};
    double last = 0;
    for (const Bar& b : bars) {
        int row = 0;
        while (row < kNoteRows - 1 && busy[static_cast<size_t>(row)] > b.start + 1e-9) ++row;
        busy[static_cast<size_t>(row)] = b.start + b.hold;
        last = std::max(last, b.start + b.hold);
        const int x0 = column(b.start, total), x1 = std::max(x0 + 2, column(b.start + b.hold, total)), y = kNoteTop + row * kNoteRow;
        c.fill(x0, y, x1 - 1, y + kNoteRow - 2, NoteBar);
        const int scale = Canvas::width(b.names, 2) + 4 <= x1 - x0 ? 2 : 1;  // small only where the large text does not fit
        c.text(x0 + 2, y + (2 - scale) * 3, b.names, Ink, scale);
        // Where it starts: a solid line through level and spectrogram.
        c.fill(x0, kLevelTop, x0 + 1, kLevelBottom, Faint);
        c.fill(x0, kSpecTop, x0 + 1, kSpecBottom, Back);
    }
    // The last release: a dashed line, named.
    const int x = std::min(column(last, total), kRight - 1);
    for (int y = kLevelTop; y < kSpecBottom; y += 10) {
        if (y >= kNoteTop - 4 && y < kSpecTop - 6) continue;
        c.fill(x - 1, y, x + 1, std::min(y + 6, kSpecBottom), y < kSpecTop ? Ink : Back);
    }
    const std::string word = "release";
    c.text(std::clamp(x - Canvas::width(word, 2) / 2, kLeft, kRight - Canvas::width(word, 2)), kLevelTop - 18, word, Ink, 2);
    // The title of the level part on the side the word leaves free.
    const std::string title = "Level dB";
    c.text(x > (kLeft + kRight) / 2 ? kLeft : kRight - Canvas::width(title, 2), kLevelTop - 18, title, Ink, 2);
}

}  // namespace

std::string noteName(int note) {
    static constexpr const char* kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return kNames[note % 12] + std::to_string(note / 12 - 1);
}

std::string picturePng(const Signal& s, const std::vector<PlayedNote>& notes, int& width, int& height) {
    width = kWidth, height = kHeight;
    const double total = static_cast<double>(s.l.size()) / s.rate;
    Canvas c;
    drawLevel(c, s);
    drawSpectrogram(c, s);
    drawNotes(c, notes, total);
    c.right(kLeft - 7, kSpecTop - 20, "Hz", Ink, 2);
    c.text(kRight + 14, kSpecTop - 20, "dB", Ink, 2);
    // The time axis, a tick every half second.
    for (int i = 0; i * 0.5 <= total + 1e-9; ++i) {
        const int x = std::min(column(i * 0.5, total), kRight - 1);
        c.fill(x, kSpecBottom, x + 1, kSpecBottom + 5, Ink);
        const std::string label = i % 2 ? "" : std::to_string(i / 2) + "s";  // whole seconds only
        c.text(std::min(x - Canvas::width(label, 2) / 2, kRight - Canvas::width(label, 2) + 6), kSpecBottom + 8, label, Ink, 2);
    }

    std::string rows;
    rows.reserve((kWidth + 1) * static_cast<size_t>(kHeight));
    for (int y = 0; y < kHeight; ++y) {
        rows += '\0';  // filter: none
        rows.append(c.pixels, static_cast<size_t>(y) * kWidth, kWidth);
    }
    std::string png = "\x89PNG\r\n\x1a\n", header;
    big32(header, kWidth);
    big32(header, kHeight);
    header += std::string("\x08\x03\x00\x00\x00", 5);  // 8 bit, palette
    chunk(png, "IHDR", header);
    chunk(png, "PLTE", palette());
    chunk(png, "IDAT", zlib(rows, kWidth + 1));
    chunk(png, "IEND", {});
    return png;
}

}  // namespace sqn::mcp
