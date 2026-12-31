/****************************************************************************
Copyright (c) 2013-2017 Chukong Technologies Inc.
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/

#pragma once

#include "axmol/ui/LayoutGroup.h"
#include "sceneext/DictionaryHelper.h"
#include "sceneext/WidgetReader/WidgetReaderProtocol.h"
#include "axmol/base/ObjectFactory.h"
#include "axmol/base/Value.h"
#include "sceneext/SceneExtMacros.h"

namespace protocolbuffers
{
class NodeTree;
}

namespace tinyxml2
{
class XMLElement;
}

namespace ax::ext
{

class CocoLoader;
struct stExpCocoNode;

#define kCCSVersion 1.0

typedef void (ax::Object::*SEL_ParseEvent)(std::string_view, ax::Object*, const simdjson::dom::element&);
#define parseselector(_SELECTOR) (SEL_ParseEvent)(&_SELECTOR)

class SCNEXT_API GUIReader : public ax::Object
{
public:
    static GUIReader* getInstance();
    static void destroyInstance();

    ax::ui::Widget* widgetFromJsonFile(const char* fileName);

    ax::ui::Widget* widgetFromBinaryFile(const char* fileName);

    int getVersionInteger(const char* str);
    /**
     */
    void storeFileDesignSize(const char* fileName, const ax::Size& size);
    /**
     */
    ax::Size getFileDesignSize(const char* fileName) const;

    void setFilePath(std::string_view strFilePath) { m_strFilePath = strFilePath; }
    std::string_view getFilePath() const { return m_strFilePath; }

    void registerTypeAndCallBack(std::string_view classType,
                                 ax::ObjectFactory::Instance ins,
                                 Object* object,
                                 SEL_ParseEvent callBack);

    void registerTypeAndCallBack(std::string_view classType,
                                 ax::ObjectFactory::InstanceFunc ins,
                                 Object* object,
                                 SEL_ParseEvent callBack);

protected:
    GUIReader();
    ~GUIReader();

    std::string m_strFilePath;
    ax::ValueMap _fileDesignSizes;

    typedef tlx::string_map<SEL_ParseEvent> ParseCallBackMap;
    ParseCallBackMap _mapParseSelector;
    typedef tlx::string_map<Object*> ParseObjectMap;
    ParseObjectMap _mapObject;

public:
    ParseCallBackMap* getParseCallBackMap() { return &_mapParseSelector; };
    ParseObjectMap* getParseObjectMap() { return &_mapObject; };
};

class SCNEXT_API WidgetPropertiesReader : public ax::Object
{
public:
    virtual ax::ui::Widget* createWidget(const simdjson::dom::element& dic,
                                         const char* fullPath,
                                         const char* fileName) = 0;

    virtual ax::ui::Widget* widgetFromJsonDictionary(const simdjson::dom::element& data)       = 0;
    virtual void setPropsForAllWidgetFromJsonDictionary(WidgetReaderProtocol* reader,
                                                        ax::ui::Widget* widget,
                                                        const simdjson::dom::element& options) = 0;

    virtual void setPropsForAllCustomWidgetFromJsonDictionary(std::string_view classType,
                                                              ax::ui::Widget* widget,
                                                              const simdjson::dom::element& customOptions) = 0;

    // add binary parsing
    virtual ax::ui::Widget* createWidgetFromBinary(CocoLoader* cocoLoader,
                                                   stExpCocoNode* pCocoNode,
                                                   const char* fileName)                       = 0;
    virtual ax::ui::Widget* widgetFromBinary(CocoLoader* cocoLoader, stExpCocoNode* pCocoNode) = 0;
    virtual void setPropsForAllWidgetFromBinary(WidgetReaderProtocol* reader,
                                                ax::ui::Widget* widget,
                                                CocoLoader* cocoLoader,
                                                stExpCocoNode* pCocoNode)                      = 0;

protected:
    void setAnchorPointForWidget(ax::ui::Widget* widget, const simdjson::dom::element& options);
    std::string getWidgetReaderClassName(std::string_view classname);
    std::string getWidgetReaderClassName(ax::ui::Widget* widget);

    std::string_view getGUIClassName(std::string_view name);
    ax::ui::Widget* createGUI(std::string_view classname);
    WidgetReaderProtocol* createWidgetReaderProtocol(std::string_view classname);

protected:
    std::string m_strFilePath;
};

class SCNEXT_API WidgetPropertiesReader0250 : public WidgetPropertiesReader
{

public:
    WidgetPropertiesReader0250() {};
    virtual ~WidgetPropertiesReader0250() {};

    virtual ax::ui::Widget* createWidget(const simdjson::dom::element& dic,
                                         const char* fullPath,
                                         const char* fileName) override;

    ax::ui::Widget* widgetFromJsonDictionary(const simdjson::dom::element& dic) override;

    // added for binary parsing
    virtual ax::ui::Widget* createWidgetFromBinary(CocoLoader* cocoLoader,
                                                   stExpCocoNode* pCocoNode,
                                                   const char* fileName) override;

    ax::ui::Widget* widgetFromBinary(CocoLoader* cocoLoader, stExpCocoNode* pCocoNode) override;

    virtual void setPropsForAllWidgetFromBinary(WidgetReaderProtocol* reader,
                                                ax::ui::Widget* widget,
                                                CocoLoader* cocoLoader,
                                                stExpCocoNode* pCocoNode) override;

    virtual void setPropsForWidgetFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);

    virtual void setColorPropsForWidgetFromJsonDictionary(ax::ui::Widget* widget,
                                                          const simdjson::dom::element& options);
    virtual void setPropsForButtonFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForCheckBoxFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForImageViewFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForLabelFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForLabelAtlasFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForLabelBMFontFromJsonDictionary(ax::ui::Widget* widget,
                                                          const simdjson::dom::element& options);
    virtual void setPropsForLoadingBarFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForSliderFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForTextFieldFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);

    virtual void setPropsForLayoutFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);
    virtual void setPropsForScrollViewFromJsonDictionary(ax::ui::Widget* widget, const simdjson::dom::element& options);

    virtual void setPropsForAllWidgetFromJsonDictionary(WidgetReaderProtocol* reader,
                                                        ax::ui::Widget* widget,
                                                        const simdjson::dom::element& options) override;
    virtual void setPropsForAllCustomWidgetFromJsonDictionary(std::string_view classType,
                                                              ax::ui::Widget* widget,
                                                              const simdjson::dom::element& customOptions) override;
};

class SCNEXT_API WidgetPropertiesReader0300 : public WidgetPropertiesReader
{

public:
    WidgetPropertiesReader0300() {};
    virtual ~WidgetPropertiesReader0300() {};

    virtual ax::ui::Widget* createWidget(const simdjson::dom::element& dic,
                                         const char* fullPath,
                                         const char* fileName) override;

    // add bin parse support
    virtual ax::ui::Widget* createWidgetFromBinary(CocoLoader* cocoLoader,
                                                   stExpCocoNode* pCocoNode,
                                                   const char* fileName) override;

    ax::ui::Widget* widgetFromBinary(CocoLoader* cocoLoader, stExpCocoNode* pCocoNode) override;

    virtual void setPropsForAllWidgetFromBinary(WidgetReaderProtocol* reader,
                                                ax::ui::Widget* widget,
                                                CocoLoader* cocoLoader,
                                                stExpCocoNode* pCocoNode) override;

    virtual void setPropsForAllCustomWidgetFromBinary(std::string_view classType,
                                                      ax::ui::Widget* widget,
                                                      CocoLoader* cocoLoader,
                                                      stExpCocoNode* pCocoNode);

    ax::ui::Widget* widgetFromJsonDictionary(const simdjson::dom::element& dic) override;

    virtual void setPropsForAllWidgetFromJsonDictionary(WidgetReaderProtocol* reader,
                                                        ax::ui::Widget* widget,
                                                        const simdjson::dom::element& options) override;

    virtual void setPropsForAllCustomWidgetFromJsonDictionary(std::string_view classType,
                                                              ax::ui::Widget* widget,
                                                              const simdjson::dom::element& customOptions) override;
};

}  // namespace ax::ext
