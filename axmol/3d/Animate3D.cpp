/****************************************************************************
 Copyright (c) 2014-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/3d/Animate3D.h"
#include "axmol/3d/MeshRenderer.h"
#include "axmol/3d/Skeleton3D.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/base/Environment.h"
#include "axmol/base/CustomEvent.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"

namespace ax
{

std::unordered_map<Node*, Animate3D*> Animate3D::s_fadeInAnimates;
std::unordered_map<Node*, Animate3D*> Animate3D::s_fadeOutAnimates;
std::unordered_map<Node*, Animate3D*> Animate3D::s_runningAnimates;
float Animate3D::_transTime = 0.1f;

// create Animate3D using Animation.
Animate3D* Animate3D::create(Animation3D* animation)
{
    auto animate = new Animate3D();
    animate->init(animation);
    animate->autorelease();

    return animate;
}

Animate3D* Animate3D::create(Animation3D* animation, float fromTime, float duration)
{
    auto animate = new Animate3D();
    animate->init(animation, fromTime, duration);
    animate->autorelease();

    return animate;
}

Animate3D* Animate3D::createWithFrames(Animation3D* animation, int startFrame, int endFrame, float frameRate)
{
    auto animate = new Animate3D();
    animate->initWithFrames(animation, startFrame, endFrame, frameRate);
    animate->autorelease();

    return animate;
}

bool Animate3D::init(Animation3D* animation)
{
    _animation = animation;
    animation->retain();
    setDuration(animation->getDuration());
    setOriginInterval(animation->getDuration());
    setQuality(Environment::getInstance()->getAnimate3DQuality());
    return true;
}

bool Animate3D::init(Animation3D* animation, float fromTime, float duration)
{
    float fullDuration = animation->getDuration();
    if (duration > fullDuration - fromTime)
        duration = fullDuration - fromTime;

    _start = fromTime / fullDuration;
    _last  = duration / fullDuration;
    setDuration(duration);
    setOriginInterval(duration);
    _animation = animation;
    animation->retain();
    setQuality(Environment::getInstance()->getAnimate3DQuality());
    return true;
}

bool Animate3D::initWithFrames(Animation3D* animation, int startFrame, int endFrame, float frameRate)
{
    float perFrameTime = 1.f / frameRate;
    float fromTime     = startFrame * perFrameTime;
    float duration     = (endFrame - startFrame) * perFrameTime;
    _frameRate         = frameRate;
    init(animation, fromTime, duration);
    return true;
}

/** returns a clone of action */
Animate3D* Animate3D::clone() const
{
    auto animate = const_cast<Animate3D*>(this);
    auto copy    = Animate3D::create(animate->_animation);

    copy->_absSpeed    = _absSpeed;
    copy->_weight      = _weight;
    copy->_elapsed     = _elapsed;
    copy->_start       = _start;
    copy->_last        = _last;
    copy->_playReverse = _playReverse;
    copy->setDuration(animate->getDuration());
    copy->setOriginInterval(animate->getOriginInterval());
    return copy;
}

/** returns a new action that performs the exactly the reverse action */
Animate3D* Animate3D::reverse() const
{
    auto animate          = clone();
    animate->_playReverse = !animate->_playReverse;
    return animate;
}

Node* findChildByNameRecursively(Node* node, std::string_view childName)
{
    std::string_view name = node->getName();
    if (name == childName)
        return node;

    const Vector<Node*>& children = node->getChildren();
    for (const auto& child : children)
    {
        Node* findNode = findChildByNameRecursively(child, childName);
        if (findNode)
            return findNode;
    }
    return nullptr;
}

//! called before the action start. It will also set the target.
void Animate3D::startWithTarget(Node* target)
{
    bool needReMap = (_target != target);
    ActionInterval::startWithTarget(target);

    if (needReMap)
    {
        _boneCurves.clear();
        _nodeCurves.clear();

        bool hasCurve      = false;
        MeshRenderer* mesh = dynamic_cast<MeshRenderer*>(target);

        if (mesh)
        {
            if (_animation)
            {
                auto& boneCurves = _animation->getBoneCurves();
                for (const auto& iter : boneCurves)
                {
                    std::string_view boneName = iter.first;
                    auto skin                 = mesh->getSkeleton();
                    if (skin)
                    {
                        auto bone = skin->getBoneByName(boneName);
                        if (bone)
                        {
                            auto curve        = _animation->getBoneCurveByName(boneName);
                            _boneCurves[bone] = curve;
                            hasCurve          = true;
                        }
                        else
                        {
                            Node* node = nullptr;
                            if (target->getName() == boneName)
                                node = target;
                            else
                                node = findChildByNameRecursively(target, boneName);

                            if (node)
                            {
                                auto curve = _animation->getBoneCurveByName(boneName);
                                if (curve)
                                {
                                    _nodeCurves[node] = curve;
                                    hasCurve          = true;
                                }
                            }
                        }
                    }
                }
            }
        }
        else
        {
            auto& boneCurves = _animation->getBoneCurves();
            for (const auto& iter : boneCurves)
            {
                std::string_view boneName = iter.first;
                Node* node                = nullptr;
                if (target->getName() == boneName)
                    node = target;
                else
                    node = findChildByNameRecursively(target, boneName);

                if (node)
                {
                    auto curve = _animation->getBoneCurveByName(boneName);
                    if (curve)
                    {
                        _nodeCurves[node] = curve;
                        hasCurve          = true;
                    }
                }
            }
        }

        if (!hasCurve)
        {
            AXLOGW("warning: no animation found for the skeleton");
        }
    }

    auto runningAction = s_runningAnimates.find(target);
    if (runningAction != s_runningAnimates.end())
    {
        // make the running action fade out
        auto action = (*runningAction).second;
        if (action != this)
        {
            if (_transTime < 0.001f)
            {
                s_runningAnimates[target] = this;
                _state                    = Animate3D::Animate3DState::Running;
                _weight                   = 1.0f;
            }
            else
            {
                s_fadeOutAnimates[target] = action;
                action->_state            = Animate3D::Animate3DState::FadeOut;
                action->_accTransTime     = 0.0f;
                action->_weight           = 1.0f;
                action->_lastTime         = 0.f;
                s_runningAnimates.erase(target);
                s_fadeInAnimates[target] = this;
                _accTransTime            = 0.0f;
                _state                   = Animate3D::Animate3DState::FadeIn;
                _weight                  = 0.f;
                _lastTime                = 0.f;
            }
        }
    }
    else
    {
        auto it = s_fadeInAnimates.find(target);
        if (it != s_fadeInAnimates.end())
        {
            s_fadeInAnimates.erase(it);
        }
        s_runningAnimates[target] = this;
        _state                    = Animate3D::Animate3DState::Running;
        _weight                   = 1.0f;
    }
}

void Animate3D::stop()
{
    removeFromMap();

    ActionInterval::stop();
}

//! called every frame with it's delta time. DON'T override unless you know what you are doing.
void Animate3D::step(float dt)
{
    ActionInterval::step(dt);
}

bool cmpEventInfoAsc(Animate3D::Animate3DDisplayedEventInfo* info1, Animate3D::Animate3DDisplayedEventInfo* info2)
{
    return info1->frame < info2->frame;
}

bool cmpEventInfoDes(Animate3D::Animate3DDisplayedEventInfo* info1, Animate3D::Animate3DDisplayedEventInfo* info2)
{
    return info1->frame > info2->frame;
}

void Animate3D::update(float t)
{
    if (_target)
    {
        if (_state == Animate3D::Animate3DState::FadeIn && _lastTime > 0.f)
        {
            _accTransTime += (t - _lastTime) * getDuration();

            _weight = _accTransTime / _transTime;
            if (_weight >= 1.0f)
            {
                _accTransTime = _transTime;
                _weight       = 1.0f;
                _state        = Animate3D::Animate3DState::Running;
                s_fadeInAnimates.erase(_target);
                s_runningAnimates[_target] = this;
            }
        }
        else if (_state == Animate3D::Animate3DState::FadeOut && _lastTime > 0.f)
        {
            _accTransTime += (t - _lastTime) * getDuration();

            _weight = 1 - _accTransTime / _transTime;
            if (_weight <= 0.0f)
            {
                _accTransTime = _transTime;
                _weight       = 0.0f;

                s_fadeOutAnimates.erase(_target);
                _target->stopAction(this);
                return;
            }
        }
        float lastTime = _lastTime;
        _lastTime      = t;

        if (_quality != Animate3DQuality::QUALITY_NONE)
        {
            if (_weight > 0.0f)
            {
                float transDst[3], rotDst[4], scaleDst[3];
                float *trans = nullptr, *rot = nullptr, *scale = nullptr;
                if (_playReverse)
                {
                    t        = 1 - t;
                    lastTime = 1.0f - lastTime;
                }

                t        = _start + t * _last;
                lastTime = _start + lastTime * _last;

                for (const auto& it : _boneCurves)
                {
                    auto bone  = it.first;
                    auto curve = it.second;
                    if (curve->translateCurve)
                    {
                        curve->translateCurve->evaluate(
                            t, transDst, curve->translateStep ? EvaluateType::INT_STEP : _translateEvaluate);
                        trans = &transDst[0];
                    }
                    if (curve->rotCurve)
                    {
                        curve->rotCurve->evaluate(t, rotDst,
                                                  curve->rotateStep ? EvaluateType::INT_STEP : _roteEvaluate);
                        rot = &rotDst[0];
                    }
                    if (curve->scaleCurve)
                    {
                        curve->scaleCurve->evaluate(t, scaleDst,
                                                    curve->scaleStep ? EvaluateType::INT_STEP : _scaleEvaluate);
                        scale = &scaleDst[0];
                    }
                    bone->setAnimationValue(trans, rot, scale, this, _weight);
                }

                for (const auto& it : _nodeCurves)
                {
                    auto node  = it.first;
                    auto curve = it.second;
                    Mat4 transform;
                    if (curve->translateCurve)
                    {
                        curve->translateCurve->evaluate(
                            t, transDst, curve->translateStep ? EvaluateType::INT_STEP : _translateEvaluate);
                        transform.translate(transDst[0], transDst[1], transDst[2]);
                    }
                    if (curve->rotCurve)
                    {
                        curve->rotCurve->evaluate(t, rotDst,
                                                  curve->rotateStep ? EvaluateType::INT_STEP : _roteEvaluate);
                        Quat qua(rotDst[0], rotDst[1], rotDst[2], rotDst[3]);
                        transform.rotate(qua);
                    }
                    if (curve->scaleCurve)
                    {
                        curve->scaleCurve->evaluate(t, scaleDst,
                                                    curve->scaleStep ? EvaluateType::INT_STEP : _scaleEvaluate);
                        transform.scale(scaleDst[0], scaleDst[1], scaleDst[2]);
                    }
                    // The transform of the target itself belongs to the application, so it is never replaced.
                    if (_animation->isAbsoluteNodeTransforms() && node != _target)
                    {
                        if (curve->translateCurve)
                            node->setPosition3D(Vec3(transDst));
                        if (curve->rotCurve)
                            node->setRotationQuat(Quat(rotDst));
                        if (curve->scaleCurve)
                        {
                            node->setScaleX(scaleDst[0]);
                            node->setScaleY(scaleDst[1]);
                            node->setScaleZ(scaleDst[2]);
                        }
                    }
                    else
                        node->setAdditionalTransform(&transform);
                }
                if (!_keyFrameUserInfos.empty())
                {
                    float prekeyTime = lastTime * getDuration() * _frameRate;
                    float keyTime    = t * getDuration() * _frameRate;
                    std::vector<Animate3DDisplayedEventInfo*> eventInfos;
                    for (const auto& keyFrame : _keyFrameUserInfos)
                    {
                        if ((!_playReverse && keyFrame.first >= prekeyTime && keyFrame.first < keyTime) ||
                            (_playReverse && keyFrame.first >= keyTime && keyFrame.first < prekeyTime))
                        {
                            auto& frameEvent = _keyFrameEvent[keyFrame.first];
                            if (frameEvent == nullptr)
                                frameEvent = new CustomEvent(Animate3DDisplayedNotification);
                            auto eventInfo      = &_displayedEventInfo[keyFrame.first];
                            eventInfo->target   = _target;
                            eventInfo->frame    = keyFrame.first;
                            eventInfo->userInfo = &_keyFrameUserInfos[keyFrame.first];
                            eventInfos.emplace_back(eventInfo);
                            frameEvent->setUserData((void*)eventInfo);
                        }
                    }
                    std::sort(eventInfos.begin(), eventInfos.end(), _playReverse ? cmpEventInfoDes : cmpEventInfoAsc);
                    for (auto&& eventInfo : eventInfos)
                    {
                        Director::getInstance()->getEventDispatcher()->dispatchEvent(_keyFrameEvent[eventInfo->frame]);
                    }
                }
            }
        }
    }
}

float Animate3D::getSpeed() const
{
    return _playReverse ? -_absSpeed : _absSpeed;
}
void Animate3D::setSpeed(float speed)
{
    _absSpeed    = fabsf(speed);
    _playReverse = speed < 0;
    _duration    = _originInterval / _absSpeed;
}

void Animate3D::setWeight(float weight)
{
    AXASSERT(weight >= 0.0f, "invalid weight");
    _weight = fabsf(weight);
}

void Animate3D::setOriginInterval(float interval)
{
    _originInterval = interval;
}

void Animate3D::setQuality(Animate3DQuality quality)
{
    if (quality == Animate3DQuality::QUALITY_HIGH)
    {
        _translateEvaluate = EvaluateType::INT_LINEAR;
        _roteEvaluate      = EvaluateType::INT_QUAT_SLERP;
        _scaleEvaluate     = EvaluateType::INT_LINEAR;
    }
    else if (quality == Animate3DQuality::QUALITY_LOW)
    {
        _translateEvaluate = EvaluateType::INT_NEAR;
        _roteEvaluate      = EvaluateType::INT_NEAR;
        _scaleEvaluate     = EvaluateType::INT_NEAR;
    }
    _quality = quality;
}

Animate3DQuality Animate3D::getQuality() const
{
    return _quality;
}

const ValueMap* Animate3D::getKeyFrameUserInfo(int keyFrame) const
{
    auto iter = _keyFrameUserInfos.find(keyFrame);
    if (iter != _keyFrameUserInfos.end())
        return &iter->second;

    return nullptr;
}

ValueMap* Animate3D::getKeyFrameUserInfo(int keyFrame)
{
    auto iter = _keyFrameUserInfos.find(keyFrame);
    if (iter != _keyFrameUserInfos.end())
        return &iter->second;

    return nullptr;
}

void Animate3D::setKeyFrameUserInfo(int keyFrame, const ValueMap& userInfo)
{
    _keyFrameUserInfos[keyFrame] = userInfo;
}

Animate3D::Animate3D()
    : _state(Animate3D::Animate3DState::Running)
    , _animation(nullptr)
    , _absSpeed(1.f)
    , _weight(1.f)
    , _start(0.f)
    , _last(1.f)
    , _playReverse(false)
    , _accTransTime(0.0f)
    , _lastTime(0.0f)
    , _originInterval(0.0f)
    , _frameRate(30.0f)
{
    setQuality(Animate3DQuality::QUALITY_HIGH);
}
Animate3D::~Animate3D()
{
    removeFromMap();

    for (auto&& it : _keyFrameEvent)
    {
        delete it.second;
    }
    _keyFrameEvent.clear();

    AX_SAFE_RELEASE(_animation);
}

void Animate3D::removeFromMap()
{
    // remove this action from map
    if (_target)
    {
        auto it = s_fadeInAnimates.find(_target);
        if (it != s_fadeInAnimates.end() && it->second == this)
            s_fadeInAnimates.erase(it);

        it = s_fadeOutAnimates.find(_target);
        if (it != s_fadeOutAnimates.end() && it->second == this)
            s_fadeOutAnimates.erase(it);

        it = s_runningAnimates.find(_target);
        if (it != s_runningAnimates.end() && it->second == this)
            s_runningAnimates.erase(it);
    }
}

}  // namespace ax
