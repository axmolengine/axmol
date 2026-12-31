/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#pragma once

#include "axmol/base/json.h"
#include "axmol/base/Utils.h"

namespace webview_common
{
using namespace ax;

inline std::string htmlFromUri(std::string_view s)
{
    if (s.substr(0, 15) == "data:text/html,")
    {
        return utils::urlDecode(s.substr(15));
    }
    return "";
}

// These are the results that must be returned by this method
// assert(jsonParse(R"({"foo":"bar"})", "foo", -1) == "bar");
// assert(jsonParse(R"({"foo":""})", "foo", -1) == "");
// assert(jsonParse(R"(["foo", "bar", "baz"])", "", 0) == "foo");
// assert(jsonParse(R"(["foo", "bar", "baz"])", "", 2) == "baz");
// assert(jsonParse(R"({"foo": {"bar": 1}})", "foo", -1) == R"({"bar":1})");
inline std::string jsonParse(std::string_view s, std::string_view key, const int index)
{
    simdjson::dom::parser parser;
    simdjson::padded_string padded(s.data(), s.size());
    simdjson::dom::element doc;
    if (parser.parse(padded).get(doc) != simdjson::SUCCESS)
        return "";

    auto elementToString = [](simdjson::dom::element elem) -> std::string {
        std::string_view sv;
        if (elem.get_string().get(sv) == simdjson::SUCCESS)
            return std::string(sv);
        return simdjson::minify(elem);
    };

    if (key.empty() && index > -1)
    {
        simdjson::dom::array arr;
        if (doc.get_array().get(arr) == simdjson::SUCCESS)
        {
            const auto idx = static_cast<size_t>(index);
            simdjson::dom::element elem;
            if (idx < arr.size() && arr.at(idx).get(elem) == simdjson::SUCCESS)
                return elementToString(elem);
        }
    }
    else if (!key.empty())
    {
        simdjson::dom::object obj;
        if (doc.get_object().get(obj) == simdjson::SUCCESS)
        {
            simdjson::dom::element elem;
            if (obj.at_key(key).get(elem) == simdjson::SUCCESS)
                return elementToString(elem);
        }
    }

    return "";
}

static std::string getDataURI(const ax::Data& data, std::string_view mime_type)
{
    auto encodedData = utils::base64Encode(std::span{data.getBytes(), data.getBytes() + data.getSize()});
    return std::string{"data:"}.append(mime_type).append(";base64,").append(utils::urlEncode(encodedData));
}

}  // namespace webview_common
