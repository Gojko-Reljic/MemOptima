#pragma once

#include <cstddef>
#include <cstdint>

namespace memoptima::sampling {

// Bounds disk consumption of a long-running sampling session, including its terminal record.
inline constexpr std::uint64_t kSamplingOutputMaximumBytes = 512ULL * 1024ULL * 1024ULL;

// Bounds one JSON Lines record before a reader constructs its JSON DOM.
inline constexpr std::uint64_t kSamplingRecordMaximumBytes = 32ULL * 1024ULL * 1024ULL;

// Bounds identities in one sample; analysis may intentionally use separate artifact-wide limits.
inline constexpr std::size_t kSamplingMaximumContainersPerSample = 4096U;

// Bounds scanner-produced discovery diagnostics in one sample, including any truncation marker.
inline constexpr std::size_t kSamplingMaximumDiscoveryWarningsPerSample = 4096U;

// Bounds one cgroup metric pseudo-file before parsing; seven files are held for one container.
inline constexpr std::size_t kSamplingMaximumCgroupMetricFileBytes =
    std::size_t{16} * std::size_t{1024};

// Bounds strict JSON preflight work before DOM construction. Schema validators retain their
// own exact-key rules; this global limit must cover schema-v2's 13-member memory object.
inline constexpr std::size_t kSamplingMaximumJsonNodesPerRecord = 1'048'576U;
inline constexpr std::size_t kSamplingMaximumJsonObjectMembers = 16U;
inline constexpr std::size_t kSamplingMaximumDecodedJsonStringBytes = 4096U;
inline constexpr std::size_t kSamplingMaximumDecodedJsonKeyBytes = 64U;

// Bounds scanner-produced paths and diagnostics before JSON serialization.
inline constexpr std::size_t kSamplingMaximumCgroupRootBytes = 274U;
inline constexpr std::size_t kSamplingMaximumSerializedCgroupPathBytes = 365U;

} // namespace memoptima::sampling
