/****************************************************************************

Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT

 A simple JsonWriter implementation like dotnet Utf8JsonWriter API.

 ****************************************************************************/

#pragma once

#include <string_view>
#include <type_traits>

#include "axmol/tlx/byte_buffer.hpp"
#include "axmol/tlx/format.hpp"

namespace ax
{
struct JsonWriterOptions
{
    char indentChar       = ' ';
    int indentCharCount   = 2;
    int initialBufferSize = 128;
};

template <bool _Pretty = true>
class JsonWriter
{
public:
    JsonWriter()
    {
        setOptions(JsonWriterOptions{});
        _buffer.reserve(_options.initialBufferSize);
    }
    ~JsonWriter() {}

    explicit JsonWriter(const JsonWriterOptions& options)
    {
        setOptions(options);
        _buffer.reserve(_options.initialBufferSize);
    }

    void setOptions(const JsonWriterOptions& options) { _options = options; }

    explicit operator std::string_view() const
    {
        return std::string_view{reinterpret_cast<const char*>(_buffer.data()), _buffer.size()};
    }

#pragma region write values
    void writeBoolValue(bool value) { writeRawToken(value ? "true"sv : "false"sv); }
    template <typename _Nty>
        requires(std::is_arithmetic_v<_Nty> && !std::is_same_v<std::remove_cv_t<_Nty>, bool>)
    void writeNumberValue(_Nty value)
    {
        writeUnquoteValue(value);
    }
    void writeNullValue() { writeRawToken("null"sv); }

    void writeStringValue(std::string_view value) { writeQuoteValue(value); }

    template <typename _Nty, size_t _N>
    void writeNumberValues(_Nty (&values)[_N])
    {
        for (auto v : values)
            writeNumberValue(v);
    }
#pragma endregion

#pragma region write values with propName
    void writeBool(std::string_view propertyName, bool value)
    {
        writePropertyName(propertyName);
        writeBoolValue(value);
    }
    template <typename _Nty>
        requires(std::is_arithmetic_v<_Nty> && !std::is_same_v<std::remove_cv_t<_Nty>, bool>)
    void writeNumber(std::string_view propertyName, _Nty value)
    {
        writePropertyName(propertyName);
        writeNumberValue(value);
    }
    void writeString(std::string_view propertyName, std::string_view value)
    {
        writePropertyName(propertyName);
        writeStringValue(value);
    }
    void writeNull(std::string_view propertyName)
    {
        writePropertyName(propertyName);
        writeNullValue();
    }
    template <typename Intty, size_t _N>
    void writeNumberArray(std::string_view propertyName, Intty (&values)[_N])
    {
        writeStartArray(propertyName);
        writeNumberValues(values);
        writeEndArray();
    }
#pragma endregion

#pragma region array & object
    void writeStartArray(std::string_view propertyName)
    {
        writePropertyName(propertyName);
        writeStartArray();
    }
    void writeStartObject(std::string_view propertyName)
    {
        writePropertyName(propertyName);
        writeStartObject();
    }
    void writeStartArray() { writeStartCollection('['); }
    void writeEndArray() { writeEndCollection(']'); }

    void writeStartObject() { writeStartCollection('{'); }
    void writeEndObject() { writeEndCollection('}'); }
#pragma endregion

    void writePropertyName(std::string_view propertyName)
    {
        if constexpr (_Pretty)
        {
            fillIndentChars();
            _pendingValue = true;
        }
        _buffer.push_back('"');
        writeEscapedString(propertyName);
        _buffer += "\":"sv;
        if constexpr (_Pretty)
            _buffer.push_back(_options.indentChar);
    }

protected:
    void writeEscapedString(std::string_view value)
    {
        size_t chunkStart = 0;
        const size_t len  = value.size();
        for (size_t i = 0; i < len; ++i)
        {
            const unsigned char ch = static_cast<unsigned char>(value[i]);
            std::string_view esc;
            char unicodeBuf[6];
            switch (ch)
            {
            case '"':
                esc = "\\\""sv;
                break;
            case '\\':
                esc = "\\\\"sv;
                break;
            case '\b':
                esc = "\\b"sv;
                break;
            case '\f':
                esc = "\\f"sv;
                break;
            case '\n':
                esc = "\\n"sv;
                break;
            case '\r':
                esc = "\\r"sv;
                break;
            case '\t':
                esc = "\\t"sv;
                break;
            default:
                if (ch < 0x20)
                {
                    static constexpr char kHexDigits[] = "0123456789abcdef";
                    unicodeBuf[0]                      = '\\';
                    unicodeBuf[1]                      = 'u';
                    unicodeBuf[2]                      = '0';
                    unicodeBuf[3]                      = '0';
                    unicodeBuf[4]                      = kHexDigits[(ch >> 4) & 0x0F];
                    unicodeBuf[5]                      = kHexDigits[ch & 0x0F];
                    esc                                = std::string_view{unicodeBuf, sizeof(unicodeBuf)};
                    break;
                }
                continue;
            }
            if (i > chunkStart)
                _buffer += value.substr(chunkStart, i - chunkStart);
            _buffer += esc;
            chunkStart = i + 1;
        }
        if (chunkStart < len)
            _buffer += value.substr(chunkStart);
    }

    void writeRawToken(std::string_view token)
    {
        if constexpr (_Pretty)
            if (!_pendingValue)
                fillIndentChars();

        _buffer += token;
        _buffer.push_back(',');
        if constexpr (_Pretty)
            _buffer.push_back('\n');

        _pendingValue = false;
    }

    void writeQuoteValue(const std::string_view& value)
    {
        if constexpr (_Pretty)
            if (!_pendingValue)
                fillIndentChars();

        _buffer.push_back('"');
        writeEscapedString(value);
        _buffer += "\","sv;
        if constexpr (_Pretty)
            _buffer.push_back('\n');

        _pendingValue = false;
    }
    template <typename _Ty>
    void writeUnquoteValue(const _Ty& value)
    {
        if constexpr (_Pretty)
            if (!_pendingValue)
                fillIndentChars();

        fmt::vformat_to(std::back_inserter(_buffer), "{},", fmt::make_format_args(value));
        if constexpr (_Pretty)
            _buffer.push_back('\n');

        _pendingValue = false;
    }

    void writeStartCollection(const char startChar)
    {
        if constexpr (_Pretty)
            if (!_pendingValue)
                fillIndentChars();

        ++_level;

        _buffer.push_back(startChar);
        if constexpr (_Pretty)
            _buffer.push_back('\n');

        _pendingValue = false;
    }

    void writeEndCollection(const char termChar)
    {
        if (_buffer.empty())
            return;

        --_level;

        if constexpr (_Pretty)
        {
            if (_buffer.back() == '\n')
                _buffer.pop_back();  // pop '\n'
        }
        if (_buffer.back() == ',')
            _buffer.pop_back();
        if constexpr (_Pretty)
        {
            _buffer.push_back('\n');
            fillIndentChars();
        }
        _buffer.push_back(termChar);

        if (_level != 0)
            _buffer.push_back(',');
        if constexpr (_Pretty)
            _buffer.push_back('\n');
    }

    void fillIndentChars()
    {
        if constexpr (_Pretty)
            if (_level)
                _buffer.extend(_level * _options.indentCharCount, _options.indentChar);
    }

    tlx::byte_buffer _buffer;
    uint16_t _level{0};
    bool _pendingValue{false};
    JsonWriterOptions _options;
};
}  // namespace ax
