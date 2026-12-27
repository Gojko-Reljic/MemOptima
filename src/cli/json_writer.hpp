#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iosfwd>
#include <optional>
#include <string_view>
#include <type_traits>

namespace memoptima::cli {

enum class ReportKind {
    evidence_forecast,
    evidence_inspection,
    trends,
    trend_signals,
    forecast_evaluation,
    container_assessment
};
enum class JsonError { encoding, size_limit, output };

// Closed schemas supply literal names. Keep views only while their object is open.
class JsonKey {
  public:
    template <std::size_t N> consteval JsonKey(const char (&name)[N]) : name_(name, N - 1) {}
    [[nodiscard]] std::string_view name() const noexcept { return name_; }

  private:
    std::string_view name_;
};

class JsonWriter final {
  public:
    using Result = std::expected<std::uint64_t, JsonError>;
    JsonWriter(const JsonWriter &) = delete;
    JsonWriter &operator=(const JsonWriter &) = delete;

    // Render only the members of data, in schema order. Both traversals must read
    // the same immutable result. Stop long loops on !ok() and reject invalid states.
    template <class Render>
        requires std::is_nothrow_invocable_r_v<void, const Render &, JsonWriter &>
    [[nodiscard]] static Result write(std::ostream &out, ReportKind kind, std::uint64_t limit,
                                      const Render &render) noexcept {
        JsonWriter writer(limit);
        for (int pass = 0; pass < 2; ++pass) {
            writer.start(kind);
            if (writer.ok()) {
                render(writer);
            }
            writer.finish();
            if (writer.error_) {
                return std::unexpected(*writer.error_);
            }
            if (pass == 0) {
                writer.limit_ = writer.used_;
                writer.used_ = 0;
                writer.out_ = &out;
            }
        }
        return writer.used_;
    }

    [[nodiscard]] bool ok() const noexcept { return !error_; }
    void reject() noexcept;
    void key(JsonKey name) noexcept;
    void begin_object() noexcept;
    void end_object() noexcept;
    void begin_array() noexcept;
    void end_array() noexcept;
    void string(std::string_view value) noexcept;
    void path(std::string_view bytes) noexcept;
    void boolean(bool value) noexcept;
    void null() noexcept;
    void number(double value) noexcept;

    template <std::integral T>
        requires(!std::same_as<T, bool>)
    void integer(T value) noexcept {
        constexpr std::int64_t maximum = 9007199254740991LL;
        if constexpr (std::is_signed_v<T>) {
            if (value < -maximum || value > maximum) {
                return reject();
            }
        } else if (value > static_cast<std::uint64_t>(maximum)) {
            return reject();
        }
        decimal(value, false);
    }

    template <std::integral T>
        requires(!std::same_as<T, bool>)
    void decimal_string(T value) noexcept {
        decimal(value, true);
    }

  private:
    struct Frame {
        bool object;
        bool populated;
        bool expects_value;
        std::size_t first_key;
    };
    explicit JsonWriter(std::uint64_t limit) noexcept : limit_(limit) {}
    void start(ReportKind kind) noexcept;
    void finish() noexcept;
    void begin(bool object) noexcept;
    void end(bool object) noexcept;
    bool before_value() noexcept;
    void quoted(std::string_view text) noexcept;
    void escape(std::uint32_t unit) noexcept;
    template <class T> void decimal(T value, bool quote) noexcept {
        using Wide = std::conditional_t<std::is_signed_v<T>, std::int64_t, std::uint64_t>;
        format_integer(static_cast<Wide>(value), quote);
    }
    template <class T> void format_integer(T value, bool quote) noexcept;
    void append(std::string_view bytes) noexcept;
    void drain() noexcept;

    std::optional<JsonError> error_;
    std::uint64_t limit_;
    std::uint64_t used_{};
    std::ostream *out_{};
    std::array<char, 65536> chunk_;
    std::size_t filled_{};
    // Bounds apply to open containers and their active keys, independent of row count.
    std::array<Frame, 32> frames_;
    std::size_t depth_{};
    std::array<std::string_view, 256> keys_;
    std::size_t key_count_{};
};

} // namespace memoptima::cli
