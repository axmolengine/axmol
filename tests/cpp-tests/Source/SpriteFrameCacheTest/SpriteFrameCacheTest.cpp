/****************************************************************************
 Copyright (c) 2012 cocos2d-x.org
 Copyright (c) 2013-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "SpriteFrameCacheTest.h"
#include "axmol/base/NinePatchImageParser.h"
#include "axmol/base/json.h"

using namespace ax;

SpriteFrameCacheTests::SpriteFrameCacheTests()
{
    ADD_TEST_CASE(SpriteFrameCachePixelFormatTest);
    ADD_TEST_CASE(SpriteFrameCacheLoadMultipleTimes);
    ADD_TEST_CASE(SpriteFrameCacheFullCheck);
    ADD_TEST_CASE(SpriteFrameCacheJsonAtlasTest);
}

SpriteFrameCachePixelFormatTest::SpriteFrameCachePixelFormatTest()
{
    const Size screenSize = Director::getInstance()->getCanvasSize();

    infoLabel = Label::create();
    infoLabel->setAnchorPoint(Point(0.5f, 1.0f));
    infoLabel->setAlignment(ax::TextHAlignment::CENTER);
    infoLabel->setPosition(screenSize.width * 0.5f, screenSize.height * 0.7f);
    addChild(infoLabel);

    // load atlas definition with specified PixelFormat and check that it matches to expected format
    loadSpriteFrames("Images/sprite_frames_test/test_A8.plist", rhi::PixelFormat::R8);
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA8888.plist", rhi::PixelFormat::RGBA8);
    loadSpriteFrames("Images/sprite_frames_test/test_AI88.plist", rhi::PixelFormat::RG8);
    loadSpriteFrames("Images/sprite_frames_test/test_RGB565.plist", rhi::PixelFormat::RGB565);
    loadSpriteFrames("Images/sprite_frames_test/test_RGB888.plist", rhi::PixelFormat::RGB8);
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA4444.plist", rhi::PixelFormat::RGBA4);
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA5551.plist", rhi::PixelFormat::RGB5A1);

    if (Environment::getInstance()->supportsPVRTC())
    {
        loadSpriteFrames("Images/sprite_frames_test/test_PVRTC2.plist", rhi::PixelFormat::PVRTC2A);
        loadSpriteFrames("Images/sprite_frames_test/test_PVRTC4.plist", rhi::PixelFormat::PVRTC4A);
        loadSpriteFrames("Images/sprite_frames_test/test_PVRTC2_NOALPHA.plist", rhi::PixelFormat::PVRTC2);
    }

    // test loading atlases without PixelFormat specified
    loadSpriteFrames("Images/sprite_frames_test/test_NoFormat.plist", rhi::PixelFormat::RGBA8);
}

void SpriteFrameCachePixelFormatTest::loadSpriteFrames(std::string_view file, ax::rhi::PixelFormat expectedFormat)
{
    SpriteFrameCache::getInstance()->addSpriteFramesWithFile(file);
    SpriteFrame* spriteFrame = SpriteFrameCache::getInstance()->getSpriteFrameByName("sprite_frames_test/grossini.png");
    Texture2D* texture       = spriteFrame->getTexture();
    const ssize_t bitsPerKB  = 8 * 1024;
    const double memorySize  = 1.0 * texture->getBitsPerPixelForFormat() * texture->getPixelSize().width *
                              texture->getPixelSize().height / bitsPerKB;

    const std::string textureInfo =
        fmt::format("{}{}: {:.2} KB\r\n", infoLabel->getString(), texture->getStringForFormat(), memorySize);
    infoLabel->setString(textureInfo);

    SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(file);
    Director::getInstance()->getTextureCache()->removeTexture(texture);
}

SpriteFrameCacheLoadMultipleTimes::SpriteFrameCacheLoadMultipleTimes()
{
    const Size screenSize = Director::getInstance()->getCanvasSize();

    // load atlas definition with specified PixelFormat and check that it matches to expected format
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA8888.plist", rhi::PixelFormat::RGBA8);
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA8888.plist", rhi::PixelFormat::RGBA8);
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA8888.plist", rhi::PixelFormat::RGBA8);
    loadSpriteFrames("Images/sprite_frames_test/test_RGBA8888.plist", rhi::PixelFormat::RGBA8);
}

void SpriteFrameCacheLoadMultipleTimes::loadSpriteFrames(std::string_view file, ax::rhi::PixelFormat expectedFormat)
{
    SpriteFrameCache::getInstance()->addSpriteFramesWithFile(file);
    SpriteFrame* spriteFrame = SpriteFrameCache::getInstance()->getSpriteFrameByName("sprite_frames_test/grossini.png");
    Texture2D* texture       = spriteFrame->getTexture();

    SpriteFrameCache::getInstance()->removeSpriteFrameByName("sprite_frames_test/grossini.png");
    Director::getInstance()->getTextureCache()->removeTexture(texture);
}

SpriteFrameCacheFullCheck::SpriteFrameCacheFullCheck()
{
    const Size screenSize = Director::getInstance()->getCanvasSize();
    // load atlas definition with specified PixelFormat and check that it matches to expected format
    loadSpriteFrames("Images/test_polygon.plist", rhi::PixelFormat::RGBA8);
}

void SpriteFrameCacheFullCheck::loadSpriteFrames(std::string_view file, ax::rhi::PixelFormat expectedFormat)
{
    auto cache = SpriteFrameCache::getInstance();

    AXASSERT(cache->isSpriteFramesWithFileLoaded("plist which not exists") == false, "Plist not exists");

    cache->addSpriteFramesWithFile(file);
    AXASSERT(cache->isSpriteFramesWithFileLoaded(file) == true, "Plist should be full after loaded");

    cache->removeSpriteFrameByName("not_exists_grossinis_sister.png");
    AXASSERT(cache->isSpriteFramesWithFileLoaded(file) == true, "Plist should not be still full");

    cache->removeSpriteFrameByName("grossinis_sister1.png");
    AXASSERT(cache->isSpriteFramesWithFileLoaded(file) == false, "Plist should not be full after remove any sprite");

    cache->addSpriteFramesWithFile(file);
    AXASSERT(cache->isSpriteFramesWithFileLoaded(file) == true, "Plist should be full after reloaded");
}

class GenericJsonArraySpriteSheetLoader : public SpriteSheetLoader
{
public:
    static constexpr uint32_t FORMAT = SpriteSheetFormat::CUSTOM + 1;

    uint32_t getFormat() override { return FORMAT; }

    void load(std::string_view filePath, SpriteFrameCache& cache) override
    {
        AXASSERT(!filePath.empty(), "atlas filename should not be nullptr");

        const auto fullPath = FileUtils::getInstance()->fullPathForFilename(filePath);
        if (fullPath.empty())
        {
            // return if plist file doesn't exist
            AXLOGD("GenericJsonArraySpriteSheetLoader: can not find {}", filePath);
            return;
        }

        simdjson::PaddedString data;
        FileUtils::getInstance()->getContents(fullPath, &data);

        simdjson::dom::parser parser;
        simdjson::dom::element jDoc;
        if (parser.parse(data).get(jDoc) != simdjson::SUCCESS)
            return;

        std::string texturePath;
        simdjson::dom::object metaObj;
        if (jDoc["meta"].get_object().get(metaObj) == simdjson::SUCCESS)
        {
            std::string_view img;
            if (metaObj["image"].get_string().get(img) == simdjson::SUCCESS)
                texturePath = img;
        }

        if (!texturePath.empty())
        {
            // build texture path relative to plist file
            texturePath = FileUtils::getInstance()->fullPathFromRelativeFile(texturePath, filePath);
        }
        else
        {
            // build texture path by replacing file extension
            texturePath = filePath;

            // remove .xxx
            const auto startPos = texturePath.find_last_of('.');
            if (startPos != std::string::npos)
            {
                texturePath = texturePath.erase(startPos);
            }

            // append .png
            texturePath = texturePath.append(".png");

            AXLOGD("GenericJsonArraySpriteSheetLoader::load: Trying to use file {} as texture", texturePath);
        }

        addSpriteFramesWithJson(jDoc, texturePath, filePath, cache);
    }

    void load(std::string_view filePath, Texture2D* texture, SpriteFrameCache& cache) override
    {
        const auto fullPath = FileUtils::getInstance()->fullPathForFilename(filePath);
        simdjson::PaddedString data;
        FileUtils::getInstance()->getContents(fullPath, &data);

        simdjson::dom::parser parser;
        simdjson::dom::element jDoc;
        if (parser.parse(data).get(jDoc) == simdjson::SUCCESS)
            addSpriteFramesWithJson(jDoc, texture, filePath, cache);
    }

    void load(std::string_view filePath, std::string_view textureFileName, SpriteFrameCache& cache) override
    {
        AXASSERT(!textureFileName.empty(), "texture name should not be null");
        const auto fullPath = FileUtils::getInstance()->fullPathForFilename(filePath);
        simdjson::PaddedString data;
        FileUtils::getInstance()->getContents(fullPath, &data);

        simdjson::dom::parser parser;
        simdjson::dom::element jDoc;
        if (parser.parse(data).get(jDoc) == simdjson::SUCCESS)
            addSpriteFramesWithJson(jDoc, textureFileName, filePath, cache);
    }

    void load(const Data& content, Texture2D* texture, SpriteFrameCache& cache) override
    {
        if (content.isNull())
        {
            return;
        }

        simdjson::padded_string padded(reinterpret_cast<const char*>(content.getBytes()), content.getSize());
        simdjson::dom::parser parser;
        simdjson::dom::element jDoc;
        if (parser.parse(padded).get(jDoc) == simdjson::SUCCESS)
            addSpriteFramesWithJson(jDoc, texture, "by#addSpriteFramesWithFileContent()", cache);
    }

    void reload(std::string_view filePath, SpriteFrameCache& cache) override
    {
        const auto fullPath = FileUtils::getInstance()->fullPathForFilename(filePath);
        simdjson::PaddedString data;
        FileUtils::getInstance()->getContents(fullPath, &data);

        simdjson::dom::parser parser;
        simdjson::dom::element doc;
        if (parser.parse(data).get(doc) != simdjson::SUCCESS)
            return;

        std::string texturePath;
        simdjson::dom::object metaObj;
        if (doc["meta"].get_object().get(metaObj) == simdjson::SUCCESS)
        {
            std::string_view img;
            if (metaObj["image"].get_string().get(img) == simdjson::SUCCESS)
                texturePath = img;
        }

        if (!texturePath.empty())
        {
            // build texture path relative to plist file
            texturePath = FileUtils::getInstance()->fullPathFromRelativeFile(texturePath, filePath);
        }
        else
        {
            // build texture path by replacing file extension
            texturePath = filePath;

            // remove .xxx
            const auto startPos = texturePath.find_last_of('.');
            if (startPos != std::string::npos)
            {
                texturePath = texturePath.erase(startPos);
            }

            // append .png
            texturePath = texturePath.append(".png");
        }

        Texture2D* texture = nullptr;
        if (Director::getInstance()->getTextureCache()->reloadTexture(texturePath))
        {
            texture = Director::getInstance()->getTextureCache()->getTextureForKey(texturePath);
        }

        if (texture)
        {
            reloadSpriteFramesWithDictionary(doc, texture, filePath, cache);
        }
        else
        {
            AXLOGD("GenericJsonArraySpriteSheetLoader::reload: Couldn't load texture");
        }
    }

protected:
    static std::string_view getString(simdjson::dom::element elem, std::string_view key)
    {
        std::string_view val;
        if (elem[key].get_string().get(val) == simdjson::SUCCESS)
            return val;
        return {};
    }

    static float getFloat(simdjson::dom::element elem, std::string_view key)
    {
        double val = 0.0;
        if (elem[key].get_double().get(val) == simdjson::SUCCESS)
            return static_cast<float>(val);
        return 0.0f;
    }

    static int getInt(simdjson::dom::element elem, std::string_view key)
    {
        int64_t val = 0;
        if (elem[key].get_int64().get(val) == simdjson::SUCCESS)
            return static_cast<int>(val);
        return 0;
    }

    static bool getBool(simdjson::dom::element elem, std::string_view key)
    {
        bool val = false;
        if (elem[key].get_bool().get(val) == simdjson::SUCCESS)
            return val;
        return false;
    }

    void addSpriteFramesWithJson(simdjson::dom::element doc,
                                 std::string_view texturePath,
                                 std::string_view atlasPath,
                                 SpriteFrameCache& cache)
    {
        Texture2D* const texture = Director::getInstance()->getTextureCache()->addImage(texturePath);

        if (texture)
        {
            addSpriteFramesWithJson(doc, texture, atlasPath, cache);
        }
        else
        {
            AXLOGD("GenericJsonArraySpriteSheetLoader::addSpriteFramesWithJson: Couldn't load texture");
        }
    }

    void addSpriteFramesWithJson(simdjson::dom::element doc,
                                 Texture2D* texture,
                                 std::string_view atlasPath,
                                 SpriteFrameCache& cache)
    {
        simdjson::dom::array framesArr;
        if (doc["frames"].get_array().get(framesArr) != simdjson::SUCCESS)
            return;

        const auto spriteSheet = std::make_shared<SpriteSheet>();
        spriteSheet->format    = getFormat();
        spriteSheet->path      = atlasPath;

        const auto textureFileName = Director::getInstance()->getTextureCache()->getTextureFilePath(texture);
        Image* image               = nullptr;
        NinePatchImageParser parser;

        for (simdjson::dom::element frameItr : framesArr)
        {
            if (!frameItr.is_object())
            {
                continue;
            }

            const auto spriteFrameName = getString(frameItr, "filename");
            auto* spriteFrame          = cache.findFrame(spriteFrameName);
            if (spriteFrame)
            {
                continue;
            }

            simdjson::dom::element frameObj;
            if (frameItr["frame"].get(frameObj) != simdjson::SUCCESS)
                continue;
            const auto frameX      = getFloat(frameObj, "x");
            const auto frameY      = getFloat(frameObj, "y");
            const auto frameW      = getFloat(frameObj, "w");
            const auto frameH      = getFloat(frameObj, "h");
            const auto textureRect = Rect(frameX, frameY, frameW, frameH);

            simdjson::dom::element sourceSizeObj;
            int originalWidth  = 0;
            int originalHeight = 0;
            if (frameItr["sourceSize"].get(sourceSizeObj) == simdjson::SUCCESS)
            {
                originalWidth  = getInt(sourceSizeObj, "w");
                originalHeight = getInt(sourceSizeObj, "w");
            }
            const auto originalSize = Size(originalWidth, originalHeight);

            simdjson::dom::element spriteSourceSizeObj;
            int trimmedWidth  = 0;
            int trimmedHeight = 0;
            if (frameItr["spriteSourceSize"].get(spriteSourceSizeObj) == simdjson::SUCCESS)
            {
                trimmedWidth  = getInt(spriteSourceSizeObj, "w");
                trimmedHeight = getInt(spriteSourceSizeObj, "h");
            }
            const auto trimmedSize = Size(trimmedWidth, trimmedHeight);

            const auto textureRotated = getBool(frameItr, "rotated");

            // create frame
            spriteFrame = SpriteFrame::createWithTexture(
                texture, Rect(textureRect.origin.x, textureRect.origin.y, trimmedSize.width, trimmedSize.height),
                textureRotated, Vec2(), originalSize);

            const auto flag = NinePatchImageParser::isNinePatchImage(spriteFrameName);
            if (flag)
            {
                if (image == nullptr)
                {
                    image = new Image();
                    image->initWithImageFile(textureFileName);
                }
                parser.setSpriteFrameInfo(image, spriteFrame->getRectInPixels(), spriteFrame->isRotated());
                cache.addSpriteFrameCapInset(spriteFrame, parser.parseCapInset(), texture);
            }

            // add sprite frame
            cache.insertFrame(spriteSheet, spriteFrameName, spriteFrame);
        }

        spriteSheet->full = true;

        AX_SAFE_DELETE(image);
    }

    void reloadSpriteFramesWithDictionary(simdjson::dom::element doc,
                                          Texture2D* texture,
                                          std::string_view atlasPath,
                                          SpriteFrameCache& cache)
    {
        simdjson::dom::array framesArr;
        if (doc["frames"].get_array().get(framesArr) != simdjson::SUCCESS)
            return;

        const auto spriteSheet = std::make_shared<SpriteSheet>();
        spriteSheet->format    = getFormat();
        spriteSheet->path      = atlasPath;

        for (simdjson::dom::element frameItr : framesArr)
        {
            if (!frameItr.is_object())
            {
                continue;
            }

            const auto spriteFrameName = getString(frameItr, "filename");
            auto* spriteFrame          = cache.findFrame(spriteFrameName);
            if (spriteFrame)
            {
                continue;
            }

            simdjson::dom::element frameObj;
            if (frameItr["frame"].get(frameObj) != simdjson::SUCCESS)
                continue;
            const auto frameX      = getFloat(frameObj, "x");
            const auto frameY      = getFloat(frameObj, "y");
            const auto frameW      = getFloat(frameObj, "w");
            const auto frameH      = getFloat(frameObj, "h");
            const auto textureRect = Rect(frameX, frameY, frameW, frameH);

            simdjson::dom::element sourceSizeObj;
            int originalWidth  = 0;
            int originalHeight = 0;
            if (frameItr["sourceSize"].get(sourceSizeObj) == simdjson::SUCCESS)
            {
                originalWidth  = getInt(sourceSizeObj, "w");
                originalHeight = getInt(sourceSizeObj, "w");
            }
            const auto originalSize = Size(originalWidth, originalHeight);

            simdjson::dom::element spriteSourceSizeObj;
            int trimmedWidth  = 0;
            int trimmedHeight = 0;
            if (frameItr["spriteSourceSize"].get(spriteSourceSizeObj) == simdjson::SUCCESS)
            {
                trimmedWidth  = getInt(spriteSourceSizeObj, "w");
                trimmedHeight = getInt(spriteSourceSizeObj, "h");
            }
            const auto trimmedSize = Size(trimmedWidth, trimmedHeight);

            const auto textureRotated = getBool(frameItr, "rotated");

            // create frame
            spriteFrame = SpriteFrame::createWithTexture(
                texture, Rect(textureRect.origin.x, textureRect.origin.y, trimmedSize.width, trimmedSize.height),
                textureRotated, Vec2(), originalSize);

            // add sprite frame
            cache.insertFrame(spriteSheet, spriteFrameName, spriteFrame);
        }
    }
};

SpriteFrameCacheJsonAtlasTest::SpriteFrameCacheJsonAtlasTest()
{
    auto* cache = SpriteFrameCache::getInstance();
    cache->registerSpriteSheetLoader(std::make_unique<GenericJsonArraySpriteSheetLoader>());

    const Size screenSize = Director::getInstance()->getCanvasSize();

    infoLabel = Label::create();
    infoLabel->setAnchorPoint(Point(0.5f, 1.0f));
    infoLabel->setAlignment(ax::TextHAlignment::CENTER);
    infoLabel->setPosition(screenSize.width * 0.5f, screenSize.height * 0.7f);
    addChild(infoLabel);

    loadSpriteFrames("Images/sprite_frames_test/test_RGB8888_generic.json"sv, rhi::PixelFormat::RGBA8);
}

SpriteFrameCacheJsonAtlasTest::~SpriteFrameCacheJsonAtlasTest()
{
    auto* cache = SpriteFrameCache::getInstance();
    cache->deregisterSpriteSheetLoader(GenericJsonArraySpriteSheetLoader::FORMAT);
}

void SpriteFrameCacheJsonAtlasTest::loadSpriteFrames(std::string_view file, ax::rhi::PixelFormat expectedFormat)
{
    SpriteFrameCache::getInstance()->addSpriteFramesWithFile(file, GenericJsonArraySpriteSheetLoader::FORMAT);
    SpriteFrame* spriteFrame =
        SpriteFrameCache::getInstance()->getSpriteFrameByName("sprite_frames_test/grossini.png"sv);
    Texture2D* texture      = spriteFrame->getTexture();
    const ssize_t bitsPerKB = 8 * 1024;
    const double memorySize = 1.0 * texture->getBitsPerPixelForFormat() * texture->getPixelSize().width *
                              texture->getPixelSize().height / bitsPerKB;
    const std::string textureInfo =
        fmt::format("{}{}: {:.2} KB\r\n", infoLabel->getString(), texture->getStringForFormat(), memorySize);
    infoLabel->setString(textureInfo);

    SpriteFrameCache::getInstance()->removeSpriteFramesFromFile(file);
    Director::getInstance()->getTextureCache()->removeTexture(texture);
}
