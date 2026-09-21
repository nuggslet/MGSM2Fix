#include "ketchup_png.h"
#include "../tools/ketchup_growth_fixture.h"
#include "ketchup_resource_fixture.h"

#include <iostream>

using namespace Ketchup;
using namespace Ketchup::Resources;
using namespace KetchupTests;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    catch (const std::out_of_range &) { return; }
    catch (const std::system_error &) { return; }
    throw std::runtime_error("Invalid PNG operation accepted");
}

static void Big(std::vector<unsigned char> &bytes, uint32_t value)
{
    for (const auto shift : {24, 16, 8, 0}) bytes.push_back(static_cast<unsigned char>(value >> shift));
}

static void Chunk(std::vector<unsigned char> &png, std::string_view type, std::span<const unsigned char> data)
{
    Big(png, static_cast<uint32_t>(data.size()));
    const auto first = png.size();
    png.insert(png.end(), type.begin(), type.end());
    png.insert(png.end(), data.begin(), data.end());
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = first; i < png.size(); ++i)
    {
        crc ^= png[i];
        for (size_t bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    Big(png, ~crc);
}

// Build independent PNG fixtures with filter 0 and stored DEFLATE blocks.
static std::vector<unsigned char> Png(uint32_t width, uint32_t height, unsigned char bits,
    unsigned char type, std::span<const unsigned char> raster, std::span<const unsigned char> palette = {},
    std::span<const unsigned char> alpha = {}, bool animated = false)
{
    const size_t channels = type == 2 ? 3 : type == 6 ? 4 : type == 4 ? 2 : 1;
    const size_t stride = (width * channels * bits + 7) / 8;
    Require(raster.size() == stride * height, "Invalid PNG test raster");
    std::vector<unsigned char> raw;
    for (uint32_t y = 0; y < height; ++y)
    {
        raw.push_back(0);
        raw.insert(raw.end(), raster.begin() + y * stride, raster.begin() + (y + 1) * stride);
    }
    std::vector<unsigned char> deflate {0x78, 0x01};
    for (size_t at = 0; at < raw.size();)
    {
        const auto count = static_cast<uint16_t>((std::min)(raw.size() - at, size_t{65535}));
        deflate.push_back(at + count == raw.size() ? 1 : 0);
        deflate.push_back(static_cast<unsigned char>(count));
        deflate.push_back(static_cast<unsigned char>(count >> 8));
        deflate.push_back(static_cast<unsigned char>(~count));
        deflate.push_back(static_cast<unsigned char>(~count >> 8));
        deflate.insert(deflate.end(), raw.begin() + at, raw.begin() + at + count);
        at += count;
    }
    uint32_t a = 1, b = 0;
    for (const auto byte : raw) { a = (a + byte) % 65521; b = (b + a) % 65521; }
    Big(deflate, b << 16 | a);
    std::vector<unsigned char> png {137, 80, 78, 71, 13, 10, 26, 10}, header;
    Big(header, width);
    Big(header, height);
    header.insert(header.end(), {bits, type, 0, 0, 0});
    Chunk(png, "IHDR", header);
    if (!palette.empty()) Chunk(png, "PLTE", palette);
    if (!alpha.empty()) Chunk(png, "tRNS", alpha);
    if (animated) Chunk(png, "acTL", std::array<unsigned char, 8> {0, 0, 0, 1, 0, 0, 0, 0});
    Chunk(png, "IDAT", deflate);
    Chunk(png, "IEND", {});
    return png;
}

static std::vector<unsigned char> Palette(const PcxImage &image)
{
    std::vector<unsigned char> result;
    for (const auto color : image.palette)
        for (const auto shift : {16, 8, 0}) result.push_back(static_cast<unsigned char>(color >> shift));
    return result;
}

static std::vector<uint32_t> Rgb(const PcxImage &image)
{
    std::vector<uint32_t> rgb;
    for (const auto pixel : image.pixels) rgb.push_back(image.palette.at(pixel));
    return rgb;
}

static std::vector<unsigned char> TrueColor(const PcxImage &image, bool alpha = false)
{
    std::vector<unsigned char> bytes;
    for (const auto color : Rgb(image))
    {
        for (const auto shift : {16, 8, 0}) bytes.push_back(static_cast<unsigned char>(color >> shift));
        if (alpha) bytes.push_back(255);
    }
    return Png(image.width, image.height, 8, alpha ? 6 : 2, bytes);
}

static void TestRoundTrips(const PngCodec &codec)
{
    for (auto pcx : {Cover(), FourBit()})
    {
        pcx.resize(pcx.size() + 32);
        Require(codec.Import(pcx, codec.Export(pcx)) == pcx, "Indexed PNG no-op changed original RLE/slack");
        Require(codec.Import(pcx, TrueColor(DecodePcx(pcx))) == pcx, "RGB PNG no-op changed template bytes");
        Require(codec.Import(pcx, TrueColor(DecodePcx(pcx), true)) == pcx, "Opaque RGBA no-op differs");
    }
    const auto original = Cover(), grown = GrowthFixture::GrowCover(original);
    const auto image = DecodePcx(grown);
    const auto png = Png(image.width, image.height, 8, 3, image.pixels, Palette(image));
    Require(codec.Import(original, png) == grown, "PNG import differs from deterministic G02 PCX bytes");
    auto allColors = DecodePcx(original);
    for (size_t i = 0; i < allColors.pixels.size(); ++i)
        allColors.pixels[i] = static_cast<unsigned char>(i % 256);
    Require(Rgb(DecodePcx(codec.Import(original, TrueColor(allColors)))) == Rgb(allColors),
        "Valid 256-color RGB image rejected or changed");
    auto four = FourBit();
    Put(four, 4, 5, 2);
    Put(four, 6, 2, 2);
    Put(four, 8, 12, 2);
    Put(four, 10, 3, 2);
    four[78] = 123;
    auto edited = DecodePcx(four);
    for (size_t i = 0; i < edited.pixels.size(); ++i) edited.pixels[i] = static_cast<unsigned char>(i);
    const auto duplicates = EncodePcx(four, edited);
    Require(codec.Import(duplicates, codec.Export(duplicates)) == duplicates,
        "Indexed PNG export collapsed duplicate palette indices");
    Require(codec.Import(duplicates, TrueColor(DecodePcx(duplicates))) == duplicates,
        "RGB no-op collapsed duplicate palette indices");
    auto rgb = Rgb(edited);
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = static_cast<uint32_t>(i * 1234);
    const auto mapped = MapRgb(edited, rgb);
    Require(Rgb(mapped) == rgb, "Lossless RGB mapping changed colors");
    const auto converted = codec.Import(four, TrueColor(mapped));
    CheckPcxReplacement(four, converted);
    Require(Rgb(DecodePcx(converted)) == rgb, "4-bit RGB conversion changed image colors");
}

static void TestGrayscale(const PngCodec &codec)
{
    const auto pcx = FourBit();
    for (const auto bits : std::array<unsigned char, 4> {1, 2, 4, 8})
    {
        const size_t stride = (8 * bits + 7) / 8;
        std::vector<unsigned char> packed(stride * 2);
        std::vector<uint32_t> expected;
        for (size_t i = 0; i < 16; ++i)
        {
            const auto pixel = static_cast<unsigned char>(i & ((1u << bits) - 1));
            packed[i / 8 * stride + (i % 8) * bits / 8] |=
                static_cast<unsigned char>(pixel << (8 - bits - (i % 8) * bits % 8));
            expected.push_back(uint32_t{pixel} * 255 / ((1u << bits) - 1) * 0x010101);
        }
        Require(Rgb(DecodePcx(codec.Import(pcx, Png(8, 2, bits, 0, packed)))) == expected,
            "Grayscale PNG sample expansion differs");
    }
    std::vector<unsigned char> grayAlpha(8 * 2 * 2);
    for (size_t i = 0; i < 16; ++i)
    {
        grayAlpha[i * 2] = static_cast<unsigned char>(i);
        grayAlpha[i * 2 + 1] = 255;
    }
    codec.Import(pcx, Png(8, 2, 8, 4, grayAlpha));
    grayAlpha[1] = 127;
    Reject([&] { codec.Import(pcx, Png(8, 2, 8, 4, grayAlpha)); });
}

static void TestIndexed(const PngCodec &codec)
{
    const auto four = FourBit();
    auto expected = DecodePcx(four);
    for (const auto bits : std::array<unsigned char, 4> {1, 2, 4, 8})
    {
        const size_t stride = (expected.width * bits + 7) / 8;
        std::vector<unsigned char> packed(stride * expected.height);
        for (size_t i = 0; i < expected.pixels.size(); ++i)
        {
            expected.pixels[i] = static_cast<unsigned char>(i & ((1u << bits) - 1));
            const auto x = i % expected.width, y = i / expected.width;
            packed[y * stride + x * bits / 8] |=
                static_cast<unsigned char>(expected.pixels[i] << (8 - bits - x * bits % 8));
        }
        auto palette = Palette(expected);
        palette.resize((std::min)(expected.palette.size(), size_t{1} << bits) * 3);
        const auto png = Png(expected.width, expected.height, bits, 3, packed, palette);
        Require(DecodePcx(codec.Import(four, png)).pixels == expected.pixels, "Packed PNG indices changed");
    }
    expected.palette[1] = 0x123456;
    const auto changedPalette = Png(expected.width, expected.height, 8, 3, expected.pixels, Palette(expected));
    Require(DecodePcx(codec.Import(four, changedPalette)).palette == expected.palette, "Indexed PNG palette edit lost");
    auto tooMany = expected;
    tooMany.palette.resize(32);
    tooMany.pixels[0] = 16;
    Reject([&] { codec.Import(four, Png(8, 2, 8, 3, tooMany.pixels, Palette(tooMany))); });
    Reject([&] { codec.Import(four, Png(8, 2, 8, 3, expected.pixels, Palette(expected),
        std::array<unsigned char, 1> {0})); });
}

static void TestPreservedPadding(const PngCodec &codec)
{
    auto pcx = FourBit();
    pcx.resize(128);
    const std::array<unsigned char, 8> row {0, 0xAB, 0, 0xCD, 0, 0xEF, 0, 0x71};
    AppendPcxRle(pcx, row);
    AppendPcxRle(pcx, row);
    pcx.resize((pcx.size() + 3) / 4 * 4);
    auto image = DecodePcx(pcx);
    image.pixels[0] = 1;
    const auto changed = codec.Import(pcx, Png(image.width, image.height, 8, 3, image.pixels, Palette(image)));
    size_t at = 128;
    std::vector<unsigned char> decoded;
    while (decoded.size() < 16)
    {
        const auto run = ReadPcxRun(changed, at);
        decoded.insert(decoded.end(), run.count, run.value);
    }
    Require(decoded[0] == 128, "4-bit pixel bit order differs");
    for (size_t i = 1; i < decoded.size(); ++i)
        Require(decoded[i] == row[i % 8], "Invisible stride bytes changed");
}

static void TestRejections(const PngCodec &codec)
{
    const auto pcx = FourBit();
    auto good = codec.Export(pcx);
    auto corrupt = good;
    corrupt.back() ^= 1;
    Reject([&] { codec.Import(pcx, corrupt); });
    corrupt = good;
    corrupt[20] ^= 1;
    Reject([&] { codec.Import(pcx, corrupt); });
    Reject([&] { codec.Import(pcx, std::span(good).first(20)); });
    auto bad = good;
    bad.push_back(0);
    Reject([&] { codec.Import(pcx, bad); });
    const std::vector<unsigned char> rgba(8 * 2 * 4, 127);
    Reject([&] { codec.Import(pcx, Png(8, 2, 8, 6, rgba)); });
    const std::vector<unsigned char> raster(8 * 2 * 3);
    Reject([&] { codec.Import(pcx, Png(8, 2, 8, 2, raster, {}, {}, true)); });
    Reject([&] { codec.Import(pcx, Png(4, 4, 8, 2, raster)); });
    Reject([&] { codec.Import(pcx, Png(8, 2, 16, 2, std::vector<unsigned char>(8 * 2 * 6))); });
    auto tall = FourBit();
    Put(tall, 10, 2, 2);
    tall.insert(tall.end(), {0xC8, 0});
    auto image = DecodePcx(tall);
    std::vector<uint32_t> rgb(image.pixels.size());
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = static_cast<uint32_t>(i % 17);
    Reject([&] { MapRgb(image, rgb); });
    std::vector<unsigned char> bytes;
    for (const auto color : rgb)
        for (const auto shift : {16, 8, 0}) bytes.push_back(static_cast<unsigned char>(color >> shift));
    Reject([&] { codec.Import(tall, Png(image.width, image.height, 8, 2, bytes)); });
    image = DecodePcx(Cover());
    rgb.resize(image.pixels.size());
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = static_cast<uint32_t>(i % 257);
    Reject([&] { MapRgb(image, rgb); });
    bytes.clear();
    for (const auto color : rgb)
        for (const auto shift : {16, 8, 0}) bytes.push_back(static_cast<unsigned char>(color >> shift));
    Reject([&] { codec.Import(Cover(), Png(image.width, image.height, 8, 2, bytes)); });
}

static void TestRasterBudget()
{
    for (const uint32_t height : {512u, 513u})
    {
        auto pcx = Cover();
        pcx.resize(128);
        Put(pcx, 8, 32767, 2);
        Put(pcx, 10, height - 1, 2);
        Put(pcx, 66, 32768, 2);
        for (size_t left = size_t{32768} * height; left;)
        {
            const auto count = (std::min)(left, size_t{62});
            pcx.push_back(static_cast<unsigned char>(0xC0 + count));
            pcx.push_back(0);
            left -= count;
        }
        pcx.push_back(12);
        pcx.resize(pcx.size() + 768);
        if (height == 512)
            Require(DecodePcx(pcx).pixels.size() == 16 * 1024 * 1024, "Exact pixel budget was rejected");
        else Reject([&] { DecodePcx(pcx); });
    }
}

int main()
{
    try
    {
        const PngCodec codec;
        TestRoundTrips(codec);
        TestIndexed(codec);
        TestGrayscale(codec);
        TestPreservedPadding(codec);
        TestRejections(codec);
        TestRasterBudget();
        std::cout << "Ketchup PNG templates, palettes, lossless RGB mapping, native PCX encoding and rejection tests passed\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
