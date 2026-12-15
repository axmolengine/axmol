#include "JSONDataParser.h"

DRAGONBONES_NAMESPACE_BEGIN

void JSONDataParser::_getCurvePoint(float x1,
                                    float y1,
                                    float x2,
                                    float y2,
                                    float x3,
                                    float y3,
                                    float x4,
                                    float y4,
                                    float t,
                                    Point& result)
{
    const auto l_t  = 1.0f - t;
    const auto powA = l_t * l_t;
    const auto powB = t * t;
    const auto kA   = l_t * powA;
    const auto kB   = 3.0f * t * powA;
    const auto kC   = 3.0f * l_t * powB;
    const auto kD   = t * powB;

    result.x = kA * x1 + kB * x2 + kC * x3 + kD * x4;
    result.y = kA * y1 + kB * y2 + kC * y3 + kD * y4;
}

void JSONDataParser::_samplingEasingCurve(const simdjson::dom::element& curve, std::vector<float>& samples)
{
    simdjson::dom::array curveArr;
    if (curve.get_array().get(curveArr) != simdjson::SUCCESS)
        return;

    int curveCount = static_cast<int>(curveArr.size());
    int stepIndex  = -2;
    for (size_t i = 0, l = samples.size(); i < l; ++i)
    {
        float t = (float)(i + 1) / (l + 1);  // float
        while ((stepIndex + 6 < curveCount ? _getFloat(curveArr.at(stepIndex + 6).value_unsafe(), 1.0f) : 1.0f) < t)
        {
            stepIndex += 6;
        }

        const auto isInCurve = stepIndex >= 0 && stepIndex + 6 < curveCount;
        const auto x1        = isInCurve ? _getFloat(curveArr.at(stepIndex).value_unsafe()) : 0.0f;
        const auto y1        = isInCurve ? _getFloat(curveArr.at(stepIndex + 1).value_unsafe()) : 0.0f;
        const auto x2        = _getFloat(curveArr.at(stepIndex + 2).value_unsafe());
        const auto y2        = _getFloat(curveArr.at(stepIndex + 3).value_unsafe());
        const auto x3        = _getFloat(curveArr.at(stepIndex + 4).value_unsafe());
        const auto y3        = _getFloat(curveArr.at(stepIndex + 5).value_unsafe());
        const auto x4        = isInCurve ? _getFloat(curveArr.at(stepIndex + 6).value_unsafe(), 1.0f) : 1.0f;
        const auto y4        = isInCurve ? _getFloat(curveArr.at(stepIndex + 7).value_unsafe(), 1.0f) : 1.0f;

        float lower  = 0.0f;
        float higher = 1.0f;
        while (higher - lower > 0.0001f)
        {
            const auto percentage = (higher + lower) * 0.5f;
            _getCurvePoint(x1, y1, x2, y2, x3, y3, x4, y4, percentage, _helpPoint);
            if (t - _helpPoint.x > 0.0f)
            {
                lower = percentage;
            }
            else
            {
                higher = percentage;
            }
        }

        samples[i] = _helpPoint.y;
    }
}

void JSONDataParser::_parseActionDataInFrame(const simdjson::dom::element& rawData,
                                             unsigned frameStart,
                                             BoneData* bone,
                                             SlotData* slot)
{
    simdjson::dom::element elem;
    if (rawData[EVENT].get(elem) == simdjson::SUCCESS)
    {
        _mergeActionFrame(elem, frameStart, ActionType::Frame, bone, slot);
    }

    if (rawData[SOUND].get(elem) == simdjson::SUCCESS)
    {
        _mergeActionFrame(elem, frameStart, ActionType::Sound, bone, slot);
    }

    if (rawData[ACTION].get(elem) == simdjson::SUCCESS)
    {
        _mergeActionFrame(elem, frameStart, ActionType::Play, bone, slot);
    }

    if (rawData[EVENTS].get(elem) == simdjson::SUCCESS)
    {
        _mergeActionFrame(elem, frameStart, ActionType::Frame, bone, slot);
    }

    if (rawData[ACTIONS].get(elem) == simdjson::SUCCESS)
    {
        _mergeActionFrame(elem, frameStart, ActionType::Play, bone, slot);
    }
}

void JSONDataParser::_mergeActionFrame(const simdjson::dom::element& rawData,
                                       unsigned frameStart,
                                       ActionType type,
                                       BoneData* bone,
                                       SlotData* slot)
{
    const auto actionOffset = _armature->actions.size();
    const auto& actions     = _parseActionData(rawData, type, bone, slot);
    ActionFrame* frame      = nullptr;

    for (const auto action : actions)
    {
        _armature->addAction(action, false);
    }

    if (_actionFrames.empty())  // First frame.
    {
        _actionFrames.resize(1);
        _actionFrames[0].frameStart = 0;
    }

    for (auto& eachFrame : _actionFrames)  // Get same frame.
    {
        if (eachFrame.frameStart == frameStart)
        {
            frame = &eachFrame;
            break;
        }
    }

    if (frame == nullptr)  // Create and cache frame.
    {
        const auto frameCount = _actionFrames.size();
        _actionFrames.resize(frameCount + 1);
        frame             = &_actionFrames[frameCount];
        frame->frameStart = frameStart;
    }

    for (size_t i = 0; i < actions.size(); ++i)  // Cache action offsets.
    {
        frame->actions.push_back(actionOffset + i);
    }
}

unsigned JSONDataParser::_parseCacheActionFrame(ActionFrame& frame)
{
    const auto frameOffset = _frameArray.size();
    const auto actionCount = frame.actions.size();
    _frameArray.resize(_frameArray.size() + 1 + 1 + actionCount);
    _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition]     = frame.frameStart;
    _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition + 1] = actionCount;  // Action count.

    for (size_t i = 0; i < actionCount; ++i)  // Action offsets.
    {
        _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition + 2 + i] = frame.actions[i];
    }

    return frameOffset;
}

ArmatureData* JSONDataParser::_parseArmature(const simdjson::dom::element& rawData, float scale)
{
    const auto armature = BaseObject::borrowObject<ArmatureData>();
    armature->name      = _getString(rawData, NAME, "");
    armature->frameRate = _getNumber(rawData, FRAME_RATE, _data->frameRate);
    armature->scale     = scale;

    std::string_view typeSv;
    if (rawData[TYPE].get_string().get(typeSv) == simdjson::SUCCESS)
    {
        armature->type = _getArmatureType(std::string{typeSv});
    }
    else
    {
        armature->type = (ArmatureType)_getNumber(rawData, TYPE, (int)ArmatureType::Armature);
    }

    if (armature->frameRate == 0)  // Data error.
    {
        armature->frameRate = 24;
    }

    _armature = armature;

    simdjson::dom::element rawCanvas;
    if (rawData[CANVAS].get(rawCanvas) == simdjson::SUCCESS)
    {
        const auto canvas     = BaseObject::borrowObject<CanvasData>();
        canvas->hasBackground = _hasMember(rawCanvas, COLOR);
        canvas->color         = _getNumber(rawCanvas, COLOR, 0);
        canvas->aabb.x        = _getNumber(rawCanvas, X, 0.0f) * armature->scale;
        canvas->aabb.y        = _getNumber(rawCanvas, Y, 0.0f) * armature->scale;
        canvas->aabb.width    = _getNumber(rawCanvas, WIDTH, 0.0f) * armature->scale;
        canvas->aabb.height   = _getNumber(rawCanvas, HEIGHT, 0.0f) * armature->scale;
        //
        armature->canvas = canvas;
    }

    simdjson::dom::element rawAABB;
    if (rawData[AABB].get(rawAABB) == simdjson::SUCCESS)
    {
        armature->aabb.x      = _getNumber(rawAABB, X, 0.0f) * armature->scale;
        armature->aabb.y      = _getNumber(rawAABB, Y, 0.0f) * armature->scale;
        armature->aabb.width  = _getNumber(rawAABB, WIDTH, 0.0f) * armature->scale;
        armature->aabb.height = _getNumber(rawAABB, HEIGHT, 0.0f) * armature->scale;
    }

    simdjson::dom::array rawBones;
    if (rawData[BONE].get_array().get(rawBones) == simdjson::SUCCESS)
    {
        for (const auto rawBone : rawBones)
        {
            const auto& parentName = _getString(rawBone, PARENT, "");
            const auto bone        = _parseBone(rawBone);

            if (!parentName.empty())  // Get bone parent.
            {
                const auto parent = armature->getBone(parentName);
                if (parent != nullptr)
                {
                    bone->parent = parent;
                }
                else  // Cache.
                {
                    auto& cacheBones = _cacheBones[parentName];
                    cacheBones.push_back(bone);
                }
            }

            auto iterator = _cacheBones.find(bone->name);
            if (iterator != _cacheBones.end())
            {
                for (const auto child : _cacheBones[bone->name])
                {
                    child->parent = bone;
                }

                _cacheBones.erase(iterator);
            }

            armature->addBone(bone);
            _rawBones.push_back(bone);  // Cache raw bones sort.
        }
    }

    simdjson::dom::array rawIKS;
    if (rawData[IK].get_array().get(rawIKS) == simdjson::SUCCESS)
    {
        for (const auto rawIK : rawIKS)
        {
            const auto constraint = _parseIKConstraint(rawIK);
            if (constraint)
            {
                armature->addConstraint(constraint);
            }
        }
    }

    armature->sortBones();

    simdjson::dom::array rawSlots;
    if (rawData[SLOT].get_array().get(rawSlots) == simdjson::SUCCESS)
    {
        int zOrder = 0;
        for (const auto rawSlot : rawSlots)
        {
            armature->addSlot(_parseSlot(rawSlot, zOrder++));
        }
    }

    simdjson::dom::array rawSkins;
    if (rawData[SKIN].get_array().get(rawSkins) == simdjson::SUCCESS)
    {
        for (const auto rawSkin : rawSkins)
        {
            armature->addSkin(_parseSkin(rawSkin));
        }
    }

    for (size_t i = 0, l = _cacheRawMeshes.size(); i < l; ++i)  // Link mesh.
    {
        const auto& rawMeshData = _cacheRawMeshes[i];
        const auto& shareName   = _getString(rawMeshData, SHARE, "");
        if (shareName.empty())
        {
            continue;
        }

        auto skinName = _getString(rawMeshData, SKIN, DEFAULT_NAME);
        if (skinName.empty())  //
        {
            skinName = DEFAULT_NAME;
        }

        const auto shareMesh = armature->getMesh(skinName, "", shareName);  // TODO slot;
        if (shareMesh == nullptr)
        {
            continue;  // Error.
        }

        const auto mesh = _cacheMeshes[i];
        mesh->vertices.shareFrom(shareMesh->vertices);
    }

    simdjson::dom::array rawAnimations;
    if (rawData[ANIMATION].get_array().get(rawAnimations) == simdjson::SUCCESS)
    {
        for (const auto rawAnimation : rawAnimations)
        {
            armature->addAnimation(_parseAnimation(rawAnimation));
        }
    }

    simdjson::dom::element rawDefaultActions;
    if (rawData[DEFAULT_ACTIONS].get(rawDefaultActions) == simdjson::SUCCESS)
    {
        const auto& actions = _parseActionData(rawDefaultActions, ActionType::Play, nullptr, nullptr);
        for (const auto action : actions)
        {
            armature->addAction(action, true);

            if (action->type == ActionType::Play)  // Set default animation from default action.
            {
                const auto animation = armature->getAnimation(action->name);
                if (animation != nullptr)
                {
                    armature->defaultAnimation = animation;
                }
            }
        }
    }

    simdjson::dom::element rawActions;
    if (rawData[ACTIONS].get(rawActions) == simdjson::SUCCESS)
    {
        const auto& actions = _parseActionData(rawActions, ActionType::Play, nullptr, nullptr);

        for (const auto action : actions)
        {
            armature->addAction(action, false);
        }
    }

    // Clear helper.
    _rawBones.clear();
    _cacheRawMeshes.clear();
    _cacheMeshes.clear();
    _armature = nullptr;

    _weightSlotPose.clear();
    _weightBonePoses.clear();
    _cacheBones.clear();
    _slotChildActions.clear();

    return armature;
}

BoneData* JSONDataParser::_parseBone(const simdjson::dom::element& rawData)
{
    const auto bone          = BaseObject::borrowObject<BoneData>();
    bone->inheritTranslation = _getBoolean(rawData, INHERIT_TRANSLATION, true);
    bone->inheritRotation    = _getBoolean(rawData, INHERIT_ROTATION, true);
    bone->inheritScale       = _getBoolean(rawData, INHERIT_SCALE, true);
    bone->inheritReflection  = _getBoolean(rawData, INHERIT_REFLECTION, true);
    bone->length             = _getNumber(rawData, LENGTH, 0.0f) * _armature->scale;
    bone->name               = _getString(rawData, NAME, "");

    simdjson::dom::element rawTransform;
    if (rawData[TRANSFORM].get(rawTransform) == simdjson::SUCCESS)
    {
        _parseTransform(rawTransform, bone->transform, _armature->scale);
    }

    return bone;
}

ConstraintData* JSONDataParser::_parseIKConstraint(const simdjson::dom::element& rawData)
{
    const auto bone = _armature->getBone(_getString(rawData, BONE, ""));
    if (bone == nullptr)
    {
        return nullptr;
    }

    const auto target = _armature->getBone(_getString(rawData, TARGET, ""));
    if (target == nullptr)
    {
        return nullptr;
    }

    const auto constraint    = BaseObject::borrowObject<IKConstraintData>();
    constraint->scaleEnabled = _getBoolean(rawData, SCALE, false);
    constraint->bendPositive = _getBoolean(rawData, BEND_POSITIVE, true);
    constraint->weight       = _getNumber(rawData, WEIGHT, 1.0f);
    constraint->name         = _getString(rawData, NAME, "");
    constraint->bone         = bone;
    constraint->target       = target;

    const auto chain = _getNumber(rawData, CHAIN, (unsigned)0);
    if (chain > 0 && bone->parent != nullptr)
    {
        constraint->root = bone->parent;
        constraint->bone = bone;
    }
    else
    {
        constraint->root = bone;
        constraint->bone = nullptr;
    }

    return constraint;
}

SlotData* JSONDataParser::_parseSlot(const simdjson::dom::element& rawData, int zOrder)
{
    const auto slot    = BaseObject::borrowObject<SlotData>();
    slot->displayIndex = _getNumber(rawData, DISPLAY_INDEX, (int)0);
    slot->zOrder       = zOrder;
    slot->name         = _getString(rawData, NAME, "");
    slot->parent       = _armature->getBone(_getString(rawData, PARENT, ""));

    std::string_view blendSv;
    if (rawData[BLEND_MODE].get_string().get(blendSv) == simdjson::SUCCESS)
    {
        slot->blendMode = _getBlendMode(std::string{blendSv});
    }
    else
    {
        slot->blendMode = (BlendMode)_getNumber(rawData, BLEND_MODE, (int)BlendMode::Normal);
    }

    simdjson::dom::element rawColor;
    if (rawData[COLOR].get(rawColor) == simdjson::SUCCESS)
    {
        slot->color = SlotData::createColor();
        _parseColorTransform(rawColor, *slot->color);
    }
    else
    {
        slot->color = &SlotData::DEFAULT_COLOR;
    }

    simdjson::dom::element rawActions;
    if (rawData[ACTIONS].get(rawActions) == simdjson::SUCCESS)
    {
        _slotChildActions[slot->name] = _parseActionData(rawActions, ActionType::Play, nullptr, nullptr);
    }

    return slot;
}

SkinData* JSONDataParser::_parseSkin(const simdjson::dom::element& rawData)
{
    const auto skin = BaseObject::borrowObject<SkinData>();
    skin->name      = _getString(rawData, NAME, DEFAULT_NAME);
    if (skin->name.empty())
    {
        skin->name = DEFAULT_NAME;
    }

    simdjson::dom::array rawSlots;
    if (rawData[SLOT].get_array().get(rawSlots) == simdjson::SUCCESS)
    {
        _skin = skin;

        for (const auto rawSlot : rawSlots)
        {
            const auto& slotName = _getString(rawSlot, NAME, "");
            const auto slot      = _armature->getSlot(slotName);
            if (slot != nullptr)
            {
                _slot = slot;

                simdjson::dom::array rawDisplays;
                if (rawSlot[DISPLAY].get_array().get(rawDisplays) == simdjson::SUCCESS)
                {
                    for (const auto rawDisplay : rawDisplays)
                    {
                        if (!rawDisplay.is_null())
                        {
                            skin->addDisplay(slotName, _parseDisplay(rawDisplay));
                        }
                        else
                        {
                            skin->addDisplay(slotName, nullptr);
                        }
                    }
                }

                _slot = nullptr;
            }
        }

        _skin = nullptr;
    }

    return skin;
}

DisplayData* JSONDataParser::_parseDisplay(const simdjson::dom::element& rawData)
{
    const auto& name     = _getString(rawData, NAME, "");
    const auto& path     = _getString(rawData, PATH, "");
    auto type            = DisplayType::Image;
    DisplayData* display = nullptr;

    std::string_view typeSv;
    if (rawData[TYPE].get_string().get(typeSv) == simdjson::SUCCESS)
    {
        type = _getDisplayType(std::string{typeSv});
    }
    else
    {
        type = (DisplayType)_getNumber(rawData, TYPE, (int)DisplayType::Image);
    }

    switch (type)
    {
    case dragonBones::DisplayType::Image:
    {
        const auto imageDisplay = BaseObject::borrowObject<ImageDisplayData>();
        imageDisplay->name      = name;
        imageDisplay->path      = !path.empty() ? path : name;
        _parsePivot(rawData, *imageDisplay);

        display = imageDisplay;
        break;
    }

    case dragonBones::DisplayType::Armature:
    {
        const auto armatureDisplay        = BaseObject::borrowObject<ArmatureDisplayData>();
        armatureDisplay->name             = name;
        armatureDisplay->path             = !path.empty() ? path : name;
        armatureDisplay->inheritAnimation = true;

        simdjson::dom::element rawActions;
        if (rawData[ACTIONS].get(rawActions) == simdjson::SUCCESS)
        {
            const auto& actions = _parseActionData(rawActions, ActionType::Play, nullptr, nullptr);

            for (const auto action : actions)
            {
                armatureDisplay->addAction(action);
            }
        }
        else if (_slotChildActions.find(_slot->name) != _slotChildActions.cend())
        {
            const auto displays = _skin->getDisplays(_slot->name);
            if (displays == nullptr ? _slot->displayIndex == 0 : (size_t)_slot->displayIndex == displays->size())
            {
                for (const auto action : _slotChildActions[_slot->name])
                {
                    armatureDisplay->addAction(action);
                }

                _slotChildActions.erase(_slotChildActions.find(_slot->name));
            }
        }

        display = armatureDisplay;
        break;
    }

    case dragonBones::DisplayType::Mesh:
    {
        const auto meshDisplay              = BaseObject::borrowObject<MeshDisplayData>();
        meshDisplay->vertices.inheritDeform = _getBoolean(rawData, INHERIT_DEFORM, true);
        meshDisplay->name                   = name;
        meshDisplay->path                   = !path.empty() ? path : name;
        meshDisplay->vertices.data          = _data;

        if (_hasMember(rawData, SHARE))
        {
            _cacheRawMeshes.push_back(rawData);
            _cacheMeshes.push_back(meshDisplay);
        }
        else
        {
            _parseMesh(rawData, *meshDisplay);
        }

        display = meshDisplay;
        break;
    }

    case dragonBones::DisplayType::BoundingBox:
    {
        const auto boundingBox = _parseBoundingBox(rawData);
        if (boundingBox != nullptr)
        {
            const auto boundingBoxDisplay   = BaseObject::borrowObject<BoundingBoxDisplayData>();
            boundingBoxDisplay->name        = name;
            boundingBoxDisplay->path        = !path.empty() ? path : name;
            boundingBoxDisplay->boundingBox = boundingBox;

            display = boundingBoxDisplay;
        }
        break;
    }
    }

    simdjson::dom::element rawTransform;
    if (display != nullptr && rawData[TRANSFORM].get(rawTransform) == simdjson::SUCCESS)
    {
        _parseTransform(rawTransform, display->transform, _armature->scale);
    }

    return display;
}

void JSONDataParser::_parsePivot(const simdjson::dom::element& rawData, ImageDisplayData& display)
{
    simdjson::dom::element rawPivot;
    if (rawData[PIVOT].get(rawPivot) == simdjson::SUCCESS)
    {
        display.pivot.x = _getNumber(rawPivot, X, 0.0f);
        display.pivot.y = _getNumber(rawPivot, Y, 0.0f);
    }
    else
    {
        display.pivot.x = 0.5f;
        display.pivot.y = 0.5f;
    }
}

void JSONDataParser::_parseMesh(const simdjson::dom::element& rawData, MeshDisplayData& mesh)
{
    simdjson::dom::array rawVertices;
    simdjson::dom::array rawUVs;
    simdjson::dom::array rawTriangles;
    if (rawData[VERTICES].get_array().get(rawVertices) != simdjson::SUCCESS ||
        rawData[UVS].get_array().get(rawUVs) != simdjson::SUCCESS ||
        rawData[TRIANGLES].get_array().get(rawTriangles) != simdjson::SUCCESS)
    {
        return;
    }
    const auto vertexCount   = rawVertices.size() / 2;
    const auto triangleCount = rawTriangles.size() / 3;
    const auto vertexOffset  = _floatArray.size();
    const auto uvOffset      = vertexOffset + vertexCount * 2;
    const auto meshOffset    = _intArray.size();
    const auto meshName      = _skin->name + "_" + _slot->name + "_" + mesh.name;  // Cache pose data.

    mesh.vertices.offset = meshOffset;
    _intArray.resize(_intArray.size() + 1 + 1 + 1 + 1 + triangleCount * 3);
    _intArray[meshOffset + (unsigned)BinaryOffset::MeshVertexCount]   = vertexCount;
    _intArray[meshOffset + (unsigned)BinaryOffset::MeshTriangleCount] = triangleCount;
    _intArray[meshOffset + (unsigned)BinaryOffset::MeshFloatOffset]   = vertexOffset;
    for (size_t i = 0, l = triangleCount * 3; i < l; ++i)
    {
        _intArray[meshOffset + (unsigned)BinaryOffset::MeshVertexIndices + i] =
            _getUint(rawTriangles.at(i).value_unsafe());
    }

    _floatArray.resize(_floatArray.size() + vertexCount * 2 + vertexCount * 2);
    for (size_t i = 0, l = vertexCount * 2; i < l; ++i)
    {
        _floatArray[vertexOffset + i] = _getFloat(rawVertices.at(i).value_unsafe());
        _floatArray[uvOffset + i]     = _getFloat(rawUVs.at(i).value_unsafe());
    }

    simdjson::dom::array rawWeights;
    if (rawData[WEIGHTS].get_array().get(rawWeights) == simdjson::SUCCESS)
    {
        const auto rawSlotPoseElem  = rawData[SLOT_POSE].value_unsafe();
        const auto rawBonePosesElem = rawData[BONE_POSE].value_unsafe();
        const auto rawSlotPose      = rawSlotPoseElem.get_array().value_unsafe();
        const auto rawBonePoses     = rawBonePosesElem.get_array().value_unsafe();
        const auto& sortedBones     = _armature->sortedBones;
        std::vector<unsigned> weightBoneIndices;
        const unsigned weightBoneCount = rawBonePoses.size() / 7;
        const auto floatOffset         = _floatArray.size();
        const auto weightCount         = (rawWeights.size() - vertexCount) / 2;  // uint
        const auto weightOffset        = _intArray.size();
        const auto weight              = BaseObject::borrowObject<WeightData>();

        weight->count  = weightCount;
        weight->offset = weightOffset;
        weightBoneIndices.resize(weightBoneCount);
        _intArray.resize(_intArray.size() + 1 + 1 + weightBoneCount + vertexCount + weightCount);
        _intArray[weightOffset + (unsigned)BinaryOffset::WeigthFloatOffset] = floatOffset;

        for (size_t i = 0; i < weightBoneCount; ++i)
        {
            const auto rawBoneIndex = _getUint(rawBonePoses.at(i * 7).value_unsafe());
            const auto bone         = _rawBones[rawBoneIndex];
            weight->addBone(bone);
            weightBoneIndices[i]                                                    = rawBoneIndex;
            _intArray[weightOffset + (unsigned)BinaryOffset::WeigthBoneIndices + i] = indexOf(sortedBones, bone);
        }

        _floatArray.resize(_floatArray.size() + weightCount * 3);

        _helpMatrixA.a  = _getFloat(rawSlotPose.at(0).value_unsafe());
        _helpMatrixA.b  = _getFloat(rawSlotPose.at(1).value_unsafe());
        _helpMatrixA.c  = _getFloat(rawSlotPose.at(2).value_unsafe());
        _helpMatrixA.d  = _getFloat(rawSlotPose.at(3).value_unsafe());
        _helpMatrixA.tx = _getFloat(rawSlotPose.at(4).value_unsafe());
        _helpMatrixA.ty = _getFloat(rawSlotPose.at(5).value_unsafe());

        for (size_t i = 0, iW = 0, iB = weightOffset + (unsigned)BinaryOffset::WeigthBoneIndices + weightBoneCount,
                    iV = floatOffset;
             i < vertexCount; ++i)
        {
            const auto iD              = i * 2;
            const auto vertexBoneCount = _getUint(rawWeights.at(iW++).value_unsafe());
            _intArray[iB++]            = vertexBoneCount;

            auto x = _floatArray[vertexOffset + iD];
            auto y = _floatArray[vertexOffset + iD + 1];
            _helpMatrixA.transformPoint(x, y, _helpPoint);

            x = _helpPoint.x;
            y = _helpPoint.y;

            for (size_t j = 0; j < vertexBoneCount; ++j)
            {
                const auto rawBoneIndex = _getUint(rawWeights.at(iW++).value_unsafe());
                const auto boneIndex    = indexOf(weightBoneIndices, rawBoneIndex);
                const auto matrixOffset = boneIndex * 7 + 1;

                _helpMatrixB.a  = _getFloat(rawBonePoses.at(matrixOffset + 0).value_unsafe());
                _helpMatrixB.b  = _getFloat(rawBonePoses.at(matrixOffset + 1).value_unsafe());
                _helpMatrixB.c  = _getFloat(rawBonePoses.at(matrixOffset + 2).value_unsafe());
                _helpMatrixB.d  = _getFloat(rawBonePoses.at(matrixOffset + 3).value_unsafe());
                _helpMatrixB.tx = _getFloat(rawBonePoses.at(matrixOffset + 4).value_unsafe());
                _helpMatrixB.ty = _getFloat(rawBonePoses.at(matrixOffset + 5).value_unsafe());
                _helpMatrixB.invert();
                _helpMatrixB.transformPoint(x, y, _helpPoint);

                _intArray[iB++]   = boneIndex;
                _floatArray[iV++] = _getFloat(rawWeights.at(iW++).value_unsafe());
                _floatArray[iV++] = _helpPoint.x;
                _floatArray[iV++] = _helpPoint.y;
            }
        }

        mesh.vertices.weight       = weight;
        _weightSlotPose[meshName]  = rawSlotPoseElem;
        _weightBonePoses[meshName] = rawBonePosesElem;
    }
}

BoundingBoxData* JSONDataParser::_parseBoundingBox(const simdjson::dom::element& rawData)
{
    BoundingBoxData* boundingBox = nullptr;
    BoundingBoxType type         = BoundingBoxType::Rectangle;
    std::string_view subTypeSv;
    if (rawData[SUB_TYPE].get_string().get(subTypeSv) == simdjson::SUCCESS)
    {
        type = _getBoundingBoxType(std::string{subTypeSv});
    }
    else
    {
        type = (BoundingBoxType)_getNumber(rawData, SUB_TYPE, (int)type);
    }

    switch (type)
    {
    case BoundingBoxType::Rectangle:
        boundingBox = BaseObject::borrowObject<RectangleBoundingBoxData>();
        break;

    case BoundingBoxType::Ellipse:
        boundingBox = BaseObject::borrowObject<EllipseBoundingBoxData>();
        break;

    case BoundingBoxType::Polygon:
        boundingBox = _parsePolygonBoundingBox(rawData);
        break;
    }

    if (boundingBox != nullptr)
    {
        boundingBox->color = _getNumber(rawData, COLOR, 0x000000);
        if (boundingBox->type == BoundingBoxType::Rectangle || boundingBox->type == BoundingBoxType::Ellipse)
        {
            boundingBox->width  = _getNumber(rawData, WIDTH, 0.0f);
            boundingBox->height = _getNumber(rawData, HEIGHT, 0.0f);
        }
    }

    return boundingBox;
}

PolygonBoundingBoxData* JSONDataParser::_parsePolygonBoundingBox(const simdjson::dom::element& rawData)
{
    const auto polygonBoundingBox = BaseObject::borrowObject<PolygonBoundingBoxData>();

    simdjson::dom::array rawVertices;
    if (rawData[VERTICES].get_array().get(rawVertices) == simdjson::SUCCESS)
    {
        auto& vertices = polygonBoundingBox->vertices;

        polygonBoundingBox->vertices.resize(rawVertices.size());

        for (size_t i = 0, l = rawVertices.size(); i < l; i += 2)
        {
            const auto x    = _getFloat(rawVertices.at(i).value_unsafe());
            const auto y    = _getFloat(rawVertices.at(i + 1).value_unsafe());
            vertices[i]     = x;
            vertices[i + 1] = y;

            // AABB.
            if (i == 0)
            {
                polygonBoundingBox->x      = x;
                polygonBoundingBox->y      = y;
                polygonBoundingBox->width  = x;
                polygonBoundingBox->height = y;
            }
            else
            {
                if (x < polygonBoundingBox->x)
                {
                    polygonBoundingBox->x = x;
                }
                else if (x > polygonBoundingBox->width)
                {
                    polygonBoundingBox->width = x;
                }

                if (y < polygonBoundingBox->y)
                {
                    polygonBoundingBox->y = y;
                }
                else if (y > polygonBoundingBox->height)
                {
                    polygonBoundingBox->height = y;
                }
            }
        }

        polygonBoundingBox->width -= polygonBoundingBox->x;
        polygonBoundingBox->height -= polygonBoundingBox->y;
    }
    else
    {
        DRAGONBONES_ASSERT(false, "Data error.\n Please reexport DragonBones Data to fixed the bug.");
    }

    return polygonBoundingBox;
}

AnimationData* JSONDataParser::_parseAnimation(const simdjson::dom::element& rawData)
{
    const auto animation  = BaseObject::borrowObject<AnimationData>();
    animation->frameCount = std::max(_getNumber(rawData, DURATION, (unsigned)1), (unsigned)1);
    animation->playTimes  = _getNumber(rawData, PLAY_TIMES, (unsigned)1);
    animation->duration   = (float)animation->frameCount / _armature->frameRate;  // float
    animation->fadeInTime = _getNumber(rawData, FADE_IN_TIME, 0.0f);
    animation->scale      = _getNumber(rawData, SCALE, 1.0f);
    animation->name       = _getString(rawData, NAME, DEFAULT_NAME);

    if (animation->name.empty())
    {
        animation->name = DEFAULT_NAME;
    }

    animation->frameIntOffset   = _frameIntArray.size();
    animation->frameFloatOffset = _frameFloatArray.size();
    animation->frameOffset      = _frameArray.size();

    _animation = animation;

    simdjson::dom::array rawFrames;
    if (rawData[FRAME].get_array().get(rawFrames) == simdjson::SUCCESS)
    {
        const auto keyFrameCount = rawFrames.size();
        if (keyFrameCount > 0)
        {
            unsigned frameStart = 0;
            for (const auto rawFrame : rawFrames)
            {
                _parseActionDataInFrame(rawFrame, frameStart, nullptr, nullptr);
                frameStart += _getNumber(rawFrame, DURATION, (unsigned)1);
            }
        }
    }

    simdjson::dom::element zOrderElem;
    if (rawData[Z_ORDER].get(zOrderElem) == simdjson::SUCCESS)
    {
        _animation->zOrderTimeline =
            _parseTimeline(zOrderElem, FRAME, TimelineType::ZOrder, false, false, 0,
                           std::bind(&JSONDataParser::_parseZOrderFrame, this, std::placeholders::_1,
                                     std::placeholders::_2, std::placeholders::_3));
    }

    simdjson::dom::array rawBoneTimelines;
    if (rawData[BONE].get_array().get(rawBoneTimelines) == simdjson::SUCCESS)
    {
        for (const auto rawTimeline : rawBoneTimelines)
        {
            _parseBoneTimeline(rawTimeline);
        }
    }

    simdjson::dom::array rawSlotTimelines;
    if (rawData[SLOT].get_array().get(rawSlotTimelines) == simdjson::SUCCESS)
    {
        for (const auto rawTimeline : rawSlotTimelines)
        {
            _parseSlotTimeline(rawTimeline);
        }
    }

    simdjson::dom::array rawFFDTimelines;
    if (rawData[FFD].get_array().get(rawFFDTimelines) == simdjson::SUCCESS)
    {
        for (const auto rawTimeline : rawFFDTimelines)
        {
            auto skinName           = _getString(rawTimeline, SKIN, DEFAULT_NAME);
            const auto& slotName    = _getString(rawTimeline, SLOT, "");
            const auto& displayName = _getString(rawTimeline, NAME, "");

            if (skinName.empty())  //
            {
                skinName = DEFAULT_NAME;
            }

            _slot = _armature->getSlot(slotName);
            _mesh = _armature->getMesh(skinName, slotName, displayName);
            if (_slot == nullptr || _mesh == nullptr)
            {
                continue;
            }

            const auto timeline =
                _parseTimeline(rawTimeline, FRAME, TimelineType::SlotDeform, false, true, 0,
                               std::bind(&JSONDataParser::_parseSlotFFDFrame, this, std::placeholders::_1,
                                         std::placeholders::_2, std::placeholders::_3));
            if (timeline != nullptr)
            {
                _animation->addSlotTimeline(_slot, timeline);
            }

            _slot = nullptr;
            _mesh = nullptr;
        }
    }

    simdjson::dom::array rawIKTimelines;
    if (rawData[IK].get_array().get(rawIKTimelines) == simdjson::SUCCESS)
    {
        for (const auto rawTimeline : rawIKTimelines)
        {
            const auto& constraintName = _getString(rawTimeline, NAME, "");
            const auto constraint      = _armature->getConstraint(constraintName);
            if (constraint == nullptr)
            {
                continue;
            }

            const auto timeline =
                _parseTimeline(rawTimeline, FRAME, TimelineType::IKConstraint, true, false, 2,
                               std::bind(&JSONDataParser::_parseIKConstraintFrame, this, std::placeholders::_1,
                                         std::placeholders::_2, std::placeholders::_3));

            if (timeline != nullptr)
            {
                _animation->addConstraintTimeline(constraint, timeline);
            }
        }
    }

    if (_actionFrames.size() > 0)
    {
        std::sort(_actionFrames.begin(), _actionFrames.end());

        const auto timeline = _animation->actionTimeline = BaseObject::borrowObject<TimelineData>();
        const auto keyFrameCount                         = _actionFrames.size();
        timeline->type                                   = TimelineType::Action;
        timeline->offset                                 = _timelineArray.size();
        _timelineArray.resize(_timelineArray.size() + 1 + 1 + 1 + 1 + 1 + keyFrameCount);
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineScale]            = 100;
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineOffset]           = 0;
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineKeyFrameCount]    = keyFrameCount;
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueCount]  = 0;
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueOffset] = 0;

        _timeline = timeline;

        if (keyFrameCount == 1)
        {
            timeline->frameIndicesOffset = -1;
            _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameOffset + 0] =
                _parseCacheActionFrame(_actionFrames[0]) - _animation->frameOffset;
        }
        else
        {
            const auto totalFrameCount   = _animation->frameCount + 1;  // One more frame than animation.
            auto& frameIndices           = _data->frameIndices;
            timeline->frameIndicesOffset = frameIndices.size();
            frameIndices.resize(frameIndices.size() + totalFrameCount);

            for (size_t i = 0, iK = 0, frameStart = 0, frameCount = 0; i < totalFrameCount; ++i)
            {
                if (frameStart + frameCount <= i && iK < keyFrameCount)
                {
                    auto& frame = _actionFrames[iK];
                    frameStart  = frame.frameStart;
                    if (iK == keyFrameCount - 1)
                    {
                        frameCount = _animation->frameCount - frameStart;
                    }
                    else
                    {
                        frameCount = _actionFrames[iK + 1].frameStart - frameStart;
                    }

                    _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameOffset + iK] =
                        _parseActionFrame(frame, frameStart, frameCount) - _animation->frameOffset;
                    iK++;
                }

                frameIndices[timeline->frameIndicesOffset + i] = iK - 1;
            }
        }

        _timeline = nullptr;
        _actionFrames.clear();
    }

    _animation = nullptr;

    return animation;
}

TimelineData* JSONDataParser::_parseTimeline(
    const simdjson::dom::element& rawData,
    const char* framesKey,
    TimelineType type,
    bool addIntOffset,
    bool addFloatOffset,
    unsigned frameValueCount,
    const std::function<unsigned(const simdjson::dom::element& rawData, unsigned frameStart, unsigned frameCount)>&
        frameParser)
{
    simdjson::dom::array rawFrames;
    if (rawData[framesKey].get_array().get(rawFrames) != simdjson::SUCCESS)
    {
        return nullptr;
    }

    const auto keyFrameCount = rawFrames.size();
    if (keyFrameCount == 0)
    {
        return nullptr;
    }

    const auto timeline = BaseObject::borrowObject<TimelineData>();
    timeline->type      = type;
    timeline->offset    = _timelineArray.size();
    _timelineArray.resize(_timelineArray.size() + 1 + 1 + 1 + 1 + 1 + keyFrameCount);
    _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineScale] = _getNumber(rawData, SCALE, 1.0f) * 100.f;
    _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineOffset] =
        _getNumber(rawData, OFFSET, 0.0f) * 100.f;
    _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineKeyFrameCount]   = keyFrameCount;
    _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueCount] = frameValueCount;
    if (addIntOffset)
    {
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueOffset] =
            _frameIntArray.size() - _animation->frameIntOffset;
    }
    else if (addFloatOffset)
    {
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueOffset] =
            _frameFloatArray.size() - _animation->frameFloatOffset;
    }
    else
    {
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueOffset] = 0;
    }

    _timeline = timeline;

    if (keyFrameCount == 1)  // Only one frame.
    {
        timeline->frameIndicesOffset = -1;
        _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameOffset + 0] =
            frameParser(rawFrames.at(0).value_unsafe(), 0, 0) - _animation->frameOffset;
    }
    else
    {
        unsigned frameIndicesOffset = 0;
        auto& frameIndices          = _data->frameIndices;
        const auto totalFrameCount  = _animation->frameCount + 1;  // One more frame than animation.
        frameIndicesOffset          = frameIndices.size();
        frameIndices.resize(frameIndicesOffset + totalFrameCount);
        timeline->frameIndicesOffset = frameIndicesOffset;

        for (size_t i = 0, iK = 0, frameStart = 0, frameCount = 0; i < totalFrameCount; ++i)
        {
            if (frameStart + frameCount <= i && iK < keyFrameCount)
            {
                const auto rawFrame = rawFrames.at(iK).value_unsafe();
                frameStart          = i;
                frameCount          = _getNumber(rawFrame, DURATION, (unsigned)1);
                if (iK == keyFrameCount - 1)
                {
                    frameCount = _animation->frameCount - frameStart;
                }

                _timelineArray[timeline->offset + (unsigned)BinaryOffset::TimelineFrameOffset + iK] =
                    frameParser(rawFrame, frameStart, frameCount) - _animation->frameOffset;
                iK++;
            }

            frameIndices[frameIndicesOffset + i] = iK - 1;
        }
    }

    _timeline = nullptr;

    return timeline;
}

void JSONDataParser::_parseBoneTimeline(const simdjson::dom::element& rawData)
{
    const auto bone = _armature->getBone(_getString(rawData, NAME, ""));
    if (bone == nullptr)
    {
        return;
    }

    _bone = bone;
    _slot = _armature->getSlot(_bone->name);

    if (_hasMember(rawData, TRANSLATE_FRAME))
    {
        const auto timeline =
            _parseTimeline(rawData, TRANSLATE_FRAME, TimelineType::BoneTranslate, false, true, 2,
                           std::bind(&JSONDataParser::_parseBoneTranslateFrame, this, std::placeholders::_1,
                                     std::placeholders::_2, std::placeholders::_3));
        if (timeline != nullptr)
        {
            _animation->addBoneTimeline(bone, timeline);
        }
    }

    if (_hasMember(rawData, ROTATE_FRAME))
    {
        const auto timeline =
            _parseTimeline(rawData, ROTATE_FRAME, TimelineType::BoneRotate, false, true, 2,
                           std::bind(&JSONDataParser::_parseBoneRotateFrame, this, std::placeholders::_1,
                                     std::placeholders::_2, std::placeholders::_3));
        if (timeline != nullptr)
        {
            _animation->addBoneTimeline(bone, timeline);
        }
    }

    if (_hasMember(rawData, SCALE_FRAME))
    {
        const auto timeline =
            _parseTimeline(rawData, SCALE_FRAME, TimelineType::BoneScale, false, true, 2,
                           std::bind(&JSONDataParser::_parseBoneScaleFrame, this, std::placeholders::_1,
                                     std::placeholders::_2, std::placeholders::_3));
        if (timeline != nullptr)
        {
            _animation->addBoneTimeline(bone, timeline);
        }
    }

    if (_hasMember(rawData, FRAME))
    {
        const auto timeline = _parseTimeline(rawData, FRAME, TimelineType::BoneAll, false, true, 6,
                                             std::bind(&JSONDataParser::_parseBoneAllFrame, this, std::placeholders::_1,
                                                       std::placeholders::_2, std::placeholders::_3));
        if (timeline != nullptr)
        {
            _animation->addBoneTimeline(bone, timeline);
        }
    }

    _bone = nullptr;
    _slot = nullptr;
}

void JSONDataParser::_parseSlotTimeline(const simdjson::dom::element& rawData)
{
    const auto slot = _armature->getSlot(_getString(rawData, NAME, ""));
    if (slot == nullptr)
    {
        return;
    }

    TimelineData* displayTimeline = nullptr;
    TimelineData* colorTimeline   = nullptr;
    _slot                         = slot;

    if (_hasMember(rawData, DISPLAY_FRAME))
    {
        displayTimeline = _parseTimeline(rawData, DISPLAY_FRAME, TimelineType::SlotDisplay, false, false, 0,
                                         std::bind(&JSONDataParser::_parseSlotDisplayFrame, this, std::placeholders::_1,
                                                   std::placeholders::_2, std::placeholders::_3));
    }
    else
    {
        displayTimeline = _parseTimeline(rawData, FRAME, TimelineType::SlotDisplay, false, false, 0,
                                         std::bind(&JSONDataParser::_parseSlotDisplayFrame, this, std::placeholders::_1,
                                                   std::placeholders::_2, std::placeholders::_3));
    }

    if (_hasMember(rawData, COLOR_FRAME))
    {
        colorTimeline = _parseTimeline(rawData, COLOR_FRAME, TimelineType::SlotColor, true, false, 1,
                                       std::bind(&JSONDataParser::_parseSlotColorFrame, this, std::placeholders::_1,
                                                 std::placeholders::_2, std::placeholders::_3));
    }
    else
    {
        colorTimeline = _parseTimeline(rawData, FRAME, TimelineType::SlotColor, true, false, 1,
                                       std::bind(&JSONDataParser::_parseSlotColorFrame, this, std::placeholders::_1,
                                                 std::placeholders::_2, std::placeholders::_3));
    }

    if (displayTimeline != nullptr)
    {
        _animation->addSlotTimeline(slot, displayTimeline);
    }

    if (colorTimeline != nullptr)
    {
        _animation->addSlotTimeline(slot, colorTimeline);
    }

    _slot = nullptr;
}

unsigned JSONDataParser::_parseFrame(const simdjson::dom::element& rawData, unsigned frameStart, unsigned frameCount)
{
    const auto frameOffset = _frameArray.size();
    _frameArray.resize(_frameArray.size() + 1);
    _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition] = frameStart;

    return frameOffset;
}

unsigned JSONDataParser::_parseTweenFrame(const simdjson::dom::element& rawData,
                                          unsigned frameStart,
                                          unsigned frameCount)
{
    const auto frameOffset = _parseFrame(rawData, frameStart, frameCount);

    if (frameCount > 0)
    {
        simdjson::dom::element rawCurve;
        if (rawData[CURVE].get(rawCurve) == simdjson::SUCCESS)
        {
            const auto sampleCount = frameCount + 1;
            _helpArray.resize(sampleCount);
            _samplingEasingCurve(rawCurve, _helpArray);
            _frameArray.resize(_frameArray.size() + 1 + 1 + _helpArray.size());
            _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int)TweenType::Curve;
            _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenEasingOrCurveSampleCount] = sampleCount;
            for (size_t i = 0; i < sampleCount; ++i)
            {
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameCurveSamples + i] = _helpArray[i] * 10000.0f;
            }
        }
        else
        {
            const auto noTween = -2.0f;
            auto tweenEasing   = noTween;
            if (_hasMember(rawData, TWEEN_EASING))
            {
                tweenEasing = _getNumber(rawData, TWEEN_EASING, noTween);
            }

            if (tweenEasing == noTween)
            {
                _frameArray.resize(_frameArray.size() + 1);
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int16_t)TweenType::None;
            }
            else if (tweenEasing == 0.0f)
            {
                _frameArray.resize(_frameArray.size() + 1);
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int16_t)TweenType::Line;
            }
            else if (tweenEasing < 0.0f)
            {
                _frameArray.resize(_frameArray.size() + 1 + 1);
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int16_t)TweenType::QuadIn;
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenEasingOrCurveSampleCount] =
                    -tweenEasing * 100.0f;
            }
            else if (tweenEasing <= 1.0f)
            {
                _frameArray.resize(_frameArray.size() + 1 + 1);
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int16_t)TweenType::QuadOut;
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenEasingOrCurveSampleCount] =
                    tweenEasing * 100.0f;
            }
            else
            {
                _frameArray.resize(_frameArray.size() + 1 + 1);
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int16_t)TweenType::QuadInOut;
                _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenEasingOrCurveSampleCount] =
                    tweenEasing * 100.0f - 100.0f;
            }
        }
    }
    else
    {
        _frameArray.resize(_frameArray.size() + 1);
        _frameArray[frameOffset + (unsigned)BinaryOffset::FrameTweenType] = (int16_t)TweenType::None;
    }

    return frameOffset;
}

unsigned JSONDataParser::_parseActionFrame(const ActionFrame& frame, unsigned frameStart, unsigned frameCount)
{
    const auto frameOffset = _frameArray.size();
    const auto actionCount = frame.actions.size();
    _frameArray.resize(_frameArray.size() + 1 + 1 + actionCount);
    _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition]     = frameStart;
    _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition + 1] = actionCount;  // Action count.

    for (size_t i = 0; i < actionCount; ++i)  // Action offsets.
    {
        _frameArray[frameOffset + (unsigned)BinaryOffset::FramePosition + 2 + i] = frame.actions[i];
    }

    return frameOffset;
}

unsigned JSONDataParser::_parseZOrderFrame(const simdjson::dom::element& rawData,
                                           unsigned frameStart,
                                           unsigned frameCount)
{
    const auto frameOffset = _parseFrame(rawData, frameStart, frameCount);

    simdjson::dom::array rawZOrder;
    if (rawData[Z_ORDER].get_array().get(rawZOrder) == simdjson::SUCCESS)
    {
        if (rawZOrder.size() > 0)
        {
            const auto slotCount = _armature->sortedSlots.size();
            std::vector<int> unchanged;
            std::vector<int> zOrders;
            unchanged.resize(slotCount - rawZOrder.size() / 2);
            zOrders.resize(slotCount);

            for (size_t i = 0; i < unchanged.size(); ++i)
            {
                unchanged[i] = 0;
            }

            for (size_t i = 0; i < slotCount; ++i)
            {
                zOrders[i] = -1;
            }

            unsigned originalIndex  = 0;
            unsigned unchangedIndex = 0;
            for (size_t i = 0, l = rawZOrder.size(); i < l; i += 2)
            {
                const auto slotIndex    = _getInt(rawZOrder.at(i).value_unsafe());
                const auto zOrderOffset = _getInt(rawZOrder.at(i + 1).value_unsafe());
                while (originalIndex != (unsigned)slotIndex)
                {
                    unchanged[unchangedIndex++] = originalIndex++;
                }

                unsigned index = originalIndex + zOrderOffset;
                zOrders[index] = originalIndex++;
            }

            while (originalIndex < slotCount)
            {
                unchanged[unchangedIndex++] = originalIndex++;
            }

            _frameArray.resize(_frameArray.size() + 1 + slotCount);
            _frameArray[frameOffset + 1] = slotCount;

            int i = slotCount;
            while (i--)
            {
                if (zOrders[i] == -1)
                {
                    _frameArray[frameOffset + 2 + i] = unchanged[--unchangedIndex];
                }
                else
                {
                    _frameArray[frameOffset + 2 + i] = zOrders[i];
                }
            }

            return frameOffset;
        }
    }

    _frameArray.resize(_frameArray.size() + 1);
    _frameArray[frameOffset + 1] = 0;

    return frameOffset;
}

unsigned JSONDataParser::_parseBoneAllFrame(const simdjson::dom::element& rawData,
                                            unsigned frameStart,
                                            unsigned frameCount)
{
    _helpTransform.identity();
    simdjson::dom::element rawTransform;
    if (rawData[TRANSFORM].get(rawTransform) == simdjson::SUCCESS)
    {
        _parseTransform(rawTransform, _helpTransform, 1.0f);
    }

    // Modify rotation.
    auto rotation = _helpTransform.rotation;
    if (frameStart != 0)
    {
        if (_prevClockwise == 0)
        {
            rotation = _prevRotation + Transform::normalizeRadian(rotation - _prevRotation);
        }
        else
        {
            if (_prevClockwise > 0 ? rotation >= _prevRotation : rotation <= _prevRotation)
            {
                _prevClockwise = _prevClockwise > 0 ? _prevClockwise - 1 : _prevClockwise + 1;
            }

            rotation = _prevRotation + rotation - _prevRotation + Transform::PI_D * _prevClockwise;
        }
    }

    _prevClockwise = _getNumber(rawData, TWEEN_ROTATE, 0.0f);
    _prevRotation  = rotation;
    //
    const auto frameOffset = _parseTweenFrame(rawData, frameStart, frameCount);
    auto frameFloatOffset  = _frameFloatArray.size();
    _frameFloatArray.resize(_frameFloatArray.size() + 6);
    _frameFloatArray[frameFloatOffset++] = _helpTransform.x;
    _frameFloatArray[frameFloatOffset++] = _helpTransform.y;
    _frameFloatArray[frameFloatOffset++] = rotation;
    _frameFloatArray[frameFloatOffset++] = _helpTransform.skew;
    _frameFloatArray[frameFloatOffset++] = _helpTransform.scaleX;
    _frameFloatArray[frameFloatOffset++] = _helpTransform.scaleY;
    _parseActionDataInFrame(rawData, frameStart, _bone, _slot);

    return frameOffset;
}

unsigned JSONDataParser::_parseBoneTranslateFrame(const simdjson::dom::element& rawData,
                                                  unsigned frameStart,
                                                  unsigned frameCount)
{
    const auto frameOffset = _parseTweenFrame(rawData, frameStart, frameCount);
    auto frameFloatOffset  = _frameFloatArray.size();
    _frameFloatArray.resize(_frameFloatArray.size() + 2);
    _frameFloatArray[frameFloatOffset++] = _getNumber(rawData, X, 0.0f);
    _frameFloatArray[frameFloatOffset++] = _getNumber(rawData, Y, 0.0f);

    return frameOffset;
}

unsigned JSONDataParser::_parseBoneRotateFrame(const simdjson::dom::element& rawData,
                                               unsigned frameStart,
                                               unsigned frameCount)
{
    // Modify rotation.
    auto rotation = _getNumber(rawData, ROTATE, 0.0f) * Transform::DEG_RAD;
    if (frameStart != 0)
    {
        if (_prevClockwise == 0)
        {
            rotation = _prevRotation + Transform::normalizeRadian(rotation - _prevRotation);
        }
        else
        {
            if (_prevClockwise > 0 ? rotation >= _prevRotation : rotation <= _prevRotation)
            {
                _prevClockwise = _prevClockwise > 0 ? _prevClockwise - 1 : _prevClockwise + 1;
            }

            rotation = _prevRotation + rotation - _prevRotation + Transform::PI_D * _prevClockwise;
        }
    }

    _prevClockwise = _getNumber(rawData, CLOCK_WISE, 0.0f);
    _prevRotation  = rotation;
    //
    const auto frameOffset = _parseTweenFrame(rawData, frameStart, frameCount);
    auto frameFloatOffset  = _frameFloatArray.size();
    _frameFloatArray.resize(_frameFloatArray.size() + 2);
    _frameFloatArray[frameFloatOffset++] = rotation;
    _frameFloatArray[frameFloatOffset++] = _getNumber(rawData, SKEW, 0.0f) * Transform::DEG_RAD;

    return frameOffset;
}

unsigned JSONDataParser::_parseBoneScaleFrame(const simdjson::dom::element& rawData,
                                              unsigned frameStart,
                                              unsigned frameCount)
{
    const auto frameOffset = _parseTweenFrame(rawData, frameStart, frameCount);

    auto frameFloatOffset = _frameFloatArray.size();
    _frameFloatArray.resize(_frameFloatArray.size() + 2);
    _frameFloatArray[frameFloatOffset++] = _getNumber(rawData, X, 1.0f);
    _frameFloatArray[frameFloatOffset++] = _getNumber(rawData, Y, 1.0f);

    return frameOffset;
}

unsigned JSONDataParser::_parseSlotDisplayFrame(const simdjson::dom::element& rawData,
                                                unsigned frameStart,
                                                unsigned frameCount)
{
    const auto frameOffset = _parseFrame(rawData, frameStart, frameCount);

    _frameArray.resize(_frameArray.size() + 1);

    if (_hasMember(rawData, VALUE))
    {
        _frameArray[frameOffset + 1] = _getNumber(rawData, VALUE, 0);
    }
    else
    {
        _frameArray[frameOffset + 1] = _getNumber(rawData, DISPLAY_INDEX, 0);
    }

    _parseActionDataInFrame(rawData, frameStart, _slot->parent, _slot);

    return frameOffset;
}

unsigned JSONDataParser::_parseSlotColorFrame(const simdjson::dom::element& rawData,
                                              unsigned frameStart,
                                              unsigned frameCount)
{
    const auto frameOffset = _parseTweenFrame(rawData, frameStart, frameCount);
    auto colorOffset       = -1;

    simdjson::dom::element rawColor;
    if (rawData[VALUE].get(rawColor) == simdjson::SUCCESS || rawData[COLOR].get(rawColor) == simdjson::SUCCESS)
    {
        if (_hasMember(rawColor, ALPHA_MULTIPLIER) || _hasMember(rawColor, RED_MULTIPLIER) ||
            _hasMember(rawColor, GREEN_MULTIPLIER) || _hasMember(rawColor, BLUE_MULTIPLIER) ||
            _hasMember(rawColor, ALPHA_OFFSET) || _hasMember(rawColor, RED_OFFSET) ||
            _hasMember(rawColor, GREEN_OFFSET) || _hasMember(rawColor, BLUE_OFFSET))
        {
            _parseColorTransform(rawColor, _helpColorTransform);
            colorOffset = _intArray.size();
            _intArray.resize(_intArray.size() + 8);
            _intArray[colorOffset++] = _helpColorTransform.alphaMultiplier * 100;
            _intArray[colorOffset++] = _helpColorTransform.redMultiplier * 100;
            _intArray[colorOffset++] = _helpColorTransform.greenMultiplier * 100;
            _intArray[colorOffset++] = _helpColorTransform.blueMultiplier * 100;
            _intArray[colorOffset++] = _helpColorTransform.alphaOffset;
            _intArray[colorOffset++] = _helpColorTransform.redOffset;
            _intArray[colorOffset++] = _helpColorTransform.greenOffset;
            _intArray[colorOffset++] = _helpColorTransform.blueOffset;
            colorOffset -= 8;
        }
    }

    if (colorOffset < 0)
    {
        if (_defaultColorOffset < 0)
        {
            _defaultColorOffset = colorOffset = _intArray.size();
            _intArray.resize(_intArray.size() + 8);
            _intArray[colorOffset++] = 100;
            _intArray[colorOffset++] = 100;
            _intArray[colorOffset++] = 100;
            _intArray[colorOffset++] = 100;
            _intArray[colorOffset++] = 0;
            _intArray[colorOffset++] = 0;
            _intArray[colorOffset++] = 0;
            _intArray[colorOffset++] = 0;
        }

        colorOffset = _defaultColorOffset;
    }

    const auto frameIntOffset = _frameIntArray.size();
    _frameIntArray.resize(_frameIntArray.size() + 1);
    _frameIntArray[frameIntOffset] = colorOffset;

    return frameOffset;
}

unsigned JSONDataParser::_parseSlotFFDFrame(const simdjson::dom::element& rawData,
                                            unsigned frameStart,
                                            unsigned frameCount)
{
    const auto frameFloatOffset = _frameFloatArray.size();
    const auto frameOffset      = _parseTweenFrame(rawData, frameStart, frameCount);
    const auto offset           = _getNumber(rawData, OFFSET, (unsigned)0);
    const auto vertexCount      = (unsigned)_intArray[_mesh->vertices.offset + (unsigned)BinaryOffset::MeshVertexCount];
    const auto meshName         = _mesh->parent->name + "_" + _slot->name + "_" + _mesh->name;
    const auto weight           = _mesh->vertices.weight;

    auto x      = 0.0f;
    auto y      = 0.0f;
    unsigned iB = 0;
    unsigned iV = 0;
    if (weight != nullptr)
    {
        const auto rawSlotPose = _weightSlotPose[meshName].get_array().value_unsafe();

        _helpMatrixA.a  = _getFloat(rawSlotPose.at(0).value_unsafe());
        _helpMatrixA.b  = _getFloat(rawSlotPose.at(1).value_unsafe());
        _helpMatrixA.c  = _getFloat(rawSlotPose.at(2).value_unsafe());
        _helpMatrixA.d  = _getFloat(rawSlotPose.at(3).value_unsafe());
        _helpMatrixA.tx = _getFloat(rawSlotPose.at(4).value_unsafe());
        _helpMatrixA.ty = _getFloat(rawSlotPose.at(5).value_unsafe());

        _frameFloatArray.resize(_frameFloatArray.size() + weight->count * 2);
        iB = weight->offset + (unsigned)BinaryOffset::WeigthBoneIndices + weight->bones.size();
    }
    else
    {
        _frameFloatArray.resize(_frameFloatArray.size() + vertexCount * 2);
    }

    simdjson::dom::array rawVerts;
    const bool hasVerts = rawData[VERTICES].get_array().get(rawVerts) == simdjson::SUCCESS;

    for (size_t i = 0; i < vertexCount * 2; i += 2)
    {
        if (!hasVerts)  // Fill 0.
        {
            x = 0.0f;
            y = 0.0f;
        }
        else
        {
            if (i < offset || i - offset >= rawVerts.size())
            {
                x = 0.0f;
            }
            else
            {
                x = _getFloat(rawVerts.at(i - offset).value_unsafe());
            }

            if (i + 1 < offset || i + 1 - offset >= rawVerts.size())
            {
                y = 0.0f;
            }
            else
            {
                y = _getFloat(rawVerts.at(i + 1 - offset).value_unsafe());
            }
        }

        if (weight != nullptr)  // If mesh is skinned, transform point by bone bind pose.
        {
            const auto rawBonePoses        = _weightBonePoses[meshName].get_array().value_unsafe();
            const unsigned vertexBoneCount = _intArray[iB++];

            _helpMatrixA.transformPoint(x, y, _helpPoint, true);
            x = _helpPoint.x;
            y = _helpPoint.y;

            for (size_t j = 0; j < vertexBoneCount; ++j)
            {
                const auto boneIndex    = _intArray[iB++];
                const auto matrixOffset = boneIndex * 7 + 1;

                _helpMatrixB.a  = _getFloat(rawBonePoses.at(matrixOffset + 0).value_unsafe());
                _helpMatrixB.b  = _getFloat(rawBonePoses.at(matrixOffset + 1).value_unsafe());
                _helpMatrixB.c  = _getFloat(rawBonePoses.at(matrixOffset + 2).value_unsafe());
                _helpMatrixB.d  = _getFloat(rawBonePoses.at(matrixOffset + 3).value_unsafe());
                _helpMatrixB.tx = _getFloat(rawBonePoses.at(matrixOffset + 4).value_unsafe());
                _helpMatrixB.ty = _getFloat(rawBonePoses.at(matrixOffset + 5).value_unsafe());
                _helpMatrixB.invert();
                _helpMatrixB.transformPoint(x, y, _helpPoint, true);

                _frameFloatArray[frameFloatOffset + iV++] = _helpPoint.x;
                _frameFloatArray[frameFloatOffset + iV++] = _helpPoint.y;
            }
        }
        else
        {
            _frameFloatArray[frameFloatOffset + i]     = x;
            _frameFloatArray[frameFloatOffset + i + 1] = y;
        }
    }

    if (frameStart == 0)
    {
        const auto frameIntOffset = _frameIntArray.size();
        _frameIntArray.resize(_frameIntArray.size() + 1 + 1 + 1 + 1 + 1);
        _frameIntArray[frameIntOffset + (unsigned)BinaryOffset::DeformVertexOffset] = _mesh->vertices.offset;
        _frameIntArray[frameIntOffset + (unsigned)BinaryOffset::DeformCount] =
            _frameFloatArray.size() - frameFloatOffset;
        _frameIntArray[frameIntOffset + (unsigned)BinaryOffset::DeformValueCount] =
            _frameFloatArray.size() - frameFloatOffset;
        _frameIntArray[frameIntOffset + (unsigned)BinaryOffset::DeformValueOffset] = 0;
        _frameIntArray[frameIntOffset + (unsigned)BinaryOffset::DeformFloatOffset] = frameFloatOffset;
        _timelineArray[_timeline->offset + (unsigned)BinaryOffset::TimelineFrameValueCount] =
            frameIntOffset - _animation->frameIntOffset;
    }

    return frameOffset;
}

unsigned JSONDataParser::_parseIKConstraintFrame(const simdjson::dom::element& rawData,
                                                 unsigned frameStart,
                                                 unsigned frameCount)
{
    const auto frameOffset = _parseTweenFrame(rawData, frameStart, frameCount);

    auto frameIntOffset = _frameIntArray.size();
    _frameIntArray.resize(_frameIntArray.size() + 2);
    _frameIntArray[frameIntOffset++] = _getBoolean(rawData, BEND_POSITIVE, true) ? 1 : 0;
    _frameIntArray[frameIntOffset++] = round(_getNumber(rawData, WEIGHT, 1.0f) * 100.0f);

    return frameOffset;
}

const std::vector<ActionData*>& JSONDataParser::_parseActionData(const simdjson::dom::element& rawData,
                                                                 ActionType type,
                                                                 BoneData* bone,
                                                                 SlotData* slot)
{
    static std::vector<ActionData*> actions;
    actions.clear();

    if (rawData.is_string())
    {
        const auto action = BaseObject::borrowObject<ActionData>();
        action->type      = type;
        action->name      = _getElemString(rawData);
        action->bone      = bone;
        action->slot      = slot;
        actions.push_back(action);
    }
    else if (rawData.is_array())
    {
        for (const auto rawAction : rawData.get_array().value_unsafe())
        {
            const auto action = BaseObject::borrowObject<ActionData>();

            if (_hasMember(rawAction, GOTO_AND_PLAY))
            {
                action->type = ActionType::Play;
                action->name = _getString(rawAction, GOTO_AND_PLAY, "");
            }
            else
            {
                std::string_view typeSv;
                if (rawAction[TYPE].get_string().get(typeSv) == simdjson::SUCCESS)
                {
                    action->type = _getActionType(std::string{typeSv});
                }
                else
                {
                    action->type = (ActionType)_getNumber(rawAction, TYPE, (int)type);
                }

                action->name = _getString(rawAction, NAME, "");
            }

            if (_hasMember(rawAction, BONE))
            {
                const auto& boneName = _getString(rawAction, BONE, "");
                action->bone         = _armature->getBone(boneName);
            }
            else
            {
                action->bone = bone;
            }

            if (_hasMember(rawAction, SLOT))
            {
                const auto& slotName = _getString(rawAction, SLOT, "");
                action->slot         = _armature->getSlot(slotName);
            }
            else
            {
                action->slot = slot;
            }

            simdjson::dom::array rawInts;
            if (rawAction[INTS].get_array().get(rawInts) == simdjson::SUCCESS)
            {
                if (action->data == nullptr)
                {
                    action->data = BaseObject::borrowObject<UserData>();
                }

                for (const auto elem : rawInts)
                {
                    action->data->addInt(_getInt(elem));
                }
            }

            simdjson::dom::array rawFloats;
            if (rawAction[FLOATS].get_array().get(rawFloats) == simdjson::SUCCESS)
            {
                if (action->data == nullptr)
                {
                    action->data = BaseObject::borrowObject<UserData>();
                }

                for (const auto elem : rawFloats)
                {
                    action->data->addFloat(_getFloat(elem));
                }
            }

            simdjson::dom::array rawStrings;
            if (rawAction[STRINGS].get_array().get(rawStrings) == simdjson::SUCCESS)
            {
                if (action->data == nullptr)
                {
                    action->data = BaseObject::borrowObject<UserData>();
                }

                for (const auto elem : rawStrings)
                {
                    action->data->addString(_getElemString(elem));
                }
            }

            actions.push_back(action);
        }
    }

    return actions;
}

void JSONDataParser::_parseTransform(const simdjson::dom::element& rawData, Transform& transform, float scale)
{
    transform.x = _getNumber(rawData, X, 0.0f) * scale;
    transform.y = _getNumber(rawData, Y, 0.0f) * scale;

    if (_hasMember(rawData, ROTATE) || _hasMember(rawData, SKEW))
    {
        transform.rotation = Transform::normalizeRadian(_getNumber(rawData, ROTATE, 0.0f) * Transform::DEG_RAD);
        transform.skew     = Transform::normalizeRadian(_getNumber(rawData, SKEW, 0.0f) * Transform::DEG_RAD);
    }
    else if (_hasMember(rawData, SKEW_X) || _hasMember(rawData, SKEW_Y))
    {
        transform.rotation = Transform::normalizeRadian(_getNumber(rawData, SKEW_Y, 0.0f) * Transform::DEG_RAD);
        transform.skew =
            Transform::normalizeRadian(_getNumber(rawData, SKEW_X, 0.0f) * Transform::DEG_RAD) - transform.rotation;
    }

    transform.scaleX = _getNumber(rawData, SCALE_X, 1.0f);
    transform.scaleY = _getNumber(rawData, SCALE_Y, 1.0f);
}

void JSONDataParser::_parseColorTransform(const simdjson::dom::element& rawData, ColorTransform& color)
{
    color.alphaMultiplier = _getNumber(rawData, ALPHA_MULTIPLIER, (int)100) * 0.01f;
    color.redMultiplier   = _getNumber(rawData, RED_MULTIPLIER, (int)100) * 0.01f;
    color.greenMultiplier = _getNumber(rawData, GREEN_MULTIPLIER, (int)100) * 0.01f;
    color.blueMultiplier  = _getNumber(rawData, BLUE_MULTIPLIER, (int)100) * 0.01f;
    color.alphaOffset     = _getNumber(rawData, ALPHA_OFFSET, (int)0);
    color.redOffset       = _getNumber(rawData, RED_OFFSET, (int)0);
    color.greenOffset     = _getNumber(rawData, GREEN_OFFSET, (int)0);
    color.blueOffset      = _getNumber(rawData, BLUE_OFFSET, (int)0);
}

void JSONDataParser::_parseArray(const simdjson::dom::element& rawData)
{
    _intArray.clear();
    _floatArray.clear();
    _frameIntArray.clear();
    _frameFloatArray.clear();
    _frameArray.clear();
    _timelineArray.clear();
}

DragonBonesData* JSONDataParser::_parseDragonBonesData(const simdjson::dom::element& rawData, float scale)
{
    _rawTextureAtlasIndex = 0;
    _rawTextureAtlases.reset();

    const auto& version           = _getString(rawData, VERSION, "");
    const auto& compatibleVersion = _getString(rawData, COMPATIBLE_VERSION, "");

    if (indexOf(DATA_VERSIONS, version) >= 0 || indexOf(DATA_VERSIONS, compatibleVersion) >= 0)
    {
        const auto data = BaseObject::borrowObject<DragonBonesData>();
        data->version   = version;
        data->name      = _getString(rawData, NAME, "");
        data->frameRate = _getNumber(rawData, FRAME_RATE, 24);

        if (data->frameRate == 0)  // Data error.
        {
            data->frameRate = 24;
        }

        simdjson::dom::array rawArmatures;
        if (rawData[ARMATURE].get_array().get(rawArmatures) == simdjson::SUCCESS)
        {
            _data = data;
            _parseArray(rawData);

            for (const auto rawArmature : rawArmatures)
            {
                data->addArmature(_parseArmature(rawArmature, scale));
            }

            if (data->binary == nullptr)
            {
                // Align.
                if (fmod(_intArray.size(), 2) != 0)
                {
                    _intArray.push_back(0);
                }

                if (fmod(_frameIntArray.size(), 2) != 0)
                {
                    _frameIntArray.push_back(0);
                }

                if (fmod(_frameArray.size(), 2) != 0)
                {
                    _frameArray.push_back(0);
                }

                if (fmod(_timelineArray.size(), 2) != 0)
                {
                    _timelineArray.push_back(0);
                }

                const auto l1 = _intArray.size() * 2;
                const auto l2 = _floatArray.size() * 4;
                const auto l3 = _frameIntArray.size() * 2;
                const auto l4 = _frameFloatArray.size() * 4;
                const auto l5 = _frameArray.size() * 2;
                const auto l6 = _timelineArray.size() * 2;

                auto binary          = new char[l1 + l2 + l3 + l4 + l5 + l6];
                auto intArray        = (int16_t*)binary;
                auto floatArray      = (float*)(binary + l1);
                auto frameIntArray   = (int16_t*)(binary + l1 + l2);
                auto frameFloatArray = (float*)(binary + l1 + l2 + l3);
                auto frameArray      = (int16_t*)(binary + l1 + l2 + l3 + l4);
                auto timelineArray   = (uint16_t*)(binary + l1 + l2 + l3 + l4 + l5);

                for (size_t i = 0, l = _intArray.size(); i < l; ++i)
                {
                    intArray[i] = _intArray[i];
                }

                for (size_t i = 0, l = _floatArray.size(); i < l; ++i)
                {
                    floatArray[i] = _floatArray[i];
                }

                for (size_t i = 0, l = _frameIntArray.size(); i < l; ++i)
                {
                    frameIntArray[i] = _frameIntArray[i];
                }

                for (size_t i = 0, l = _frameFloatArray.size(); i < l; ++i)
                {
                    frameFloatArray[i] = _frameFloatArray[i];
                }

                for (size_t i = 0, l = _frameArray.size(); i < l; ++i)
                {
                    frameArray[i] = _frameArray[i];
                }

                for (size_t i = 0, l = _timelineArray.size(); i < l; ++i)
                {
                    timelineArray[i] = _timelineArray[i];
                }

                data->binary          = binary;
                data->intArray        = intArray;
                data->floatArray      = floatArray;
                data->frameIntArray   = frameIntArray;
                data->frameFloatArray = frameFloatArray;
                data->frameArray      = frameArray;
                data->timelineArray   = timelineArray;
            }

            _defaultColorOffset = -1;
            _data               = nullptr;
        }

        simdjson::dom::element texAtlas;
        if (rawData[TEXTURE_ATLAS].get(texAtlas) == simdjson::SUCCESS)
        {
            _rawTextureAtlases = texAtlas;
        }

        return data;
    }
    else
    {
        DRAGONBONES_ASSERT(false, "Nonsupport data version: " + version + "\n" +
                                      "Please convert DragonBones data to support version.\n" +
                                      "Read more: https://github.com/DragonBones/Tools/");
    }

    return nullptr;
}

void JSONDataParser::_parseTextureAtlasData(const simdjson::dom::element& rawData,
                                            TextureAtlasData& textureAtlasData,
                                            float scale)
{
    textureAtlasData.format    = _getTextureFormat(_getString(rawData, FORMAT, ""));
    textureAtlasData.width     = _getNumber(rawData, WIDTH, (unsigned)0);
    textureAtlasData.height    = _getNumber(rawData, HEIGHT, (unsigned)0);
    textureAtlasData.scale     = scale == 1.0f ? 1.0f / _getNumber(rawData, SCALE, 1.0f) : scale;
    textureAtlasData.name      = _getString(rawData, NAME, "");
    textureAtlasData.imagePath = _getString(rawData, IMAGE_PATH, "");

    simdjson::dom::array rawTextures;
    if (rawData[SUB_TEXTURE].get_array().get(rawTextures) == simdjson::SUCCESS)
    {
        for (const auto rawTexture : rawTextures)
        {
            const auto textureData     = textureAtlasData.createTexture();
            textureData->rotated       = _getBoolean(rawTexture, ROTATED, false);
            textureData->name          = _getString(rawTexture, NAME, "");
            textureData->region.x      = _getNumber(rawTexture, X, 0.0f);
            textureData->region.y      = _getNumber(rawTexture, Y, 0.0f);
            textureData->region.width  = _getNumber(rawTexture, WIDTH, 0.0f);
            textureData->region.height = _getNumber(rawTexture, HEIGHT, 0.0f);

            const auto frameWidth  = _getNumber(rawTexture, FRAME_WIDTH, -1.0f);
            const auto frameHeight = _getNumber(rawTexture, FRAME_HEIGHT, -1.0f);
            if (frameWidth > 0.0f && frameHeight > 0.0f)
            {
                textureData->frame         = TextureData::createRectangle();
                textureData->frame->x      = _getNumber(rawTexture, FRAME_X, 0.0f);
                textureData->frame->y      = _getNumber(rawTexture, FRAME_Y, 0.0f);
                textureData->frame->width  = frameWidth;
                textureData->frame->height = frameHeight;
            }

            textureAtlasData.addTexture(textureData);
        }
    }
}

DragonBonesData* JSONDataParser::parseDragonBonesData(const char* rawData, float scale)
{
    DRAGONBONES_ASSERT(rawData != nullptr, "");

    simdjson::padded_string padded(rawData, strlen(rawData));
    simdjson::dom::element document;
    if (_docParser.parse(padded).get(document) != simdjson::SUCCESS)
    {
        return nullptr;
    }

    return _parseDragonBonesData(document, scale);
}

bool JSONDataParser::parseTextureAtlasData(const char* rawData, TextureAtlasData& textureAtlasData, float scale)
{
    if (rawData == nullptr)
    {
        if (!_rawTextureAtlases.has_value())
        {
            return false;
        }

        simdjson::dom::array rawAtlases;
        if (_rawTextureAtlases->get_array().get(rawAtlases) != simdjson::SUCCESS || rawAtlases.size() == 0)
        {
            return false;
        }

        const auto rawTextureAtlas = rawAtlases.at(_rawTextureAtlasIndex++).value_unsafe();
        _parseTextureAtlasData(rawTextureAtlas, textureAtlasData, scale);
        if (_rawTextureAtlasIndex >= rawAtlases.size())
        {
            _rawTextureAtlasIndex = 0;
            _rawTextureAtlases.reset();
        }

        return true;
    }

    simdjson::dom::parser localParser;
    simdjson::padded_string padded(rawData, strlen(rawData));
    simdjson::dom::element document;
    if (localParser.parse(padded).get(document) == simdjson::SUCCESS)
    {
        _parseTextureAtlasData(document, textureAtlasData, scale);
    }

    return true;
}

DRAGONBONES_NAMESPACE_END
