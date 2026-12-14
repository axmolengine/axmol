/****************************************************************************
Copyright (c) 2013-2017 Chukong Technologies Inc.
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#pragma once

#include <string_view>
#include "axmol/base/json.h"
#include "sceneext/SceneExtMacros.h"

#define DICTOOL DictionaryHelper::getInstance()

namespace ax::ext
{
struct SCNEXT_API JsonDocument
{
    simdjson::dom::parser parser;
    simdjson::dom::element root;
    bool valid{false};

    JsonDocument();
    bool parse(std::string_view content);
    bool parse(const simdjson::PaddedString& content);
};

/**
 *  @lua NA
 */
class SCNEXT_API DictionaryHelper
{
public:
    DictionaryHelper();
    ~DictionaryHelper();
    static DictionaryHelper* getInstance();
    static void destroyInstance();
    static simdjson::dom::element nullElement();

    simdjson::dom::element getSubDictionary_json(const simdjson::dom::element& root, const char* key);
    simdjson::dom::element getSubDictionary_json(const simdjson::dom::element& root, const char* key, int idx);
    simdjson::dom::element getSubDictionary_json(const simdjson::dom::element& root, int idx);

    int getIntValue_json(const simdjson::dom::element& root, const char* key, int def = 0);
    float getFloatValue_json(const simdjson::dom::element& root, const char* key, float def = 0.0f);
    bool getBooleanValue_json(const simdjson::dom::element& root, const char* key, bool def = false);
    const char* getStringValue_json(const simdjson::dom::element& root, const char* key, const char* def = nullptr);
    int getArrayCount_json(const simdjson::dom::element& root, const char* key, int def = 0);

    int getIntValueFromArray_json(const simdjson::dom::element& root, const char* arrayKey, int idx, int def = 0);
    float getFloatValueFromArray_json(const simdjson::dom::element& root,
                                      const char* arrayKey,
                                      int idx,
                                      float def = 0.0f);
    bool getBoolValueFromArray_json(const simdjson::dom::element& root,
                                    const char* arrayKey,
                                    int idx,
                                    bool def = false);
    const char* getStringValueFromArray_json(const simdjson::dom::element& root,
                                             const char* arrayKey,
                                             int idx,
                                             const char* def = nullptr);
    simdjson::dom::element getDictionaryFromArray_json(const simdjson::dom::element& root, const char* key, int idx);
    bool checkObjectExist_json(const simdjson::dom::element& root);
    bool checkObjectExist_json(const simdjson::dom::element& root, const char* key);
    bool checkObjectExist_json(const simdjson::dom::element& root, int index);
};

}  // namespace ax::ext
