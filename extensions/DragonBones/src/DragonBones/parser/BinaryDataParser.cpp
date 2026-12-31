#include "BinaryDataParser.h"

DRAGONBONES_NAMESPACE_BEGIN

TimelineData* BinaryDataParser::_parseBinaryTimeline(TimelineType type, unsigned offset, TimelineData* timelineData)
{
    const auto timeline = timelineData != nullptr ? timelineData : BaseObject::borrowObject<TimelineData>();
    timeline->type      = type;
    timeline->offset    = offset;

    _timeline = timeline;

    const auto keyFrameCount =
        (unsigned)_timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineKeyFrameCount];
    if (keyFrameCount == 1)
    {
        timeline->frameIndicesOffset = -1;
    }
    else
    {
        unsigned frameIndicesOffset = 0;
        const auto totalFrameCount  = _animation->frameCount + 1;  // One more frame than animation.
        auto& frameIndices          = _data->frameIndices;

        frameIndicesOffset           = frameIndices.size();
        timeline->frameIndicesOffset = frameIndicesOffset;
        frameIndices.resize(frameIndicesOffset + totalFrameCount);

        for (size_t i = 0, iK = 0, frameStart = 0, frameCount = 0; i < totalFrameCount; ++i)
        {
            if (frameStart + frameCount <= i && iK < keyFrameCount)
            {
                frameStart =
                    _frameArray[_animation->frameOffset +
                                _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameOffset + iK]];
                if (iK == keyFrameCount - 1)
                {
                    frameCount = _animation->frameCount - frameStart;
                }
                else
                {
                    frameCount = _frameArray[_animation->frameOffset +
                                             _timelineArray[timeline->offset +
                                                            (unsigned)BinaryOffset::TimelineFrameOffset + iK + 1]] -
                                 frameStart;
                }

                iK++;
            }

            frameIndices[frameIndicesOffset + i] = iK - 1;
        }
    }

    _timeline = nullptr;

    return timeline;
}

void BinaryDataParser::_parseVertices(const simdjson::dom::element& rawData, VerticesData& vertices)
{
    vertices.offset = _getUint(rawData[OFFSET].value_unsafe());

    const auto weightOffset = _intArray[vertices.offset + (unsigned)BinaryOffset::MeshWeightOffset];
    if (weightOffset >= 0)
    {
        const auto weight      = BaseObject::borrowObject<WeightData>();
        const auto vertexCount = _intArray[vertices.offset + (unsigned)BinaryOffset::MeshVertexCount];
        const auto boneCount   = (unsigned)_intArray[weightOffset + (unsigned)BinaryOffset::WeigthBoneCount];
        weight->offset         = weightOffset;

        for (size_t i = 0; i < boneCount; ++i)
        {
            const auto boneIndex = _intArray[weightOffset + (unsigned)BinaryOffset::WeigthBoneIndices + i];
            weight->addBone(_rawBones[boneIndex]);
        }

        auto boneIndicesOffset = weightOffset + (unsigned)BinaryOffset::WeigthBoneIndices + boneCount;
        unsigned weightCount   = 0;
        for (size_t i = 0, l = vertexCount; i < l; ++i)
        {
            const auto vertexBoneCount = (unsigned)_intArray[boneIndicesOffset++];
            weightCount += vertexBoneCount;
            boneIndicesOffset += vertexBoneCount;
        }

        weight->count   = weightCount;
        vertices.weight = weight;
    }
}

void BinaryDataParser::_parseMesh(const simdjson::dom::element& rawData, MeshDisplayData& mesh)
{
    _parseVertices(rawData, mesh.vertices);
}

AnimationData* BinaryDataParser::_parseAnimation(const simdjson::dom::element& rawData)
{
    const auto animation  = BaseObject::borrowObject<AnimationData>();
    animation->frameCount = std::max(_getNumber(rawData, DURATION, 1), 1);
    animation->playTimes  = _getNumber(rawData, PLAY_TIMES, 1);
    animation->duration   = (float)(animation->frameCount) / _armature->frameRate;  // float
    animation->fadeInTime = _getNumber(rawData, FADE_IN_TIME, 0.0f);
    animation->scale      = _getNumber(rawData, SCALE, 1.0f);
    animation->name       = _getString(rawData, NAME, DEFAULT_NAME);
    if (animation->name.empty())
    {
        animation->name = DEFAULT_NAME;
    }

    // Offsets.
    simdjson::dom::array offsets;
    if (rawData[OFFSET].get_array().get(offsets) == simdjson::SUCCESS)
    {
        animation->frameIntOffset   = _getUint(offsets.at(0).value_unsafe());
        animation->frameFloatOffset = _getUint(offsets.at(1).value_unsafe());
        animation->frameOffset      = _getUint(offsets.at(2).value_unsafe());
    }

    _animation = animation;

    simdjson::dom::element elem;
    if (rawData[ACTION].get(elem) == simdjson::SUCCESS)
    {
        animation->actionTimeline = _parseBinaryTimeline(TimelineType::Action, _getUint(elem));
    }

    if (rawData[Z_ORDER].get(elem) == simdjson::SUCCESS)
    {
        animation->zOrderTimeline = _parseBinaryTimeline(TimelineType::ZOrder, _getUint(elem));
    }

    simdjson::dom::object rawTimelinesObj;
    if (rawData[BONE].get_object().get(rawTimelinesObj) == simdjson::SUCCESS)
    {
        for (auto [key, val] : rawTimelinesObj)
        {
            const auto bone = _armature->getBone(std::string{key});
            if (bone == nullptr)
            {
                continue;
            }

            simdjson::dom::array rawTimelines;
            if (val.get_array().get(rawTimelines) == simdjson::SUCCESS)
            {
                for (size_t i = 0, l = rawTimelines.size(); i < l; i += 2)
                {
                    const auto timelineType   = (TimelineType)_getInt(rawTimelines.at(i).value_unsafe());
                    const auto timelineOffset = _getUint(rawTimelines.at(i + 1).value_unsafe());
                    const auto timeline       = _parseBinaryTimeline(timelineType, timelineOffset);
                    _animation->addBoneTimeline(bone, timeline);
                }
            }
        }
    }

    if (rawData[SLOT].get_object().get(rawTimelinesObj) == simdjson::SUCCESS)
    {
        for (auto [key, val] : rawTimelinesObj)
        {
            const auto slot = _armature->getSlot(std::string{key});
            if (slot == nullptr)
            {
                continue;
            }

            simdjson::dom::array rawTimelines;
            if (val.get_array().get(rawTimelines) == simdjson::SUCCESS)
            {
                for (size_t i = 0, l = rawTimelines.size(); i < l; i += 2)
                {
                    const auto timelineType   = (TimelineType)_getInt(rawTimelines.at(i).value_unsafe());
                    const auto timelineOffset = _getUint(rawTimelines.at(i + 1).value_unsafe());
                    const auto timeline       = _parseBinaryTimeline(timelineType, timelineOffset);
                    _animation->addSlotTimeline(slot, timeline);
                }
            }
        }
    }

    if (rawData[CONSTRAINT].get_object().get(rawTimelinesObj) == simdjson::SUCCESS)
    {
        for (auto [key, val] : rawTimelinesObj)
        {
            const auto constraint = _armature->getConstraint(std::string{key});
            if (constraint == nullptr)
            {
                continue;
            }

            simdjson::dom::array rawTimelines;
            if (val.get_array().get(rawTimelines) == simdjson::SUCCESS)
            {
                for (size_t i = 0, l = rawTimelines.size(); i < l; i += 2)
                {
                    const auto timelineType   = (TimelineType)_getInt(rawTimelines.at(i).value_unsafe());
                    const auto timelineOffset = _getUint(rawTimelines.at(i + 1).value_unsafe());
                    const auto timeline       = _parseBinaryTimeline(timelineType, timelineOffset);
                    _animation->addConstraintTimeline(constraint, timeline);
                }
            }
        }
    }

    _animation = nullptr;

    return animation;
}

void BinaryDataParser::_parseArray(const simdjson::dom::element& rawData)
{
    simdjson::dom::array offsets;
    if (rawData[OFFSET].get_array().get(offsets) == simdjson::SUCCESS)
    {
        _data->binary   = _binary;
        _data->intArray = _intArray = (int16_t*)(_binary + _binaryOffset + _getUint(offsets.at(0).value_unsafe()));
        _data->floatArray = _floatArray = (float*)(_binary + _binaryOffset + _getUint(offsets.at(2).value_unsafe()));
        _data->frameIntArray            = _frameIntArray =
            (int16_t*)(_binary + _binaryOffset + _getUint(offsets.at(4).value_unsafe()));
        _data->frameFloatArray = _frameFloatArray =
            (float*)(_binary + _binaryOffset + _getUint(offsets.at(6).value_unsafe()));
        _data->frameArray = _frameArray = (int16_t*)(_binary + _binaryOffset + _getUint(offsets.at(8).value_unsafe()));
        _data->timelineArray            = _timelineArray =
            (uint16_t*)(_binary + _binaryOffset + _getUint(offsets.at(10).value_unsafe()));
    }
}

DragonBonesData* BinaryDataParser::parseDragonBonesData(const char* rawData, float scale)
{
    DRAGONBONES_ASSERT(rawData != nullptr, "");

    if (rawData[0] != 'D' || rawData[1] != 'B' || rawData[2] != 'D' || rawData[3] != 'T')
    {
        DRAGONBONES_ASSERT(false, "Nonsupport data.");
        return nullptr;
    }

    const auto headerLength = (size_t)(((uint32_t*)(rawData + 8))[0]);
    const auto headerBytes  = rawData + 8 + 4;
    simdjson::padded_string padded(headerBytes, headerLength);
    simdjson::dom::element document;
    if (_docParser.parse(padded).get(document) != simdjson::SUCCESS)
    {
        return nullptr;
    }

    _binaryOffset = 8 + 4 + headerLength;
    _binary       = rawData;

    return JSONDataParser::_parseDragonBonesData(document, scale);
}

DRAGONBONES_NAMESPACE_END
