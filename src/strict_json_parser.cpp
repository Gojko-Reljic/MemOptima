#include "strict_json_parser.hpp"

static_assert(JSON_USE_IMPLICIT_CONVERSIONS == 0,
              "MemOptima requires nlohmann/json implicit conversions to be disabled.");

#include <algorithm>
#include <cctype>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace memoptima::detail {
namespace {

using Json = nlohmann::ordered_json;

enum class ContainerKind {
    object,
    array,
};

struct ContainerFrame {
    ContainerKind kind;
    enum class PathKind {
        root,
        member,
        array_index,
    };
    PathKind path_kind{PathKind::root};
    std::string parent_member;
    std::size_t parent_array_index{};
    std::unordered_set<std::string> keys;
    std::optional<std::string> pending_key;
    std::size_t next_array_index{};
    std::size_t member_count{};
    std::optional<std::size_t> maximum_array_items;
};

[[nodiscard]] bool is_simple_path_key(const std::string_view key) {
    if (key.empty()) {
        return false;
    }

    const auto is_identifier_start = [](const unsigned char character) {
        return std::isalpha(character) != 0 || character == '_';
    };
    const auto is_identifier_continue = [&is_identifier_start](const unsigned char character) {
        return is_identifier_start(character) || std::isdigit(character) != 0;
    };

    if (!is_identifier_start(static_cast<unsigned char>(key.front()))) {
        return false;
    }

    return std::ranges::all_of(key.substr(1), [is_identifier_continue](const char character) {
        return is_identifier_continue(static_cast<unsigned char>(character));
    });
}

[[nodiscard]] std::string escape_path_key(const std::string_view key) {
    std::string escaped;
    escaped.reserve(key.size());

    constexpr char hexadecimal_digits[] = "0123456789ABCDEF";
    for (const unsigned char character : key) {
        if (character == '\\' || character == '"') {
            escaped.push_back('\\');
            escaped.push_back(static_cast<char>(character));
        } else if (character < 0x20U || character == 0x7FU) {
            escaped += "\\u00";
            escaped.push_back(hexadecimal_digits[character >> 4U]);
            escaped.push_back(hexadecimal_digits[character & 0x0FU]);
        } else {
            escaped.push_back(static_cast<char>(character));
        }
    }

    return escaped;
}

[[nodiscard]] std::string append_property_path(const std::string_view object_path,
                                               const std::string_view key) {
    if (is_simple_path_key(key)) {
        return std::string{object_path} + "." + std::string{key};
    }

    return std::string{object_path} + "[\"" + escape_path_key(key) + "\"]";
}

[[nodiscard]] std::string append_array_path(const std::string_view array_path,
                                            const std::size_t index) {
    return std::string{array_path} + "[" + std::to_string(index) + "]";
}

void consume_value(std::vector<ContainerFrame> &frames, ContainerFrame &child) {
    if (frames.empty()) {
        return;
    }

    ContainerFrame &parent = frames.back();
    if (parent.kind == ContainerKind::array) {
        child.path_kind = ContainerFrame::PathKind::array_index;
        child.parent_array_index = parent.next_array_index++;
        return;
    }

    if (!parent.pending_key.has_value()) {
        return;
    }

    child.path_kind = ContainerFrame::PathKind::member;
    child.parent_member = std::move(*parent.pending_key);
    parent.pending_key.reset();
}

[[nodiscard]] std::string object_path(const std::vector<ContainerFrame> &frames) {
    std::string path{"$"};
    for (const auto &frame : frames) {
        switch (frame.path_kind) {
        case ContainerFrame::PathKind::root:
            break;
        case ContainerFrame::PathKind::member:
            path = append_property_path(path, frame.parent_member);
            break;
        case ContainerFrame::PathKind::array_index:
            path = append_array_path(path, frame.parent_array_index);
            break;
        }
    }
    return path;
}

[[nodiscard]] std::optional<std::size_t>
maximum_array_items_for_member(std::string_view member, const StrictJsonResourceLimits &limits) {
    if (member == "containers")
        return limits.maximum_containers;
    if (member == "discovery_warnings")
        return limits.maximum_discovery_warnings;
    if (member == "not_exposed_metrics")
        return limits.maximum_not_exposed_metrics;
    if (member == "unavailable_sources")
        return limits.maximum_unavailable_sources;
    if (member == "unavailable_metrics")
        return limits.maximum_unavailable_metrics;
    if (member == "unavailable_evidence")
        return limits.maximum_unavailable_evidence;
    if (member == "findings")
        return limits.maximum_findings;
    if (member == "evidence")
        return limits.maximum_finding_evidence;
    return std::nullopt;
}

class StrictJsonSax final : public nlohmann::json_sax<Json> {
  public:
    explicit StrictJsonSax(const StrictJsonResourceLimits &limits) : limits_{limits} {}

    [[nodiscard]] const std::optional<StrictJsonError> &error() const noexcept { return error_; }
    [[nodiscard]] const std::optional<StrictJsonDuplicateKey> &duplicate() const noexcept {
        return duplicate_;
    }

    bool null() override { return scalar(); }
    bool boolean([[maybe_unused]] bool value) override { return scalar(); }
    bool number_integer([[maybe_unused]] number_integer_t value) override { return scalar(); }
    bool number_unsigned([[maybe_unused]] number_unsigned_t value) override { return scalar(); }
    bool number_float([[maybe_unused]] number_float_t value,
                      [[maybe_unused]] const string_t &text) override {
        return scalar();
    }
    bool binary([[maybe_unused]] binary_t &value) override { return scalar(); }
    bool string(string_t &value) override {
        if (limits_.maximum_decoded_string_bytes.has_value() &&
            value.size() > *limits_.maximum_decoded_string_bytes)
            return fail("A decoded JSON string exceeds the configured limit.");
        return scalar();
    }

    bool start_object([[maybe_unused]] std::size_t elements) override {
        if (!node())
            return false;
        ContainerFrame object{};
        object.kind = ContainerKind::object;
        if (!consume(object))
            return false;
        if (frames_.size() == kStrictJsonMaximumNestingDepth)
            return fail_depth();
        frames_.push_back(std::move(object));
        return true;
    }
    bool key(string_t &value) override {
        if (!node())
            return false;
        if (limits_.maximum_key_bytes.has_value() && value.size() > *limits_.maximum_key_bytes)
            return fail("A decoded JSON member key exceeds the configured limit.");
        if (frames_.empty() || frames_.back().kind != ContainerKind::object)
            return true;
        ContainerFrame &object = frames_.back();
        if (limits_.maximum_object_members.has_value() &&
            object.member_count == *limits_.maximum_object_members)
            return fail("A JSON object exceeds the configured member limit.");
        ++object.member_count;
        std::string key{value};
        if (!object.keys.insert(key).second && !duplicate_.has_value())
            duplicate_ = StrictJsonDuplicateKey{.object_path = object_path(frames_), .key = key};
        object.pending_key = std::move(key);
        return true;
    }
    bool end_object() override { return end_container(); }
    bool start_array([[maybe_unused]] std::size_t elements) override {
        if (!node())
            return false;
        ContainerFrame array{};
        array.kind = ContainerKind::array;
        if (!consume(array))
            return false;
        array.maximum_array_items = maximum_array_items_for_member(array.parent_member, limits_);
        if (frames_.size() == kStrictJsonMaximumNestingDepth)
            return fail_depth();
        frames_.push_back(std::move(array));
        return true;
    }
    bool end_array() override { return end_container(); }
    bool parse_error([[maybe_unused]] std::size_t position,
                     [[maybe_unused]] const std::string &last_token,
                     [[maybe_unused]] const nlohmann::detail::exception &exception) override {
        if (!error_.has_value())
            error_ = StrictJsonInvalidJson{};
        return false;
    }

  private:
    bool node() {
        if (limits_.maximum_nodes.has_value() && node_count == *limits_.maximum_nodes)
            return fail("The JSON value exceeds the configured node limit.");
        ++node_count;
        return true;
    }
    bool consume(ContainerFrame &child) {
        if (!frames_.empty() && frames_.back().kind == ContainerKind::array) {
            const ContainerFrame &array = frames_.back();
            if (array.maximum_array_items.has_value() &&
                array.next_array_index == *array.maximum_array_items)
                return fail("A JSON array exceeds the configured item limit.");
        }
        consume_value(frames_, child);
        return true;
    }
    bool scalar() {
        if (!node())
            return false;
        ContainerFrame value{};
        value.kind = ContainerKind::array;
        return consume(value);
    }
    bool end_container() {
        if (!frames_.empty())
            frames_.pop_back();
        return true;
    }
    bool fail(std::string detail) {
        error_ = StrictJsonResourceLimitExceeded{.detail = std::move(detail)};
        return false;
    }
    bool fail_depth() {
        error_ = StrictJsonNestingTooDeep{};
        return false;
    }

    const StrictJsonResourceLimits &limits_;
    std::vector<ContainerFrame> frames_;
    std::optional<StrictJsonDuplicateKey> duplicate_;
    std::optional<StrictJsonError> error_;
    std::size_t node_count{};
};

} // namespace

std::string append_json_member(const std::string_view object_path, const std::string_view key) {
    return append_property_path(object_path, key);
}

std::expected<Json, StrictJsonError> parse_strict_json(const std::string_view text) {
    return parse_strict_json(text, {});
}

std::expected<Json, StrictJsonError> parse_strict_json(const std::string_view text,
                                                       const StrictJsonResourceLimits &limits) {
    StrictJsonSax sax{limits};
    if (!Json::sax_parse(text.begin(), text.end(), &sax)) {
        if (sax.error().has_value())
            return std::unexpected(*sax.error());
        return std::unexpected(StrictJsonError{StrictJsonInvalidJson{}});
    }
    if (sax.duplicate().has_value())
        return std::unexpected(StrictJsonError{*sax.duplicate()});

    Json parsed = Json::parse(text, nullptr, false);
    if (parsed.is_discarded())
        return std::unexpected(StrictJsonError{StrictJsonInvalidJson{}});
    return parsed;
}

} // namespace memoptima::detail
