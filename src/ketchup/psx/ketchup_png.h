#pragma once

#include "ketchup_resource.h"
#include "ketchup_checksum.h"

#include <wincodec.h>
#include <wrl/client.h>
#include <system_error>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace Ketchup
{
    class PngCodec
    {
        template<class T>
        using ComPtr = Microsoft::WRL::ComPtr<T>;

        static void Check(HRESULT status, const char *operation)
        {
            if (FAILED(status)) {
                throw std::system_error(static_cast<int>(status), std::system_category(), operation);
            }
        }

        struct Apartment
        {
            HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Apartment()
            {
                if (status != RPC_E_CHANGED_MODE) {
                    Check(status, "Initialize PNG COM apartment");
                }
            }
            ~Apartment()
            {
                if (SUCCEEDED(status)) {
                    CoUninitialize();
                }
            }
        } apartment;
        ComPtr<IWICImagingFactory> factory;

        static ComPtr<IStream> Stream(std::span<const unsigned char> bytes = {})
        {
            if (bytes.size() > 256 * 1024 * 1024) {
                throw std::out_of_range("PNG input exceeds the byte budget");
            }
            ComPtr<IStream> stream;
            Check(CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf()), "Create PNG memory stream");
            if (!bytes.empty()) {
                ULONG written = 0;
                Check(stream->Write(bytes.data(), static_cast<ULONG>(bytes.size()), &written), "Copy PNG input");
                if (written != bytes.size()) {
                    throw std::runtime_error("Incomplete PNG memory stream");
                }
                Check(stream->Seek({}, STREAM_SEEK_SET, nullptr), "Rewind PNG input");
            }
            return stream;
        }

        static uint32_t Big(std::span<const unsigned char> bytes, size_t at)
        {
            return uint32_t { bytes[at] } << 24 | uint32_t { bytes[at + 1] } << 16 | uint32_t { bytes[at + 2] } << 8
                | bytes[at + 3];
        }

        static void CheckContainer(std::span<const unsigned char> bytes)
        {
            if (bytes.size() > 256 * 1024 * 1024) {
                throw std::out_of_range("PNG input exceeds the byte budget");
            }
            constexpr std::array<unsigned char, 8> signature { 137, 80, 78, 71, 13, 10, 26, 10 };
            if (bytes.size() < 33 || !std::equal(signature.begin(), signature.end(), bytes.begin())
                || std::string_view(reinterpret_cast<const char *>(bytes.data() + 12), 4) != "IHDR"
                || bytes[24] == 16) {
                throw std::invalid_argument("Expected a PNG with at most 8 bits per channel");
            }
            bool ended = false;
            for (size_t at = 8; at < bytes.size();) {
                if (bytes.size() - at < 12) {
                    throw std::invalid_argument("Truncated PNG chunk");
                }
                const auto length = Big(bytes, at);
                if (length > bytes.size() - at - 12) {
                    throw std::invalid_argument("PNG chunk exceeds input");
                }
                if (Crc32(bytes.subspan(at + 4, size_t { 4 } + length)) != Big(bytes, at + 8 + length)) {
                    throw std::invalid_argument("PNG chunk CRC-32 mismatch");
                }
                const std::string_view type(reinterpret_cast<const char *>(bytes.data() + at + 4), 4);
                if (type == "acTL" || type == "fcTL" || type == "fdAT") {
                    throw std::invalid_argument("Animated PNGs are not supported");
                }
                at += size_t { 12 } + length;
                if (type == "IEND") {
                    if (length || at != bytes.size()) {
                        throw std::invalid_argument("Unsupported PNG trailing data");
                    }
                    ended = true;
                    break;
                }
            }
            if (!ended) {
                throw std::invalid_argument("Missing PNG end chunk");
            }
        }

    public:
        PngCodec()
        {
            Check(CoCreateInstance(
                      CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf())),
                "Create Windows PNG codec");
        }
        PngCodec(const PngCodec &) = delete;
        PngCodec & operator=(const PngCodec &) = delete;

        std::vector<unsigned char> Export(std::span<const unsigned char> pcx) const
        {
            auto image = Resources::DecodePcx(pcx);
            auto stream = Stream();
            ComPtr<IWICBitmapEncoder> encoder;
            Check(
                factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()), "Create PNG encoder");
            Check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize PNG encoder");
            ComPtr<IWICBitmapFrameEncode> frame;
            Check(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr), "Create PNG frame");
            Check(frame->Initialize(nullptr), "Initialize PNG frame");
            Check(frame->SetSize(image.width, image.height), "Set PNG dimensions");
            auto format = GUID_WICPixelFormat8bppIndexed;
            Check(frame->SetPixelFormat(&format), "Set indexed PNG format");
            if (format != GUID_WICPixelFormat8bppIndexed) {
                throw std::runtime_error("PNG codec did not accept indexed pixels");
            }
            ComPtr<IWICPalette> palette;
            Check(factory->CreatePalette(palette.GetAddressOf()), "Create PNG palette");
            std::vector<WICColor> colors;
            for (const auto color : image.palette) {
                colors.push_back(0xFF000000 | color);
            }
            Check(palette->InitializeCustom(colors.data(), static_cast<UINT>(colors.size())), "Initialize PNG palette");
            Check(frame->SetPalette(palette.Get()), "Set PNG palette");
            Check(frame->WritePixels(
                      image.height, image.width, static_cast<UINT>(image.pixels.size()), image.pixels.data()),
                "Write PNG pixels");
            Check(frame->Commit(), "Commit PNG frame");
            Check(encoder->Commit(), "Commit PNG");
            STATSTG stat {};
            Check(stream->Stat(&stat, STATFLAG_NONAME), "Size encoded PNG");
            if (!stat.cbSize.QuadPart || stat.cbSize.QuadPart > 256 * 1024 * 1024) {
                throw std::out_of_range("Encoded PNG exceeds the byte budget");
            }
            std::vector<unsigned char> output(static_cast<size_t>(stat.cbSize.QuadPart));
            Check(stream->Seek({}, STREAM_SEEK_SET, nullptr), "Rewind encoded PNG");
            ULONG read = 0;
            Check(stream->Read(output.data(), static_cast<ULONG>(output.size()), &read), "Read encoded PNG");
            if (read != output.size()) {
                throw std::runtime_error("Incomplete encoded PNG");
            }
            if (Import(pcx, output) != std::vector<unsigned char>(pcx.begin(), pcx.end())) {
                throw std::runtime_error("PNG export did not round-trip the template");
            }
            return output;
        }

        std::vector<unsigned char> Import(std::span<const unsigned char> pcx, std::span<const unsigned char> png) const
        {
            CheckContainer(png);
            auto image = Resources::DecodePcx(pcx);
            auto stream = Stream(png);
            ComPtr<IWICBitmapDecoder> decoder;
            Check(factory->CreateDecoderFromStream(
                      stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf()),
                "Decode PNG");
            GUID container;
            Check(decoder->GetContainerFormat(&container), "Read PNG container");
            UINT count = 0;
            Check(decoder->GetFrameCount(&count), "Read PNG frame count");
            if (container != GUID_ContainerFormatPng || count != 1) {
                throw std::invalid_argument("Expected a single-frame PNG");
            }
            ComPtr<IWICBitmapFrameDecode> frame;
            Check(decoder->GetFrame(0, frame.GetAddressOf()), "Read PNG frame");
            UINT width = 0, height = 0;
            Check(frame->GetSize(&width, &height), "Read PNG dimensions");
            if (width != image.width || height != image.height) {
                throw std::invalid_argument("PNG dimensions must match the original PCX");
            }
            WICPixelFormatGUID format;
            Check(frame->GetPixelFormat(&format), "Read PNG pixel format");
            const UINT bits = format == GUID_WICPixelFormat1bppIndexed ? 1
                : format == GUID_WICPixelFormat2bppIndexed             ? 2
                : format == GUID_WICPixelFormat4bppIndexed             ? 4
                : format == GUID_WICPixelFormat8bppIndexed             ? 8
                                                                       : 0;
            if (bits) {
                ComPtr<IWICPalette> palette;
                Check(factory->CreatePalette(palette.GetAddressOf()), "Create decoded PNG palette");
                Check(frame->CopyPalette(palette.Get()), "Read PNG palette");
                UINT capacity = 0, actual = 0;
                Check(palette->GetColorCount(&capacity), "Read PNG palette size");
                if (!capacity || capacity > 256) {
                    throw std::invalid_argument("Invalid PNG palette size");
                }
                std::vector<WICColor> colors(capacity);
                Check(palette->GetColors(capacity, colors.data(), &actual), "Read PNG palette colors");
                if (actual != capacity
                    || std::any_of(colors.begin(), colors.end(), [](auto color) { return (color >> 24) != 255; })) {
                    throw std::invalid_argument("PNG alpha is unsupported; use opaque palette colors");
                }
                for (size_t i = 0; i < (std::min)(image.palette.size(), colors.size()); ++i) {
                    image.palette[i] = colors[i] & 0xFFFFFF;
                }
                const UINT stride = (width * bits + 7) / 8;
                std::vector<unsigned char> packed(size_t { stride } * height);
                Check(frame->CopyPixels(nullptr, stride, static_cast<UINT>(packed.size()), packed.data()),
                    "Read indexed PNG pixels");
                for (UINT y = 0; y < height; ++y) {
                    for (UINT x = 0; x < width; ++x) {
                        const auto pixel = (packed[size_t { y } * stride + x * bits / 8] >> (8 - bits - x * bits % 8))
                            & ((1u << bits) - 1);
                        if (pixel >= colors.size() || pixel >= image.palette.size()) {
                            throw std::invalid_argument("PNG palette index exceeds the texture's color budget");
                        }
                        image.pixels[size_t { y } * width + x] = static_cast<unsigned char>(pixel);
                    }
                }
            } else {
                ComPtr<IWICFormatConverter> converter;
                Check(factory->CreateFormatConverter(converter.GetAddressOf()), "Create PNG RGB converter");
                Check(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr,
                          0, WICBitmapPaletteTypeCustom),
                    "Read PNG as RGBA");
                std::vector<unsigned char> rgba(image.pixels.size() * 4);
                Check(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(rgba.size()), rgba.data()),
                    "Read PNG RGBA pixels");
                std::vector<uint32_t> rgb;
                rgb.reserve(image.pixels.size());
                for (size_t i = 0; i < rgba.size(); i += 4) {
                    if (rgba[i + 3] != 255) {
                        throw std::invalid_argument(
                            "PNG alpha is unsupported; flatten to opaque RGB colors explicitly");
                    }
                    rgb.push_back(uint32_t { rgba[i] } << 16 | uint32_t { rgba[i + 1] } << 8 | rgba[i + 2]);
                }
                image = Resources::MapRgb(image, rgb);
            }
            return Resources::EncodePcx(pcx, image);
        }
    };
} // namespace Ketchup
