#include "cli/json_writer.hpp"

#include "cli/utf8.hpp"

#include <memoptima/application_info.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <ostream>

namespace memoptima::cli {
namespace {
// A unitbuf flush from an ostream sentry destructor can terminate on older
// standard libraries. Only flush explicitly, inside the checked operation.
template <class Operation> bool checked_output(std::ostream &out, Operation operation) noexcept {
    const auto flags = out.flags();
    out.unsetf(std::ios::unitbuf);
    bool success;
    try {
        operation();
        success = out.good();
    } catch (...) {
        success = false;
    }
    out.flags(flags);
    return success;
}

constexpr std::string_view kind_name(ReportKind kind) noexcept {
    switch (kind) {
    case ReportKind::evidence_forecast:
        return "evidence_forecast";
    case ReportKind::evidence_inspection:
        return "evidence_inspection";
    case ReportKind::trends:
        return "trends";
    case ReportKind::trend_signals:
        return "trend_signals";
    case ReportKind::forecast_evaluation:
        return "forecast_evaluation";
    case ReportKind::container_assessment:
        return "container_assessment";
    }
    return {};
}

bool valid_version(std::string_view value) noexcept {
    if (value.empty() || value.size() > 64) {
        return false;
    }
    int dots = 0;
    bool digit = false;
    for (char c : value) {
        if (c == '.' && digit) {
            ++dots;
            digit = false;
        } else if (c >= '0' && c <= '9') {
            digit = true;
        } else {
            return false;
        }
    }
    return digit && (dots == 2 || dots == 3);
}

bool valid_utf8(std::string_view text) noexcept {
    for (std::size_t offset = 0; offset < text.size();) {
        const auto decoded = detail::decode_utf8(text, offset);
        if (!decoded) {
            return false;
        }
        offset += decoded->byte_count;
    }
    return true;
}
} // namespace

// Leave 8 KiB of the 80 KiB report budget for call frames and scalar conversions.
static_assert(sizeof(JsonWriter) <= 73728);

void JsonWriter::reject() noexcept {
    if (ok()) {
        error_ = out_ ? JsonError::output : JsonError::encoding;
    }
}

void JsonWriter::start(ReportKind kind) noexcept {
    const auto name = kind_name(kind);
    if (name.empty() || !valid_version(version())) {
        return reject();
    }
    begin_object();
    key("report_kind");
    string(name);
    key("report_version");
    integer(1);
    key("application_version");
    string(version());
    key("data");
    begin_object();
}

void JsonWriter::finish() noexcept {
    if (depth_ != 2 || !frames_[1].object) {
        return reject();
    }
    end(true);
    end(true);
    append("\n");
    if (!ok() || !out_) {
        return;
    }
    if (used_ != limit_) {
        return reject();
    }
    drain();
    if (!ok()) {
        return;
    }
    if (!checked_output(*out_, [this] { out_->flush(); })) {
        reject();
    }
}

void JsonWriter::drain() noexcept {
    if (!filled_) {
        return;
    }
    if (!checked_output(
            *out_, [this] { out_->write(chunk_.data(), static_cast<std::streamsize>(filled_)); })) {
        reject();
    }
    filled_ = 0;
}

void JsonWriter::append(std::string_view bytes) noexcept {
    if (!ok()) {
        return;
    }
    if (bytes.size() > limit_ - used_) {
        error_ = out_ ? JsonError::output : JsonError::size_limit;
        return;
    }
    used_ += bytes.size();
    if (!out_) {
        return;
    }
    while (ok() && !bytes.empty()) {
        const auto count = std::min(bytes.size(), chunk_.size() - filled_);
        bytes.copy(chunk_.data() + filled_, count);
        filled_ += count;
        bytes.remove_prefix(count);
        if (filled_ == chunk_.size()) {
            drain();
        }
    }
}

bool JsonWriter::before_value() noexcept {
    if (!ok()) {
        return false;
    }
    if (depth_ == 0) {
        return true;
    }
    auto &frame = frames_[depth_ - 1];
    if (frame.object) {
        if (!frame.expects_value) {
            reject();
        }
        frame.expects_value = false;
    } else if (frame.populated) {
        append(",");
    }
    frame.populated = true;
    return ok();
}

void JsonWriter::begin(bool object) noexcept {
    if (depth_ == frames_.size()) {
        return reject();
    }
    if (!before_value()) {
        return;
    }
    frames_[depth_++] = {object, false, false, key_count_};
    append(object ? "{" : "[");
}

void JsonWriter::end(bool object) noexcept {
    if (!ok()) {
        return;
    }
    if (!depth_) {
        return reject();
    }
    const auto &frame = frames_[depth_ - 1];
    if (frame.object != object || frame.expects_value) {
        return reject();
    }
    key_count_ = frame.first_key;
    --depth_;
    append(object ? "}" : "]");
}

void JsonWriter::begin_object() noexcept { begin(true); }
void JsonWriter::begin_array() noexcept { begin(false); }
void JsonWriter::end_object() noexcept {
    if (depth_ <= 2) {
        return reject();
    }
    end(true);
}
void JsonWriter::end_array() noexcept { end(false); }

void JsonWriter::key(JsonKey name) noexcept {
    if (!ok()) {
        return;
    }
    auto &frame = frames_[depth_ - 1];
    if (!frame.object || frame.expects_value || key_count_ == keys_.size()) {
        return reject();
    }
    for (auto i = frame.first_key; i < key_count_; ++i) {
        if (keys_[i] == name.name()) {
            return reject();
        }
    }
    keys_[key_count_++] = name.name();
    if (frame.populated) {
        append(",");
    }
    quoted(name.name());
    append(":");
    frame.expects_value = true;
}

void JsonWriter::escape(std::uint32_t unit) noexcept {
    constexpr std::string_view digits = "0123456789ABCDEF";
    const std::array bytes{'\\',
                           'u',
                           digits[(unit >> 12) & 15],
                           digits[(unit >> 8) & 15],
                           digits[(unit >> 4) & 15],
                           digits[unit & 15]};
    append({bytes.data(), bytes.size()});
}

void JsonWriter::quoted(std::string_view text) noexcept {
    append("\"");
    std::size_t start = 0;
    for (std::size_t i = 0; ok() && i < text.size();) {
        const auto byte = static_cast<unsigned char>(text[i]);
        if (byte >= 0x20 && byte <= 0x7e && byte != '"' && byte != '\\') {
            ++i;
            continue;
        }
        append(text.substr(start, i - start));
        const auto decoded = detail::decode_utf8(text, i);
        if (!decoded) {
            return reject();
        }
        const auto scalar = decoded->code_point;
        if (byte == '"' || byte == '\\') {
            append(byte == '"' ? "\\\"" : "\\\\");
        } else if (scalar <= 0xffff) {
            escape(scalar);
        } else {
            const auto pair = scalar - 0x10000;
            escape(0xd800 + (pair >> 10));
            escape(0xdc00 + (pair & 0x3ff));
        }
        i += decoded->byte_count;
        start = i;
    }
    append(text.substr(start));
    append("\"");
}

void JsonWriter::string(std::string_view value) noexcept {
    if (before_value()) {
        quoted(value);
    }
}

void JsonWriter::path(std::string_view bytes) noexcept {
    if (!ok()) {
        return;
    }
    if (bytes.empty() || bytes.contains('\0')) {
        return reject();
    }
    const bool unicode = valid_utf8(bytes);
    begin_object();
    key("encoding");
    string(unicode ? "utf8" : "hex");
    key("value");
    if (unicode) {
        string(bytes);
    } else if (before_value()) {
        constexpr std::string_view digits = "0123456789abcdef";
        append("\"");
        for (const unsigned char byte : bytes) {
            if (!ok()) {
                break;
            }
            const std::array pair{digits[byte >> 4], digits[byte & 15]};
            append({pair.data(), pair.size()});
        }
        append("\"");
    }
    end(true);
}

void JsonWriter::boolean(bool value) noexcept {
    if (before_value()) {
        append(value ? "true" : "false");
    }
}
void JsonWriter::null() noexcept {
    if (before_value()) {
        append("null");
    }
}

template <class T> void JsonWriter::format_integer(T value, bool quote) noexcept {
    if (!before_value()) {
        return;
    }
    std::array<char, 32> buffer;
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (result.ec != std::errc{}) {
        return reject();
    }
    if (quote) {
        append("\"");
    }
    append({buffer.data(), result.ptr});
    if (quote) {
        append("\"");
    }
}
template void JsonWriter::format_integer(std::int64_t, bool) noexcept;
template void JsonWriter::format_integer(std::uint64_t, bool) noexcept;

void JsonWriter::number(double value) noexcept {
    if (!before_value()) {
        return;
    }
    if (!std::isfinite(value)) {
        return reject();
    }
    std::array<char, 32> buffer;
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(),
                                      value == 0.0 ? 0.0 : value, std::chars_format::general);
    if (result.ec != std::errc{}) {
        return reject();
    }
    append({buffer.data(), result.ptr});
}
} // namespace memoptima::cli
