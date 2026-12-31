#include "sceneio/LocalizationManager.h"
#include "axmol/base/json.h"
#include "axmol/platform/PlatformMacros.h"
#include "axmol/platform/FileUtils.h"
#include "sceneio/CSLanguageDataBinary_generated.h"

using namespace ax::ext;
static JsonLocalizationManager* _sharedJsonLocalizationManager = nullptr;

ILocalizationManager* JsonLocalizationManager::getInstance()
{
    if (!_sharedJsonLocalizationManager)
    {
        _sharedJsonLocalizationManager = new JsonLocalizationManager();
    }

    return _sharedJsonLocalizationManager;
}

void JsonLocalizationManager::destroyInstance()
{
    if (_sharedJsonLocalizationManager != nullptr)
    {
        delete _sharedJsonLocalizationManager;
        _sharedJsonLocalizationManager = nullptr;
    }
}

JsonLocalizationManager::JsonLocalizationManager() {}

JsonLocalizationManager::~JsonLocalizationManager() {}

bool JsonLocalizationManager::initLanguageData(std::string file)
{
    bool result = false;
    languageData.clear();

    simdjson::PaddedString data;
    FileUtils::getInstance()->getContents(file, &data);
    if (data.size() > 0)
    {
        simdjson::dom::parser parser;
        simdjson::dom::object obj;
        if (parser.parse(data).get_object().get(obj) == simdjson::SUCCESS)
        {
            for (auto [k, v] : obj)
            {
                std::string_view sv;
                if (v.get_string().get(sv) == simdjson::SUCCESS)
                {
                    languageData.emplace(k, std::string{sv});
                }
            }
            result = true;
        }
    }

    return result;
}

std::string JsonLocalizationManager::getLocalizationString(std::string key)
{
    std::string result = key;

    if (!languageData.empty())
    {
        auto it = languageData.find(key);
        if (it != languageData.end())
            result = it->second;
    }

    return result;
}

static BinLocalizationManager* _sharedBinLocalizationManager = nullptr;

ILocalizationManager* BinLocalizationManager::getInstance()
{
    if (!_sharedBinLocalizationManager)
    {
        _sharedBinLocalizationManager = new BinLocalizationManager();
    }

    return _sharedBinLocalizationManager;
}

void BinLocalizationManager::destroyInstance()
{
    if (_sharedBinLocalizationManager != nullptr)
    {
        delete _sharedBinLocalizationManager;
        _sharedBinLocalizationManager = nullptr;
    }
}

BinLocalizationManager::BinLocalizationManager() {}

BinLocalizationManager::~BinLocalizationManager() {}

bool BinLocalizationManager::initLanguageData(std::string file)
{
    bool result = false;
    languageData.clear();

    Data buf = FileUtils::getInstance()->getDataFromFile(file);
    if (!buf.isNull())
    {
        auto lanSet = flatbuffers::GetLanguageSet(buf.getBytes());
        if (lanSet && lanSet->languageItems()->size() > 0)
        {
            result     = true;
            auto items = lanSet->languageItems();
            int count  = items->size();
            for (int i = 0; i < count; i++)
            {
                auto it           = items->Get(i);
                std::string key   = it->key()->c_str();
                std::string value = it->value()->c_str();
                if (!key.empty())
                    languageData[key] = value;
            }
        }
    }

    return result;
}

std::string BinLocalizationManager::getLocalizationString(std::string key)
{
    std::string result = key;

    if (!languageData.empty())
    {
        auto it = languageData.find(key);
        if (it != languageData.end())
            result = it->second;
    }

    return result;
}

static bool isCurrentBinManager                         = true;
static ILocalizationManager* _sharedLocalizationManager = nullptr;

ILocalizationManager* LocalizationHelper::getCurrentManager()
{
    if (!_sharedLocalizationManager)
    {
        _sharedLocalizationManager = BinLocalizationManager::getInstance();
        isCurrentBinManager        = true;
    }

    return _sharedLocalizationManager;
}

void LocalizationHelper::setCurrentManager(ILocalizationManager* manager, bool isBinary)
{
    _sharedLocalizationManager = manager;
    isCurrentBinManager        = isBinary;
}

bool LocalizationHelper::isBinManager()
{
    return isCurrentBinManager;
}
