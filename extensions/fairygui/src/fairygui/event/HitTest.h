#ifndef __HITTEST_H__
#define __HITTEST_H__

#include "FairyGUIMacros.h"
#include "axmol/base/WeakPtr.h"
#include "axmol/math/Vec2.h"

NS_FGUI_BEGIN

class GComponent;
class GObject;
class ByteBuffer;

class IHitTest
{
public:
    virtual ~IHitTest() {}
    virtual bool hitTest(GComponent* obj, const ax::Vec2& localPoint)
    {
        return true;
    }
};

class PixelHitTestData
{
public:
    int pixelWidth;
    float scale;
    unsigned char* pixels;
    size_t pixelsLength;

    PixelHitTestData();
    ~PixelHitTestData();

    void load(ByteBuffer* buffer);
};

class PixelHitTest : public IHitTest
{
public:
    PixelHitTest(PixelHitTestData* data, int offsetX, int offsetY);

    virtual bool hitTest(GComponent* obj, const ax::Vec2& localPoint) override;

    int offsetX;
    int offsetY;
    float scaleX;
    float scaleY;

private:
    PixelHitTestData* _data;
};

class ChildHitArea : public IHitTest
{
public:
    explicit ChildHitArea(GObject* child);

    bool hitTest(GComponent* obj, const ax::Vec2& localPoint) override;
    GObject* getHitChild() const;

private:
    ax::WeakPtr<GObject> _child;
};

NS_FGUI_END

#endif
