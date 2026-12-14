/****************************************************************************
Copyright (c) 2013-2017 Chukong Technologies Inc.
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#include "axmol/platform/PlatformMacros.h"
#include "sceneext/DictionaryHelper.h"

namespace ax::ext
{

static DictionaryHelper* sharedHelper = nullptr;

static std::string_view stripUtf8Bom(std::string_view content)
{
    if (content.size() >= 3 && static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB && static_cast<unsigned char>(content[2]) == 0xBF)
    {
        content.remove_prefix(3);
    }
    return content;
}

JsonDocument::JsonDocument() : root(DictionaryHelper::nullElement()) {}

bool JsonDocument::parse(std::string_view content)
{
    content = stripUtf8Bom(content);
    if (content.empty())
    {
        root  = DictionaryHelper::nullElement();
        valid = false;
        return false;
    }

    simdjson::padded_string padded(content.data(), content.size());
    if (parser.parse(padded).get(root) != simdjson::SUCCESS)
    {
        root  = DictionaryHelper::nullElement();
        valid = false;
        return false;
    }
    valid = true;
    return true;
}

bool JsonDocument::parse(const simdjson::PaddedString& content)
{
    if (content.size() == 0)
    {
        root  = DictionaryHelper::nullElement();
        valid = false;
        return false;
    }

    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(content.data());
    if (content.size() >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
    {
        return parse(std::string_view{content.data() + 3, content.size() - 3});
    }

    if (parser.parse(content).get(root) != simdjson::SUCCESS)
    {
        root  = DictionaryHelper::nullElement();
        valid = false;
        return false;
    }
    valid = true;
    return true;
}

DictionaryHelper::DictionaryHelper() {}

DictionaryHelper::~DictionaryHelper() {}

DictionaryHelper* DictionaryHelper::getInstance()
{
    if (!sharedHelper)
    {
        sharedHelper = new DictionaryHelper();
    }
    return sharedHelper;
}

void DictionaryHelper::destroyInstance()
{
    AX_SAFE_DELETE(sharedHelper);
}

simdjson::dom::element DictionaryHelper::nullElement()
{
    static simdjson::dom::parser s_nullParser;
    static simdjson::dom::element s_nullElem = []() {
        simdjson::dom::element elem;
        (void)s_nullParser.parse(simdjson::padded_string("null", 4)).get(elem);
        return elem;
    }();
    return s_nullElem;
}

static int elementToInt(const simdjson::dom::element& elem, int def)
{
    int64_t iv = 0;
    if (elem.get_int64().get(iv) == simdjson::SUCCESS)
        return static_cast<int>(iv);
    uint64_t uv = 0;
    if (elem.get_uint64().get(uv) == simdjson::SUCCESS)
        return static_cast<int>(uv);
    double dv = 0.0;
    if (elem.get_double().get(dv) == simdjson::SUCCESS)
        return static_cast<int>(dv);
    return def;
}

simdjson::dom::element DictionaryHelper::getSubDictionary_json(const simdjson::dom::element& root, const char* key)
{
    if (!key || !root.is_object())
        return nullElement();
    simdjson::dom::element elem;
    if (root[key].get(elem) == simdjson::SUCCESS)
        return elem;
    return nullElement();
}

simdjson::dom::element DictionaryHelper::getSubDictionary_json(const simdjson::dom::element& root,
                                                               const char* key,
                                                               int idx)
{
    if (!key || idx < 0 || !root.is_object())
        return nullElement();
    simdjson::dom::array arr;
    if (root[key].get_array().get(arr) == simdjson::SUCCESS && static_cast<size_t>(idx) < arr.size())
    {
        simdjson::dom::element elem;
        if (arr.at(static_cast<size_t>(idx)).get(elem) == simdjson::SUCCESS)
            return elem;
    }
    return nullElement();
}

simdjson::dom::element DictionaryHelper::getSubDictionary_json(const simdjson::dom::element& root, int idx)
{
    if (idx < 0 || !root.is_array())
        return nullElement();
    simdjson::dom::array arr;
    if (root.get_array().get(arr) == simdjson::SUCCESS && static_cast<size_t>(idx) < arr.size())
    {
        simdjson::dom::element elem;
        if (arr.at(static_cast<size_t>(idx)).get(elem) == simdjson::SUCCESS)
            return elem;
    }
    return nullElement();
}

int DictionaryHelper::getIntValue_json(const simdjson::dom::element& root, const char* key, int def)
{
    if (!key || !root.is_object())
        return def;
    simdjson::dom::element elem;
    if (root[key].get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    return elementToInt(elem, def);
}

float DictionaryHelper::getFloatValue_json(const simdjson::dom::element& root, const char* key, float def)
{
    if (!key || !root.is_object())
        return def;
    simdjson::dom::element elem;
    if (root[key].get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    double dv = 0.0;
    if (elem.get_double().get(dv) == simdjson::SUCCESS)
        return static_cast<float>(dv);
    return def;
}

bool DictionaryHelper::getBooleanValue_json(const simdjson::dom::element& root, const char* key, bool def)
{
    if (!key || !root.is_object())
        return def;
    simdjson::dom::element elem;
    if (root[key].get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    bool bv = false;
    if (elem.get_bool().get(bv) == simdjson::SUCCESS)
        return bv;
    return def;
}

const char* DictionaryHelper::getStringValue_json(const simdjson::dom::element& root, const char* key, const char* def)
{
    if (!key || !root.is_object())
        return def;
    simdjson::dom::element elem;
    if (root[key].get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    const char* sv = nullptr;
    if (elem.get_c_str().get(sv) == simdjson::SUCCESS)
        return sv;
    return def;
}

int DictionaryHelper::getArrayCount_json(const simdjson::dom::element& root, const char* key, int def)
{
    if (!key || !root.is_object())
        return def;
    simdjson::dom::array arr;
    if (root[key].get_array().get(arr) == simdjson::SUCCESS)
        return static_cast<int>(arr.size());
    return def;
}

int DictionaryHelper::getIntValueFromArray_json(const simdjson::dom::element& root,
                                                const char* arrayKey,
                                                int idx,
                                                int def)
{
    if (!arrayKey || idx < 0 || !root.is_object())
        return def;
    simdjson::dom::array arr;
    if (root[arrayKey].get_array().get(arr) != simdjson::SUCCESS || static_cast<size_t>(idx) >= arr.size())
        return def;
    simdjson::dom::element elem;
    if (arr.at(static_cast<size_t>(idx)).get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    return elementToInt(elem, def);
}

float DictionaryHelper::getFloatValueFromArray_json(const simdjson::dom::element& root,
                                                    const char* arrayKey,
                                                    int idx,
                                                    float def)
{
    if (!arrayKey || idx < 0 || !root.is_object())
        return def;
    simdjson::dom::array arr;
    if (root[arrayKey].get_array().get(arr) != simdjson::SUCCESS || static_cast<size_t>(idx) >= arr.size())
        return def;
    simdjson::dom::element elem;
    if (arr.at(static_cast<size_t>(idx)).get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    double dv = 0.0;
    if (elem.get_double().get(dv) == simdjson::SUCCESS)
        return static_cast<float>(dv);
    return def;
}

bool DictionaryHelper::getBoolValueFromArray_json(const simdjson::dom::element& root,
                                                  const char* arrayKey,
                                                  int idx,
                                                  bool def)
{
    if (!arrayKey || idx < 0 || !root.is_object())
        return def;
    simdjson::dom::array arr;
    if (root[arrayKey].get_array().get(arr) != simdjson::SUCCESS || static_cast<size_t>(idx) >= arr.size())
        return def;
    simdjson::dom::element elem;
    if (arr.at(static_cast<size_t>(idx)).get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    bool bv = false;
    if (elem.get_bool().get(bv) == simdjson::SUCCESS)
        return bv;
    return def;
}

const char* DictionaryHelper::getStringValueFromArray_json(const simdjson::dom::element& root,
                                                           const char* arrayKey,
                                                           int idx,
                                                           const char* def)
{
    if (!arrayKey || idx < 0 || !root.is_object())
        return def;
    simdjson::dom::array arr;
    if (root[arrayKey].get_array().get(arr) != simdjson::SUCCESS || static_cast<size_t>(idx) >= arr.size())
        return def;
    simdjson::dom::element elem;
    if (arr.at(static_cast<size_t>(idx)).get(elem) != simdjson::SUCCESS || elem.is_null())
        return def;
    const char* sv = nullptr;
    if (elem.get_c_str().get(sv) == simdjson::SUCCESS)
        return sv;
    return def;
}

simdjson::dom::element DictionaryHelper::getDictionaryFromArray_json(const simdjson::dom::element& root,
                                                                     const char* key,
                                                                     int idx)
{
    return getSubDictionary_json(root, key, idx);
}

bool DictionaryHelper::checkObjectExist_json(const simdjson::dom::element& root)
{
    return !root.is_null();
}

bool DictionaryHelper::checkObjectExist_json(const simdjson::dom::element& root, const char* key)
{
    if (!key || !root.is_object())
        return false;
    simdjson::dom::element elem;
    return root[key].get(elem) == simdjson::SUCCESS;
}

bool DictionaryHelper::checkObjectExist_json(const simdjson::dom::element& root, int index)
{
    if (index < 0 || !root.is_array())
        return false;
    simdjson::dom::array arr;
    if (root.get_array().get(arr) == simdjson::SUCCESS)
        return static_cast<size_t>(index) < arr.size();
    return false;
}

}  // namespace ax::ext
