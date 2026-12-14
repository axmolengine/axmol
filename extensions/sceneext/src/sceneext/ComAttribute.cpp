/****************************************************************************
Copyright (c) 2013-2017 Chukong Technologies Inc.
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#include "sceneext/ComAttribute.h"
#include "axmol/platform/FileUtils.h"

using namespace ax;

namespace ax::ext
{

IMPLEMENT_CLASS_COMPONENT_INFO(ComAttribute)

const std::string ComAttribute::COMPONENT_NAME = "CCComAttribute";

ComAttribute::ComAttribute()
{
    _name = COMPONENT_NAME;
}

ComAttribute::~ComAttribute()
{
    _dict.clear();
}

bool ComAttribute::init()
{
    return true;
}

void ComAttribute::setInt(std::string_view key, int value)
{
    _dict[key] = ax::Value(value);
}

void ComAttribute::setFloat(std::string_view key, float value)
{
    _dict[key] = ax::Value(value);
}

void ComAttribute::setBool(std::string_view key, bool value)
{
    _dict[key] = ax::Value(value);
}

void ComAttribute::setString(std::string_view key, std::string_view value)
{
    _dict[key] = ax::Value(value);
}

int ComAttribute::getInt(std::string_view key, int def) const
{
    if (_dict.find(key) != _dict.end())
    {
        const ax::Value& v = _dict.at(key);
        return v.asInt();
    }

    if (!DICTOOL->checkObjectExist_json(_doc.root, key.data()))
    {
        return def;
    }

    return DICTOOL->getIntValue_json(_doc.root, key.data());
}

float ComAttribute::getFloat(std::string_view key, float def) const
{
    if (_dict.find(key) != _dict.end())
    {
        const ax::Value& v = _dict.at(key);
        return v.asFloat();
    }

    if (!DICTOOL->checkObjectExist_json(_doc.root, key.data()))
    {
        return def;
    }
    return DICTOOL->getFloatValue_json(_doc.root, key.data());
}

bool ComAttribute::getBool(std::string_view key, bool def) const
{
    if (_dict.find(key) != _dict.end())
    {
        const ax::Value& v = _dict.at(key);
        return v.asBool();
    }

    if (!DICTOOL->checkObjectExist_json(_doc.root, key.data()))
    {
        return def;
    }

    return DICTOOL->getBooleanValue_json(_doc.root, key.data());
}

std::string ComAttribute::getString(std::string_view key, std::string_view def) const
{
    if (_dict.find(key) != _dict.end())
    {
        const ax::Value& v = _dict.at(key);
        return v.asString();
    }

    if (!DICTOOL->checkObjectExist_json(_doc.root, key.data()))
    {
        return std::string{def};
    }

    return DICTOOL->getStringValue_json(_doc.root, key.data());
}

ComAttribute* ComAttribute::create()
{
    ComAttribute* pRet = new ComAttribute();
    if (pRet->init())
    {
        pRet->autorelease();
    }
    else
    {
        AX_SAFE_DELETE(pRet);
    }
    return pRet;
}

bool ComAttribute::serialize(void* r)
{
    bool ret = false;
    do
    {
        AX_BREAK_IF(r == nullptr);
        SerData* serData                = (SerData*)(r);
        const simdjson::dom::element* v = serData->_rData;
        stExpCocoNode* cocoNode         = serData->_cocoNode;
        CocoLoader* cocoLoader          = serData->_cocoLoader;
        const char* className           = nullptr;
        const char* comName             = nullptr;
        const char* file                = nullptr;
        std::string filePath;
        if (v != nullptr)
        {
            className = DICTOOL->getStringValue_json(*v, "classname");
            AX_BREAK_IF(className == nullptr);
            comName                                = DICTOOL->getStringValue_json(*v, "name");
            const simdjson::dom::element& fileData = DICTOOL->getSubDictionary_json(*v, "fileData");
            AX_BREAK_IF(!DICTOOL->checkObjectExist_json(fileData));
            file = DICTOOL->getStringValue_json(fileData, "path");
            AX_BREAK_IF(file == nullptr);
            auto resType = DICTOOL->getIntValue_json(fileData, "resourceType", -1);
            AX_BREAK_IF(resType != 0);
        }
        else if (cocoNode != nullptr)
        {
            className = cocoNode[1].GetValue(cocoLoader);
            AX_BREAK_IF(className == nullptr);
            comName                 = cocoNode[2].GetValue(cocoLoader);
            stExpCocoNode* fileData = cocoNode[3].GetChildArray(cocoLoader);
            AX_BREAK_IF(!fileData);
            file = fileData[0].GetValue(cocoLoader);
            AX_BREAK_IF(file == nullptr);
            auto resType = atoi(fileData[2].GetValue(cocoLoader));
            AX_BREAK_IF(resType != 0);
        }
        if (comName != nullptr)
        {
            setName(comName);
        }
        else
        {
            setName(className);
        }
        if (file != nullptr)
        {
            filePath.assign(ax::FileUtils::getInstance()->fullPathForFilename(file));
        }
        if (parse(filePath))
        {
            ret = true;
        }

    } while (0);
    return ret;
}

bool ComAttribute::parse(std::string_view jsonFile)
{
    simdjson::PaddedString content;
    FileUtils::getInstance()->getContents(jsonFile, &content);
    return _doc.parse(content);
}

}  // namespace ax::ext
