#ifndef DRAGONBONES_JSON_DATA_PARSER_H
#define DRAGONBONES_JSON_DATA_PARSER_H

#include "DataParser.h"
#include "axmol/base/json.h"
#include <optional>

DRAGONBONES_NAMESPACE_BEGIN

class ActionFrame
{
public:
    unsigned frameStart;
    std::vector<unsigned> actions;

    bool operator<(const ActionFrame& b) const { return frameStart < b.frameStart; }
};

class JSONDataParser : public DataParser
{
    DRAGONBONES_DISALLOW_COPY_AND_ASSIGN(JSONDataParser)

protected:
    inline static bool _hasMember(const simdjson::dom::element& rawData, const char* key)
    {
        simdjson::dom::element val;
        return rawData[key].get(val) == simdjson::SUCCESS;
    }

    inline static unsigned _getUint(const simdjson::dom::element& elem, unsigned defaultValue = 0)
    {
        uint64_t uv = 0;
        if (elem.get_uint64().get(uv) == simdjson::SUCCESS)
            return static_cast<unsigned>(uv);
        int64_t iv = 0;
        if (elem.get_int64().get(iv) == simdjson::SUCCESS)
            return static_cast<unsigned>(iv);
        double dv = 0.0;
        if (elem.get_double().get(dv) == simdjson::SUCCESS)
            return static_cast<unsigned>(dv);
        return defaultValue;
    }

    inline static int _getInt(const simdjson::dom::element& elem, int defaultValue = 0)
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
        return defaultValue;
    }

    inline static float _getFloat(const simdjson::dom::element& elem, float defaultValue = 0.0f)
    {
        double dv = 0.0;
        if (elem.get_double().get(dv) == simdjson::SUCCESS)
            return static_cast<float>(dv);
        return defaultValue;
    }

    inline static std::string _getElemString(const simdjson::dom::element& elem, std::string_view defaultValue = "")
    {
        std::string_view sv;
        if (elem.get_string().get(sv) == simdjson::SUCCESS)
            return std::string{sv};
        return std::string{defaultValue};
    }

    inline static bool _getBoolean(const simdjson::dom::element& rawData, const char* key, bool defaultValue)
    {
        simdjson::dom::element value;
        if (rawData[key].get(value) == simdjson::SUCCESS)
        {
            bool b = false;
            if (value.get_bool().get(b) == simdjson::SUCCESS)
            {
                return b;
            }
            std::string_view sv;
            if (value.get_string().get(sv) == simdjson::SUCCESS)
            {
                if (sv == "0" || sv == "NaN" || sv.empty() || sv == "false" || sv == "null" || sv == "undefined")
                {
                    return false;
                }

                return true;
            }
            if (value.is_number())
            {
                return _getInt(value, 0) != 0;
            }
        }

        return defaultValue;
    }

    inline static unsigned _getNumber(const simdjson::dom::element& rawData, const char* key, unsigned defaultValue)
    {
        simdjson::dom::element value;
        if (rawData[key].get(value) == simdjson::SUCCESS)
        {
            return _getUint(value, defaultValue);
        }

        return defaultValue;
    }

    inline static int _getNumber(const simdjson::dom::element& rawData, const char* key, int defaultValue)
    {
        simdjson::dom::element value;
        if (rawData[key].get(value) == simdjson::SUCCESS)
        {
            return _getInt(value, defaultValue);
        }

        return defaultValue;
    }

    inline static float _getNumber(const simdjson::dom::element& rawData, const char* key, float defaultValue)
    {
        simdjson::dom::element value;
        if (rawData[key].get(value) == simdjson::SUCCESS && value.is_number())
        {
            return _getFloat(value, defaultValue);
        }

        return defaultValue;
    }

    inline static std::string _getString(const simdjson::dom::element& rawData,
                                         const char* key,
                                         std::string_view defaultValue)
    {
        simdjson::dom::element value;
        if (rawData[key].get(value) == simdjson::SUCCESS)
        {
            std::string_view sv;
            if (value.get_string().get(sv) == simdjson::SUCCESS)
            {
                return std::string{sv};
            }

            double dv = 0.0;
            if (value.get_double().get(dv) == simdjson::SUCCESS)
            {
                return dragonBones::to_string(dv);
            }
        }

        return std::string{defaultValue};
    }

    inline static int _getParameter(const simdjson::dom::element& rawData, size_t index, int defaultValue)
    {
        simdjson::dom::array arr;
        if (rawData.get_array().get(arr) == simdjson::SUCCESS && arr.size() > index)
        {
            simdjson::dom::element elem;
            if (arr.at(index).get(elem) == simdjson::SUCCESS)
                return _getInt(elem, defaultValue);
        }

        return defaultValue;
    }

    inline static float _getParameter(const simdjson::dom::element& rawData, size_t index, float defaultValue)
    {
        simdjson::dom::array arr;
        if (rawData.get_array().get(arr) == simdjson::SUCCESS && arr.size() > index)
        {
            simdjson::dom::element elem;
            if (arr.at(index).get(elem) == simdjson::SUCCESS)
                return _getFloat(elem, defaultValue);
        }

        return defaultValue;
    }

    inline static std::string _getParameter(const simdjson::dom::element& rawData,
                                            size_t index,
                                            std::string_view defaultValue)
    {
        simdjson::dom::array arr;
        if (rawData.get_array().get(arr) == simdjson::SUCCESS && arr.size() > index)
        {
            simdjson::dom::element elem;
            if (arr.at(index).get(elem) == simdjson::SUCCESS)
                return _getElemString(elem, defaultValue);
        }

        return std::string{defaultValue};
    }

protected:
    unsigned _rawTextureAtlasIndex;
    std::vector<BoneData*> _rawBones;
    DragonBonesData* _data;
    ArmatureData* _armature;
    BoneData* _bone;
    SlotData* _slot;
    SkinData* _skin;
    MeshDisplayData* _mesh;
    AnimationData* _animation;
    TimelineData* _timeline;
    simdjson::dom::parser _docParser;
    std::optional<simdjson::dom::element> _rawTextureAtlases;

private:
    int _defaultColorOffset;
    int _prevClockwise;
    float _prevRotation;
    Matrix _helpMatrixA;
    Matrix _helpMatrixB;
    Transform _helpTransform;
    ColorTransform _helpColorTransform;
    Point _helpPoint;
    std::vector<float> _helpArray;
    std::vector<int16_t> _intArray;
    std::vector<float> _floatArray;
    std::vector<int16_t> _frameIntArray;
    std::vector<float> _frameFloatArray;
    std::vector<int16_t> _frameArray;
    std::vector<uint16_t> _timelineArray;
    std::vector<simdjson::dom::element> _cacheRawMeshes;
    std::vector<MeshDisplayData*> _cacheMeshes;
    std::vector<ActionFrame> _actionFrames;
    tlx::string_map<simdjson::dom::element> _weightSlotPose;
    tlx::string_map<simdjson::dom::element> _weightBonePoses;
    tlx::string_map<std::vector<BoneData*>> _cacheBones;
    tlx::string_map<std::vector<ActionData*>> _slotChildActions;

public:
    JSONDataParser()
        : _rawTextureAtlasIndex(0)
        , _rawBones()
        , _data(nullptr)
        , _armature(nullptr)
        , _bone(nullptr)
        , _slot(nullptr)
        , _skin(nullptr)
        , _mesh(nullptr)
        , _animation(nullptr)
        , _timeline(nullptr)
        , _docParser()
        , _rawTextureAtlases(std::nullopt)
        ,

        _defaultColorOffset(-1)
        , _prevClockwise(0)
        , _prevRotation(0.0f)
        , _helpMatrixA()
        , _helpMatrixB()
        , _helpTransform()
        , _helpColorTransform()
        , _helpPoint()
        , _helpArray()
        , _intArray()
        , _floatArray()
        , _frameIntArray()
        , _frameFloatArray()
        , _frameArray()
        , _timelineArray()
        , _cacheRawMeshes()
        , _cacheMeshes()
        , _actionFrames()
        , _weightSlotPose()
        , _weightBonePoses()
        , _cacheBones()
        , _slotChildActions()
    {}
    virtual ~JSONDataParser() {}

private:
    void _getCurvePoint(float x1,
                        float y1,
                        float x2,
                        float y2,
                        float x3,
                        float y3,
                        float x4,
                        float y4,
                        float t,
                        Point& result);
    void _samplingEasingCurve(const simdjson::dom::element& curve, std::vector<float>& samples);
    void _parseActionDataInFrame(const simdjson::dom::element& rawData,
                                 unsigned frameStart,
                                 BoneData* bone,
                                 SlotData* slot);
    void _mergeActionFrame(const simdjson::dom::element& rawData,
                           unsigned frameStart,
                           ActionType type,
                           BoneData* bone,
                           SlotData* slot);
    unsigned _parseCacheActionFrame(ActionFrame& frame);

protected:
    virtual ArmatureData* _parseArmature(const simdjson::dom::element& rawData, float scale);
    virtual BoneData* _parseBone(const simdjson::dom::element& rawData);
    virtual ConstraintData* _parseIKConstraint(const simdjson::dom::element& rawData);
    virtual SlotData* _parseSlot(const simdjson::dom::element& rawData, int zOrder);
    virtual SkinData* _parseSkin(const simdjson::dom::element& rawData);
    virtual DisplayData* _parseDisplay(const simdjson::dom::element& rawData);
    virtual void _parsePivot(const simdjson::dom::element& rawData, ImageDisplayData& display);
    virtual void _parseMesh(const simdjson::dom::element& rawData, MeshDisplayData& mesh);
    virtual BoundingBoxData* _parseBoundingBox(const simdjson::dom::element& rawData);
    virtual PolygonBoundingBoxData* _parsePolygonBoundingBox(const simdjson::dom::element& rawData);
    virtual AnimationData* _parseAnimation(const simdjson::dom::element& rawData);
    virtual TimelineData* _parseTimeline(
        const simdjson::dom::element& rawData,
        const char* framesKey,
        TimelineType type,
        bool addIntOffset,
        bool addFloatOffset,
        unsigned frameValueCount,
        const std::function<unsigned(const simdjson::dom::element& rawData, unsigned frameStart, unsigned frameCount)>&
            frameParser);
    virtual void _parseBoneTimeline(const simdjson::dom::element& rawData);
    virtual void _parseSlotTimeline(const simdjson::dom::element& rawData);
    virtual unsigned _parseFrame(const simdjson::dom::element& rawData, unsigned frameStart, unsigned frameCount);
    virtual unsigned _parseTweenFrame(const simdjson::dom::element& rawData, unsigned frameStart, unsigned frameCount);
    virtual unsigned _parseActionFrame(const ActionFrame& rawData, unsigned frameStart, unsigned frameCount);
    virtual unsigned _parseZOrderFrame(const simdjson::dom::element& rawData, unsigned frameStart, unsigned frameCount);
    virtual unsigned _parseBoneAllFrame(const simdjson::dom::element& rawData,
                                        unsigned frameStart,
                                        unsigned frameCount);
    virtual unsigned _parseBoneTranslateFrame(const simdjson::dom::element& rawData,
                                              unsigned frameStart,
                                              unsigned frameCount);
    virtual unsigned _parseBoneRotateFrame(const simdjson::dom::element& rawData,
                                           unsigned frameStart,
                                           unsigned frameCount);
    virtual unsigned _parseBoneScaleFrame(const simdjson::dom::element& rawData,
                                          unsigned frameStart,
                                          unsigned frameCount);
    virtual unsigned _parseSlotDisplayFrame(const simdjson::dom::element& rawData,
                                            unsigned frameStart,
                                            unsigned frameCount);
    virtual unsigned _parseSlotColorFrame(const simdjson::dom::element& rawData,
                                          unsigned frameStart,
                                          unsigned frameCount);
    virtual unsigned _parseSlotFFDFrame(const simdjson::dom::element& rawData,
                                        unsigned frameStart,
                                        unsigned frameCount);
    virtual unsigned _parseIKConstraintFrame(const simdjson::dom::element& rawData,
                                             unsigned frameStart,
                                             unsigned frameCount);
    virtual const std::vector<ActionData*>& _parseActionData(const simdjson::dom::element& rawData,
                                                             ActionType type,
                                                             BoneData* bone,
                                                             SlotData* slot);
    virtual void _parseTransform(const simdjson::dom::element& rawData, Transform& transform, float scale);
    virtual void _parseColorTransform(const simdjson::dom::element& rawData, ColorTransform& color);
    virtual void _parseArray(const simdjson::dom::element& rawData);
    virtual DragonBonesData* _parseDragonBonesData(const simdjson::dom::element& rawData, float scale = 1.0f);
    virtual void _parseTextureAtlasData(const simdjson::dom::element& rawData,
                                        TextureAtlasData& textureAtlasData,
                                        float scale = 1.0f);

public:
    virtual DragonBonesData* parseDragonBonesData(const char* rawData, float scale = 1.0f) override;
    virtual bool parseTextureAtlasData(const char* rawData,
                                       TextureAtlasData& textureAtlasData,
                                       float scale = 1.0f) override;
};

DRAGONBONES_NAMESPACE_END
#endif  // DRAGONBONES_JSON_DATA_PARSER_H
