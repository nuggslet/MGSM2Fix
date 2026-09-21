#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace MGS1HUDMapping
{
    struct Tag
    {
        unsigned Start = 0;
        unsigned Count = 0;
        unsigned Group = 0;
    };

    struct Span
    {
        unsigned Start = 0;
        unsigned Count = 0;
        std::optional<unsigned> Group;
    };

    struct Upload
    {
        unsigned Start = 0;
        unsigned Count = 0;
        unsigned ByteOffset = 0;
    };

    // Storage can be reused before execution, so its data pointer and length must also match.
    struct CommandSnapshot
    {
        uintptr_t Storage = 0;
        uintptr_t Data = 0;
        unsigned WordCount = 0;

        CommandSnapshot() = default;

        template<typename Buffer>
        explicit CommandSnapshot(const Buffer *buffer)
        {
            if (!buffer) {
                return;
            }
            Storage = reinterpret_cast<uintptr_t>(buffer);
            Data = reinterpret_cast<uintptr_t>(buffer->Commands);
            WordCount = buffer->WordCount;
        }

        template<typename Buffer>
        bool Matches(const Buffer *buffer) const
        {
            return buffer && Storage == reinterpret_cast<uintptr_t>(buffer)
                && Data == reinterpret_cast<uintptr_t>(buffer->Commands) && WordCount == buffer->WordCount;
        }
    };

    // Follows one native submission through staging copies and GPU uploads so draw ranges retain their HUD identities.
    class Submission
    {
    public:
        bool Begin(uint64_t generation, uintptr_t source, unsigned count, std::span<const Tag> tags)
        {
            End();
            if (!generation || !source || !count || count > SIZE_MAX / 20) {
                return false;
            }
            if (source > UINTPTR_MAX - static_cast<size_t>(count) * 20) {
                return false;
            }
            unsigned previousEnd = 0;
            for (const auto & tag : tags) {
                if (!tag.Count || tag.Start < previousEnd || tag.Start > count || tag.Count > count - tag.Start) {
                    return false;
                }
                previousEnd = tag.Start + tag.Count;
            }
            Generation = generation;
            Source = source;
            Count = count;
            Tags.assign(tags.begin(), tags.end());
            return true;
        }

        void End()
        {
            Generation = 0;
            Source = 0;
            Count = 0;
            Tags.clear();
            Staging = 0;
            Staged = {};
        }

        std::optional<unsigned> MatchUpload(uint64_t generation, uintptr_t source, size_t bytes) const
        {
            if (!Generation || generation != Generation || source < Source || !bytes || bytes % 20) {
                return {};
            }
            const uintptr_t offset = source - Source;
            const size_t size = static_cast<size_t>(Count) * 20;
            if (offset % 20 || offset > size || bytes > size - offset) {
                return {};
            }
            return static_cast<unsigned>(offset / 20);
        }

        bool RecordCopy(uint64_t generation, uintptr_t source, uintptr_t destination, size_t bytes)
        {
            Staging = 0;
            Staged = {};
            const auto start = MatchUpload(generation, source, bytes);
            if (!start || !destination || destination > UINTPTR_MAX - bytes) {
                return false;
            }
            Staging = destination;
            Staged = { *start, static_cast<unsigned>(bytes / 20), 0 };
            return true;
        }

        std::optional<Upload> MatchStagingUpload(
            uint64_t generation, uintptr_t source, unsigned bufferBytes, unsigned left, unsigned right) const
        {
            if (left >= right || right > bufferBytes || left % 20) {
                return {};
            }
            auto range = MatchStagingRange(generation, source, right - left);
            if (range) {
                range->ByteOffset = left;
            }
            return range;
        }

        std::optional<Upload> RecordStagingCopy(
            uint64_t generation, uintptr_t source, uintptr_t destination, size_t bytes)
        {
            if (!Generation || generation != Generation || !destination || !bytes || destination > UINTPTR_MAX - bytes
                || source > UINTPTR_MAX - bytes) {
                return {};
            }
            const auto range = MatchStagingRange(generation, source, bytes);
            if (range) {
                Staging = destination;
                Staged = *range;
            } else if (Staging && destination < Staging + static_cast<size_t>(Staged.Count) * 20
                && destination + bytes > Staging) {
                Staging = 0;
                Staged = {};
            }
            return range;
        }

        std::optional<std::vector<Span>> SplitUpload(uint64_t generation, const Upload & upload, unsigned stride,
            unsigned byteOffset, unsigned start, unsigned count) const
        {
            if (stride != 20 || byteOffset % 20 || upload.ByteOffset % 20 || upload.Start > Count
                || upload.Count > Count - upload.Start) {
                return {};
            }
            const uint64_t begin = static_cast<uint64_t>(byteOffset) + static_cast<uint64_t>(start) * 20;
            if (begin < upload.ByteOffset) {
                return {};
            }
            const uint64_t relative = (begin - upload.ByteOffset) / 20;
            if (relative > upload.Count || count > upload.Count - relative) {
                return {};
            }
            return Split(generation, upload.Start + static_cast<unsigned>(relative), count);
        }

        std::optional<std::vector<Span>> Split(uint64_t generation, unsigned start, unsigned count) const
        {
            if (!Generation || generation != Generation || !count || start > Count || count > Count - start) {
                return {};
            }
            const unsigned end = start + count;
            unsigned cursor = start;
            std::vector<Span> spans;
            for (const auto & tag : Tags) {
                if (tag.Start + tag.Count <= cursor) {
                    continue;
                }
                if (tag.Start >= end) {
                    break;
                }
                if (cursor < tag.Start) {
                    spans.push_back({ cursor, tag.Start - cursor, {} });
                    cursor = tag.Start;
                }
                const unsigned tagEnd = tag.Start + tag.Count < end ? tag.Start + tag.Count : end;
                spans.push_back({ cursor, tagEnd - cursor, tag.Group });
                cursor = tagEnd;
            }
            if (cursor < end) {
                spans.push_back({ cursor, end - cursor, {} });
            }
            return spans;
        }

    private:
        std::optional<Upload> MatchStagingRange(uint64_t generation, uintptr_t source, size_t size) const
        {
            if (!Generation || generation != Generation || !Staging || source < Staging || !size) {
                return {};
            }
            const uintptr_t offset = source - Staging;
            const size_t stagedBytes = static_cast<size_t>(Staged.Count) * 20;
            if (offset % 20 || offset >= stagedBytes) {
                return {};
            }
            // Copies/uploads can include unused capacity after the known vertices.
            const size_t bytes = (std::min)(size, stagedBytes - offset);
            if (!bytes || bytes % 20) {
                return {};
            }
            return Upload { Staged.Start + static_cast<unsigned>(offset / 20), static_cast<unsigned>(bytes / 20), 0 };
        }

        uint64_t Generation = 0;
        uintptr_t Source = 0;
        unsigned Count = 0;
        std::vector<Tag> Tags;
        uintptr_t Staging = 0;
        Upload Staged;
    };
} // namespace MGS1HUDMapping