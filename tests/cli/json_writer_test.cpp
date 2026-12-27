#include "cli/json_writer.hpp"

#include <memoptima/application_info.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <utility>

namespace memoptima::cli {
namespace {
constexpr auto kLimit = std::numeric_limits<std::uint64_t>::max();
constexpr auto kKind = ReportKind::evidence_forecast;

std::string report(std::string_view members) {
    return R"({"report_kind":"evidence_forecast","report_version":1,"application_version":")" +
           std::string(version()) + R"(","data":{)" + std::string(members) + "}}\n";
}

template <class Render> void expect_invalid(const Render &render) {
    std::ostringstream out;
    EXPECT_EQ(JsonWriter::write(out, kKind, kLimit, render), std::unexpected(JsonError::encoding));
    EXPECT_TRUE(out.str().empty());
}

TEST(JsonWriter, UsesOnlyRegisteredReportKinds) {
    constexpr std::pair<ReportKind, std::string_view> kinds[]{
        {ReportKind::evidence_forecast, "evidence_forecast"},
        {ReportKind::evidence_inspection, "evidence_inspection"},
        {ReportKind::trends, "trends"},
        {ReportKind::trend_signals, "trend_signals"},
        {ReportKind::forecast_evaluation, "forecast_evaluation"},
        {ReportKind::container_assessment, "container_assessment"}};
    const auto empty = [](JsonWriter &) noexcept {};
    for (const auto &[kind, name] : kinds) {
        std::ostringstream out;
        ASSERT_TRUE(JsonWriter::write(out, kind, kLimit, empty));
        EXPECT_EQ(nlohmann::json::parse(out.str()).at("report_kind").get<std::string>(), name);
    }
    std::ostringstream out;
    EXPECT_EQ(JsonWriter::write(out, static_cast<ReportKind>(99), kLimit, empty),
              std::unexpected(JsonError::encoding));
    EXPECT_TRUE(out.str().empty());
}

TEST(JsonWriterIntegration, PreservesBytesAcrossChunkBoundaries) {
    const std::string text(140000, 'a');
    std::ostringstream out;
    const auto render = [&text](JsonWriter &w) noexcept {
        w.key("text");
        w.string(text);
    };
    const auto expected = report(R"("text":")" + text + R"(")");
    EXPECT_EQ(JsonWriter::write(out, kKind, expected.size() - 1, render),
              std::unexpected(JsonError::size_limit));
    EXPECT_TRUE(out.str().empty());
    EXPECT_EQ(JsonWriter::write(out, kKind, expected.size(), render), expected.size());
    EXPECT_EQ(out.str(), expected);
}

TEST(JsonWriter, OrderedCompactEnvelopeAndNestedValues) {
    std::ostringstream out;
    const auto result = JsonWriter::write(out, kKind, kLimit, [](JsonWriter &w) noexcept {
        w.key("rows");
        w.begin_array();
        for (bool value : {true, false}) {
            w.begin_object();
            w.key("flag");
            w.boolean(value);
            w.key("missing");
            w.null();
            w.end_object();
        }
        w.end_array();
        w.key("empty");
        w.begin_array();
        w.end_array();
    });
    const auto expected =
        report(R"("rows":[{"flag":true,"missing":null},{"flag":false,"missing":null}],"empty":[])");
    EXPECT_EQ(out.str(), expected);
    EXPECT_EQ(result, expected.size());
}

struct Comma final : std::numpunct<char> {
    char do_decimal_point() const override { return ','; }
};

TEST(JsonWriter, DomainSpecificNumbersIgnoreStreamFormatting) {
    std::ostringstream out;
    out.imbue(std::locale(std::locale::classic(), new Comma));
    out << std::hex << std::showpos;
    ASSERT_TRUE(JsonWriter::write(out, kKind, kLimit, [](JsonWriter &w) noexcept {
        w.key("values");
        w.begin_array();
        w.integer(-9007199254740991LL);
        w.integer(9007199254740991ULL);
        w.decimal_string(0);
        w.decimal_string(std::numeric_limits<std::int64_t>::min());
        w.decimal_string(kLimit);
        w.number(-0.0);
        w.number(1.25);
        w.number(1e100);
        w.number(std::numeric_limits<double>::denorm_min());
        w.end_array();
    }));
    EXPECT_EQ(
        out.str(),
        report(
            R"("values":[-9007199254740991,9007199254740991,"0","-9223372036854775808","18446744073709551615",0,1.25,1e+100,5e-324])"));
}

TEST(JsonWriter, RejectsUnsafeNumbers) {
    for (double value :
         {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
          -std::numeric_limits<double>::infinity()}) {
        expect_invalid([value](JsonWriter &w) noexcept {
            w.key("value");
            w.number(value);
        });
    }
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("value");
        w.integer(-9007199254740992LL);
    });
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("value");
        w.integer(9007199254740992ULL);
    });
}

TEST(JsonWriter, PreservesUnicodeAndArbitraryPathBytes) {
    using namespace std::string_view_literals;
    const auto text = " /\n\\n\"\\\0\x7f\u00e9\U0001f600\U0010ffff"sv;
    std::ostringstream out;
    ASSERT_TRUE(JsonWriter::write(out, kKind, kLimit, [text](JsonWriter &w) noexcept {
        w.key("text");
        w.string(text);
        w.key("path");
        w.path("/a\nb");
        w.key("raw");
        w.path("/a\xff/z");
    }));
    EXPECT_EQ(
        out.str(),
        report(
            R"("text":" /\u000A\\n\"\\\u0000\u007F\u00E9\uD83D\uDE00\uDBFF\uDFFF","path":{"encoding":"utf8","value":"/a\u000Ab"},"raw":{"encoding":"hex","value":"2f61ff2f7a"})"));
    const auto data = nlohmann::json::parse(out.str()).at("data");
    EXPECT_EQ(data.at("text").get<std::string>(), text);
    const auto hex = data.at("raw").at("value").get<std::string>();
    std::string decoded;
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        decoded.push_back(static_cast<char>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    }
    EXPECT_EQ(decoded, "/a\xff/z");
}

TEST(JsonWriter, RejectsInvalidUnicodeAndInvalidPaths) {
    for (const auto *value :
         {"\x80", "\xc0\x80", "\xe0\x80\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xf0\x90"}) {
        expect_invalid([value](JsonWriter &w) noexcept {
            w.key("s");
            w.string(value);
        });
    }
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("p");
        w.path("");
    });
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("p");
        w.path({"/a\0b", 4});
    });
}

TEST(JsonWriter, RejectsMalformedTraversalAndDuplicateKeys) {
    expect_invalid([](JsonWriter &w) noexcept { w.null(); });
    expect_invalid([](JsonWriter &w) noexcept { w.key("x"); });
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("x");
        w.null();
        w.key("x");
        w.null();
    });
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("x");
        w.begin_array();
        w.end_object();
    });
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("x");
        w.begin_object();
    });
    expect_invalid([](JsonWriter &w) noexcept { w.end_object(); });
    expect_invalid([](JsonWriter &w) noexcept {
        w.key("x");
        for (int i = 0; i < 40; ++i) {
            w.begin_array();
        }
    });
}

TEST(JsonWriter, ExactLimitIncludesEscapingAndFinalLineFeed) {
    const auto render = [](JsonWriter &w) noexcept {
        w.key("x");
        w.string("\n");
    };
    const auto expected = report(R"("x":"\u000A")");
    std::ostringstream out;
    EXPECT_EQ(JsonWriter::write(out, kKind, expected.size() - 1, render),
              std::unexpected(JsonError::size_limit));
    EXPECT_TRUE(out.str().empty());
    EXPECT_EQ(JsonWriter::write(out, kKind, expected.size(), render), expected.size());
    EXPECT_EQ(out.str(), expected);
}

class CountingBuffer final : public std::streambuf {
  public:
    std::streamsize bytes{};
    std::streamsize largest{};
    int writes{};
    int fail_at{};
    int flushes{};
    bool fail_flush{};

  private:
    std::streamsize xsputn(const char *, std::streamsize size) override {
        largest = std::max(largest, size);
        if (++writes == fail_at) {
            return size - 1;
        }
        bytes += size;
        return size;
    }
    int sync() override {
        ++flushes;
        return fail_flush ? -1 : 0;
    }
};

void many_rows(JsonWriter &w) noexcept {
    w.key("rows");
    w.begin_array();
    for (int i = 0; i < 16384 && w.ok(); ++i) {
        w.begin_object();
        w.key("index");
        w.integer(i);
        w.end_object();
    }
    w.end_array();
}

TEST(JsonWriterIntegration, StreamsInBoundedChunksAndFlushesOnce) {
    CountingBuffer buf;
    std::ostream out(&buf);
    const auto result = JsonWriter::write(out, kKind, kLimit, many_rows);
    ASSERT_TRUE(result);
    EXPECT_EQ(*result, static_cast<std::uint64_t>(buf.bytes));
    EXPECT_EQ(buf.largest, 65536);
    EXPECT_GT(buf.writes, 3);
    EXPECT_EQ(buf.flushes, 1);
}

TEST(JsonWriterIntegration, UnitbufFlushFailureWithExceptionsReturnsOutputError) {
    EXPECT_EXIT(
        {
            CountingBuffer buf;
            buf.fail_flush = true;
            std::ostream out(&buf);
            out << std::unitbuf;
            out.exceptions(std::ios::badbit);
            const auto flags = out.flags();
            const auto result = JsonWriter::write(out, kKind, kLimit, many_rows);
            const bool handled = result == std::unexpected(JsonError::output) && buf.writes > 1 &&
                                 buf.flushes == 1 && out.bad() && out.flags() == flags &&
                                 out.exceptions() == std::ios::badbit;
            std::_Exit(handled ? EXIT_SUCCESS : EXIT_FAILURE);
        },
        ::testing::ExitedWithCode(EXIT_SUCCESS), "");
}

TEST(JsonWriterIntegration, LatePreflightRejectionWritesNothing) {
    CountingBuffer buf;
    std::ostream out(&buf);
    EXPECT_EQ(JsonWriter::write(out, kKind, kLimit,
                                [](JsonWriter &w) noexcept {
                                    many_rows(w);
                                    w.reject();
                                }),
              std::unexpected(JsonError::encoding));
    EXPECT_EQ(buf.writes, 0);
    EXPECT_EQ(buf.flushes, 0);
}

TEST(JsonWriterIntegration, ChecksShortWritesAndFinalFlushWithOrWithoutExceptions) {
    for (bool exceptions : {true, false}) {
        for (int fail : {0, 1, 2}) {
            CountingBuffer buf;
            buf.fail_at = fail;
            buf.fail_flush = fail == 0;
            std::ostream out(&buf);
            if (exceptions) {
                out.exceptions(std::ios::badbit | std::ios::failbit);
            }
            EXPECT_EQ(JsonWriter::write(out, kKind, kLimit, many_rows),
                      std::unexpected(JsonError::output));
            EXPECT_EQ(buf.flushes, fail == 0 ? 1 : 0);
            if (fail != 0) {
                EXPECT_EQ(buf.writes, fail);
            }
        }
    }
}

TEST(JsonWriterIntegration, RejectsChangedEmissionLength) {
    for (bool shorter : {false, true}) {
        int calls = 0;
        std::ostringstream out;
        EXPECT_EQ(JsonWriter::write(out, kKind, kLimit,
                                    [&](JsonWriter &w) noexcept {
                                        w.key("x");
                                        w.string((++calls == 1) == shorter ? "long" : "a");
                                    }),
                  std::unexpected(JsonError::output));
        EXPECT_EQ(calls, 2);
        EXPECT_TRUE(out.str().empty());
    }
}
} // namespace
} // namespace memoptima::cli
