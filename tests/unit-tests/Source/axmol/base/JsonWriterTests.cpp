/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>
#include <stdint.h>
#include <string>
#include <string_view>
#include "axmol/base/JsonWriter.h"
#include "axmol/base/json.h"
#include "axmol/ui/WebView/WebViewCommon.h"

using namespace ax;
using namespace std::string_view_literals;

namespace
{
template <bool Pretty>
void verifyJsonWriterRoundTrip()
{
    JsonWriter<Pretty> writer(JsonWriterOptions{.indentChar = ' ', .indentCharCount = 2, .initialBufferSize = 256});

    int dim[2] = {1280, 720};

    writer.writeStartObject();
    writer.writeBool("b_true", true);
    writer.writeBool("b_false", false);
    writer.writeNumber("i32", -42);
    writer.writeNumber("i64_neg", int64_t{-9007199254740993LL});
    writer.writeNumber("u64_max", uint64_t{18446744073709551615ULL});
    writer.writeNumber("u64_precise", uint64_t{9007199254740993ULL});
    writer.writeNumber("f32", 1.5f);
    writer.writeNumber("f64", 3.25);
    writer.writeNull("nothing");
    writer.writeNumberArray("dim", dim);

    writer.writeStartArray("bools");
    writer.writeBoolValue(true);
    writer.writeBoolValue(false);
    writer.writeNullValue();
    writer.writeEndArray();

    writer.writeStartObject("empty_obj");
    writer.writeEndObject();

    writer.writeStartArray("empty_arr");
    writer.writeEndArray();

    writer.writeStartObject("nested");
    writer.writeString("win_path", R"(C:\dev\test\file.lua)");
    writer.writeString("escapes", "q:\" bs:\\ b:\b f:\f n:\n r:\r t:\t ctrl:\x01");
    writer.writeString("utf8", "中文路径\\测试\"换行\n");
    writer.writeString("key\"with\\esc\n\x01", "val");
    writer.writeEndObject();

    writer.writeEndObject();

    const auto jsonText = static_cast<std::string_view>(writer);

    // Ensure escaping produces literal \u0001 rather than raw control byte
    CHECK(jsonText.find("\\u0001") != std::string_view::npos);
    CHECK(jsonText.find('\x01') == std::string_view::npos);

    simdjson::dom::parser parser;
    simdjson::padded_string padded(jsonText.data(), jsonText.size());
    simdjson::dom::element doc;
    REQUIRE(parser.parse(padded).get(doc) == simdjson::SUCCESS);

    bool bVal = false;
    REQUIRE(doc["b_true"].is_bool());
    REQUIRE(doc["b_true"].get_bool().get(bVal) == simdjson::SUCCESS);
    CHECK(bVal == true);

    REQUIRE(doc["b_false"].is_bool());
    REQUIRE(doc["b_false"].get_bool().get(bVal) == simdjson::SUCCESS);
    CHECK(bVal == false);

    int64_t iVal = 0;
    REQUIRE(doc["i32"].get_int64().get(iVal) == simdjson::SUCCESS);
    CHECK(iVal == -42);

    REQUIRE(doc["i64_neg"].get_int64().get(iVal) == simdjson::SUCCESS);
    CHECK(iVal == -9007199254740993LL);

    uint64_t uVal = 0;
    REQUIRE(doc["u64_max"].get_uint64().get(uVal) == simdjson::SUCCESS);
    CHECK(uVal == 18446744073709551615ULL);

    REQUIRE(doc["u64_precise"].get_uint64().get(uVal) == simdjson::SUCCESS);
    CHECK(uVal == 9007199254740993ULL);

    double dVal = 0.0;
    REQUIRE(doc["f32"].get_double().get(dVal) == simdjson::SUCCESS);
    CHECK(dVal == doctest::Approx(1.5));

    REQUIRE(doc["f64"].get_double().get(dVal) == simdjson::SUCCESS);
    CHECK(dVal == doctest::Approx(3.25));

    CHECK(doc["nothing"].is_null());

    simdjson::dom::array dimArr;
    REQUIRE(doc["dim"].get_array().get(dimArr) == simdjson::SUCCESS);
    REQUIRE(dimArr.size() == 2);
    CHECK(dimArr.at(0).get_int64().value_unsafe() == 1280);
    CHECK(dimArr.at(1).get_int64().value_unsafe() == 720);

    simdjson::dom::array boolArr;
    REQUIRE(doc["bools"].get_array().get(boolArr) == simdjson::SUCCESS);
    REQUIRE(boolArr.size() == 3);
    CHECK(boolArr.at(0).is_bool());
    CHECK(boolArr.at(0).get_bool().value_unsafe() == true);
    CHECK(boolArr.at(1).is_bool());
    CHECK(boolArr.at(1).get_bool().value_unsafe() == false);
    CHECK(boolArr.at(2).is_null());

    simdjson::dom::object emptyObj;
    REQUIRE(doc["empty_obj"].get_object().get(emptyObj) == simdjson::SUCCESS);
    CHECK(emptyObj.size() == 0);

    simdjson::dom::array emptyArr;
    REQUIRE(doc["empty_arr"].get_array().get(emptyArr) == simdjson::SUCCESS);
    CHECK(emptyArr.size() == 0);

    simdjson::dom::element nested;
    REQUIRE(doc["nested"].get(nested) == simdjson::SUCCESS);
    std::string_view sv;
    REQUIRE(nested["win_path"].get_string().get(sv) == simdjson::SUCCESS);
    CHECK(sv == R"(C:\dev\test\file.lua)");

    REQUIRE(nested["escapes"].get_string().get(sv) == simdjson::SUCCESS);
    CHECK(sv == "q:\" bs:\\ b:\b f:\f n:\n r:\r t:\t ctrl:\x01"sv);

    REQUIRE(nested["utf8"].get_string().get(sv) == simdjson::SUCCESS);
    CHECK(sv == "中文路径\\测试\"换行\n"sv);

    REQUIRE(nested["key\"with\\esc\n\x01"].get_string().get(sv) == simdjson::SUCCESS);
    CHECK(sv == "val"sv);
}
}  // namespace

TEST_SUITE("base/JsonWriter")
{
    TEST_CASE("roundtrip_pretty_and_compact")
    {
        verifyJsonWriterRoundTrip<true>();
        verifyJsonWriterRoundTrip<false>();
    }

    TEST_CASE("webview_jsonParse")
    {
        using webview_common::jsonParse;

        CHECK(jsonParse(R"({"foo":"bar"})", "foo", -1) == "bar");
        CHECK(jsonParse(R"({"foo":""})", "foo", -1) == "");
        CHECK(jsonParse(R"(["foo", "bar", "baz"])", "", 0) == "foo");
        CHECK(jsonParse(R"(["foo", "bar", "baz"])", "", 2) == "baz");
        CHECK(jsonParse(R"({"foo": {"bar": 1}})", "foo", -1) == R"({"bar":1})");

        CHECK(jsonParse(R"({"msg":"a\"b\\c\nd"})", "msg", -1) == "a\"b\\c\nd");
        CHECK(jsonParse(R"({"id":42,"method":"invoke","params":[1,"hi"]})", "id", 0) == "42");
        CHECK(jsonParse(R"({"id":42,"method":"invoke","params":[1,"hi"]})", "method", 0) == "invoke");
        CHECK(jsonParse(R"({"id":42,"method":"invoke","params":[1,"hi"]})", "params", 0) == R"([1,"hi"])");

        CHECK(jsonParse("{invalid", "foo", -1) == "");
        CHECK(jsonParse(R"({"foo":"bar"})", "missing", -1) == "");
        CHECK(jsonParse(R"(["foo"])", "", 5) == "");
    }
}
