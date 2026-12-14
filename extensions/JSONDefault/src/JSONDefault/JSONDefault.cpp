/****************************************************************************
Copyright (c) 2010-2012 cocos2d-x.org
Copyright (c) 2013-2016 Chukong Technologies Inc.
Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#include "JSONDefault.h"
#include "axmol/base/json.h"
#include "axmol/base/JsonWriter.h"
#include "axmol/base/Utils.h"
#include "axmol/platform/Common.h"
#include "axmol/platform/FileUtils.h"

#include <type_traits>

#define JSON_DEFAULT_FILENAME "JSONDefault.json"

NS_AX_EXT_BEGIN

/**
 * implements of JSONDefault
 */

JSONDefault* JSONDefault::_jsonDefault = nullptr;

JSONDefault::~JSONDefault() {}

JSONDefault::JSONDefault()
{
    lazyInit();
}

JSONDefault* JSONDefault::getInstance()
{
    if (_jsonDefault)
        return _jsonDefault;

    return (_jsonDefault = new JSONDefault());
}

void JSONDefault::destroyInstance()
{
    AX_SAFE_DELETE(_jsonDefault);
}

void JSONDefault::setDelegate(JSONDefault* delegate)
{
    if (_jsonDefault)
        delete _jsonDefault;

    _jsonDefault = delegate;
}

void JSONDefault::lazyInit()
{
    if (_initialized)
        return;

    _values.clear();

    _filePath = FileUtils::getInstance()->getWritablePath() + JSON_DEFAULT_FILENAME;

    if (FileUtils::getInstance()->isFileExist(_filePath))
    {
        simdjson::PaddedString strJson;
        FileUtils::getInstance()->getContents(_filePath, &strJson);
        if (strJson.size() > 0)
        {
            simdjson::dom::parser parser;
            simdjson::dom::element doc;
            if (parser.parse(strJson).get(doc) != simdjson::SUCCESS)
            {
                AXLOGW("JSONDefault::init load json file: {} failed", _filePath);
                return;
            }

            simdjson::dom::object obj;
            if (doc.get_object().get(obj) != simdjson::SUCCESS)
            {
                AXLOGW("JSONDefault::init load json file: {} failed (root is not object)", _filePath);
                return;
            }

            for (auto [k, v] : obj)
            {
                switch (v.type())
                {
                case simdjson::dom::element_type::BOOL:
                    _values.emplace(k, v.get_bool().value_unsafe());
                    break;
                case simdjson::dom::element_type::INT64:
                    _values.emplace(k, v.get_int64().value_unsafe());
                    break;
                case simdjson::dom::element_type::UINT64:
                    _values.emplace(k, v.get_uint64().value_unsafe());
                    break;
                case simdjson::dom::element_type::DOUBLE:
                    _values.emplace(k, v.get_double().value_unsafe());
                    break;
                case simdjson::dom::element_type::STRING:
                    _values.emplace(k, std::string{v.get_string().value_unsafe()});
                    break;
                default:
                    break;
                }
            }
        }
    }

    _initialized = true;
}

template <typename T>
static T getNumericValue(const tlx::string_map<std::variant<bool, int64_t, uint64_t, float, double, std::string>>& values,
                         const char* key,
                         T defaultValue)
{
    if (!key)
        return defaultValue;
    auto it = values.find(std::string_view{key});
    if (it == values.end())
        return defaultValue;
    return std::visit(
        [defaultValue](const auto& v) -> T {
            using V = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<V, int64_t> || std::is_same_v<V, uint64_t> || std::is_same_v<V, float> ||
                          std::is_same_v<V, double>)
                return static_cast<T>(v);
            else
                return defaultValue;
        },
        it->second);
}

template <typename T>
static void setEntryValue(tlx::string_map<std::variant<bool, int64_t, uint64_t, float, double, std::string>>& values,
                          const char* key,
                          T&& val)
{
    if (auto it = values.find(std::string_view{key}); it != values.end())
        it.value() = std::forward<T>(val);
    else
        values.emplace(key, std::forward<T>(val));
}

// Getters
bool JSONDefault::getBoolForKey(const char* key)
{
    return getBoolForKey(key, false);
}

bool JSONDefault::getBoolForKey(const char* key, bool defaultValue)
{
    if (!key)
        return defaultValue;
    if (auto it = _values.find(std::string_view{key}); it != _values.end())
    {
        if (auto* p = std::get_if<bool>(&it->second))
            return *p;
    }
    return defaultValue;
}

int JSONDefault::getIntegerForKey(const char* key)
{
    return getIntegerForKey(key, 0);
}

int JSONDefault::getIntegerForKey(const char* key, int defaultValue)
{
    return getNumericValue(_values, key, defaultValue);
}

int64_t JSONDefault::getLargeIntForKey(const char* key)
{
    return getLargeIntForKey(key, 0);
}

int64_t JSONDefault::getLargeIntForKey(const char* key, int64_t defaultValue)
{
    return getNumericValue(_values, key, defaultValue);
}

float JSONDefault::getFloatForKey(const char* key)
{
    return getFloatForKey(key, 0.0f);
}

float JSONDefault::getFloatForKey(const char* key, float defaultValue)
{
    return getNumericValue(_values, key, defaultValue);
}

double JSONDefault::getDoubleForKey(const char* key)
{
    return getDoubleForKey(key, 0.0);
}

double JSONDefault::getDoubleForKey(const char* key, double defaultValue)
{
    return getNumericValue(_values, key, defaultValue);
}

std::string_view JSONDefault::getStringForKey(const char* key)
{
    return getStringForKey(key, "");
}

std::string_view JSONDefault::getStringForKey(const char* key, std::string_view defaultValue)
{
    if (!key)
        return defaultValue;
    if (auto it = _values.find(std::string_view{key}); it != _values.end())
    {
        if (auto* p = std::get_if<std::string>(&it->second))
            return *p;
    }
    return defaultValue;
}

// Setters
void JSONDefault::setBoolForKey(const char* key, bool value)
{
    if (!key)
        return;
    setEntryValue(_values, key, value);
    flush();
}

void JSONDefault::setIntegerForKey(const char* key, int value)
{
    if (!key)
        return;
    setEntryValue(_values, key, static_cast<int64_t>(value));
    flush();
}

void JSONDefault::setLargeIntForKey(const char* key, int64_t value)
{  // check key
    if (!key)
        return;
    setEntryValue(_values, key, value);
    flush();
}

void JSONDefault::setFloatForKey(const char* key, float value)
{
    if (!key)
        return;
    setEntryValue(_values, key, value);
    flush();
}

void JSONDefault::setDoubleForKey(const char* key, double value)
{
    if (!key)
        return;
    setEntryValue(_values, key, value);
    flush();
}

void JSONDefault::setStringForKey(const char* key, const char* value)
{
    if (!key)
        return;
    setEntryValue(_values, key, value ? std::string{value} : std::string{});
    flush();
}

// Delete
void JSONDefault::deleteValueForKey(const char* key)
{
    if (!key)
        return;
    if (auto it = _values.find(std::string_view{key}); it != _values.end())
    {
        _values.erase(it);
        flush();
    }
}

// Save
void JSONDefault::flush(bool pretty /*= false*/)
{
    auto writeAll = [this](auto& writer) {
        writer.writeStartObject();
        for (const auto& [k, v] : _values)
        {
            std::visit(
                [&writer, &k](const auto& val) {
                    using V = std::decay_t<decltype(val)>;
                    if constexpr (std::is_same_v<V, bool>)
                        writer.writeBool(k, val);
                    else if constexpr (std::is_same_v<V, std::string>)
                        writer.writeString(k, val);
                    else
                        writer.writeNumber(k, val);
                },
                v);
        }
        writer.writeEndObject();
        FileUtils::getInstance()->writeStringToFile(static_cast<std::string_view>(writer), _filePath);
    };

    if (pretty)
    {
        JsonWriter<true> writer;
        writeAll(writer);
    }
    else
    {
        JsonWriter<false> writer;
        writeAll(writer);
    }
}

// Reset
void JSONDefault::reset()
{
    _values.clear();
    flush();
}

NS_AX_EXT_END
