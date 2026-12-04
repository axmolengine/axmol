#include "HitTestScene.h"

#include <array>
#include <memory>

#include "axmol/base/RefPtr.h"
#include "axmol/base/WeakPtr.h"
#include "event/EventContext.h"
#include "event/InputEvent.h"

using namespace ax;

namespace
{
GBasicTextField* addText(GComponent* parent, float x, float y, const std::string& value, float fontSize = 16)
{
    auto* text = GBasicTextField::create();
    text->setTouchable(false);
    text->setFontSize(fontSize);
    text->setColor(Color32(245, 245, 245, 255));
    text->setPosition(x, y);
    text->setText(value);
    parent->addChild(text);
    return text;
}
using Triangle = std::array<Vec2, 3>;

// Use the same bottom-up coordinates passed to DrawNode by GGraph::drawPolygon.
const Triangle kTriangle = {Vec2(10, 10), Vec2(120, 10), Vec2(16, 78)};
const Color kGeometry(0.25f, 0.9f, 0.75f, 1.0f);
const Color kWrongArea(1.0f, 0.58f, 0.23f, 1.0f);

void addOutline(DrawNode* overlay, const Triangle& vertices, const Color& color)
{
    for (size_t i = 0; i < vertices.size(); ++i)
        overlay->drawLine(vertices[i], vertices[(i + 1) % vertices.size()], color, 2);
}

void addMarker(DrawNode* overlay, const Vec2& point, const Color& color)
{
    overlay->drawLine(point - Vec2(5, 0), point + Vec2(5, 0), color, 2);
    overlay->drawLine(point - Vec2(0, 5), point + Vec2(0, 5), color, 2);
}

GComponent* addPanel(GRoot* root, float x, float y, float width, float height)
{
    auto* panel = GComponent::create();
    panel->setPosition(x, y);
    panel->setSize(width, height);
    panel->setOpaque(true);
    root->addChild(panel);
    return panel;
}

GComponent* addControl(GRoot* root, float x, float y, float width, const char* caption)
{
    auto* control = addPanel(root, x, y, width, 28);
    auto* fill = GGraph::create();
    fill->drawRect(width, 28, 0, Color::white, Color(0.20f, 0.33f, 0.40f, 1.0f));
    fill->setTouchable(false);
    control->addChild(fill);
    addText(control, 7, 4, caption);
    return control;
}

void addGraphProbe(GRoot* root, DrawNode* overlay)
{
    const float x = root->getWidth() - 266;
    auto* panel = addPanel(root, x, 112, 250, 327);
    addText(root, x, 112, "1. Decorative graph", 18);
    addText(root, x, 143, "Click A and B: expect background");
    auto* actualResult = addText(root, x, 394, "A (drawn): not tested");
    auto* displacedResult = addText(root, x, 417, "B (offset): not tested");

    auto* graph = GGraph::create();
    // No setSize(): keep the constructor's _touchDisabled state. The polygon still draws.
    graph->drawPolygon(0, kGeometry, Color(0.10f, 0.35f, 0.30f, 1.0f), kTriangle.data(),
                       static_cast<int>(kTriangle.size()));
    graph->setPosition(65, 262);
    panel->addChild(graph);

    const auto drawnWorld = [graph](const Vec2& p) { return graph->displayObject()->convertToWorldSpace(p); };
    // The PR interprets world coordinates as root coordinates. Invert that mistake to
    // mark where an actual click will be treated as inside the drawn triangle.
    const auto offsetWorld = [root, drawnWorld](const Vec2& p) { return root->worldToRoot(drawnWorld(p)); };
    Triangle drawn, displaced;
    for (size_t i = 0; i < kTriangle.size(); ++i)
    {
        drawn[i]     = overlay->convertToNodeSpace(drawnWorld(kTriangle[i]));
        displaced[i] = overlay->convertToNodeSpace(offsetWorld(kTriangle[i]));
    }
    addOutline(overlay, drawn, kGeometry);
    addOutline(overlay, displaced, kWrongArea);

    const Vec2 point(40, 35);
    const Vec2 actualMarker = root->worldToRoot(drawnWorld(point));
    const Vec2 offsetMarker = root->worldToRoot(offsetWorld(point));
    addMarker(overlay, overlay->convertToNodeSpace(drawnWorld(point)), kGeometry);
    addMarker(overlay, overlay->convertToNodeSpace(offsetWorld(point)), kWrongArea);
    addText(root, actualMarker.x + 8, actualMarker.y - 10, "A");
    addText(root, offsetMarker.x + 8, offsetMarker.y - 10, "B");

    panel->addEventListener(UIEventType::TouchBegin, [=](EventContext* context) {
        const auto* input = context->getInput();
        const auto& p     = input->getPosition();
        const bool graphHit = input->getTarget() == graph;
        const auto report   = [graphHit](GBasicTextField* text, const char* prefix) {
            text->setText(std::string(prefix) + (graphHit ? "FAIL: graph received input" : "PASS: background"));
        };
        if (p.distanceSquared(actualMarker) < 144)
            report(actualResult, "A (drawn): ");
        else if (p.distanceSquared(offsetMarker) < 144)
            report(displacedResult, "B (offset): ");
    });
}

GGraph* addHitTriangle(GComponent* owner)
{
    auto* graph = GGraph::create();
    graph->setSize(130, 90);
    graph->drawPolygon(0, kGeometry, kGeometry, kTriangle.data(), static_cast<int>(kTriangle.size()));
    graph->setVisible(false);
    owner->addChild(graph);
    owner->setHitArea(new ChildHitArea(graph));
    return graph;
}

void addPivotProbe(GRoot* root, DrawNode* overlay)
{
    auto* background = addPanel(root, 505, 505, 140, 96);
    auto* target     = addPanel(root, 505, 505, 140, 96);
    auto* graph      = addHitTriangle(target);
    auto* toggle     = addControl(root, 670, 500, 236, "Toggle anchor");
    auto* state      = addText(root, 670, 533, "Anchor: OFF");
    auto* inResult   = addText(root, 670, 555, "I (inside): not tested");
    auto* outResult  = addText(root, 670, 577, "O (outside): not tested");
    addText(root, 505, 474, "2. Pivot anchor: click I and O before/after toggling", 18);

    const auto worldPoint = [graph](const Vec2& p) { return graph->displayObject()->convertToWorldSpace(p); };
    Triangle outline;
    for (size_t i = 0; i < kTriangle.size(); ++i)
        outline[i] = overlay->convertToNodeSpace(worldPoint(kTriangle[i]));
    addOutline(overlay, outline, kGeometry);

    const Vec2 inside(30, 28);
    const Vec2 outside(90, 40);
    const auto insideMarker  = root->worldToRoot(worldPoint(inside));
    const auto outsideMarker = root->worldToRoot(worldPoint(outside));
    addMarker(overlay, overlay->convertToNodeSpace(worldPoint(inside)), kGeometry);
    addMarker(overlay, overlay->convertToNodeSpace(worldPoint(outside)), kWrongArea);
    addText(root, insideMarker.x + 8, insideMarker.y - 10, "I");
    addText(root, outsideMarker.x + 8, outsideMarker.y - 10, "O");

    const auto report = [=](EventContext* context) {
        const auto* input = context->getInput();
        const auto& p     = input->getPosition();
        const bool hit    = input->getTarget() == target;
        if (p.distanceSquared(insideMarker) < 144)
            inResult->setText(hit ? "I (inside): PASS: hit" : "I (inside): FAIL: missed");
        else if (p.distanceSquared(outsideMarker) < 144)
            outResult->setText(hit ? "O (outside): FAIL: hit" : "O (outside): PASS: missed");
    };
    target->addEventListener(UIEventType::TouchBegin, report);
    background->addEventListener(UIEventType::TouchBegin, report);
    toggle->addClickListener([=](EventContext*) {
        const bool enabled = !graph->isPivotAsAnchor();
        graph->setPivot(0.5f, 0.25f, enabled);
        // Keep the drawn vertices stationary so the original outline remains the reference.
        graph->setPosition(enabled ? graph->getWidth() * 0.5f : 0, enabled ? graph->getHeight() * 0.25f : 0);
        state->setText(enabled ? "Anchor: ON (0.50, 0.25)" : "Anchor: OFF (0.50, 0.25)");
        inResult->setText("I (inside): not tested");
        outResult->setText("O (outside): not tested");
    });
}

void addAlphaProbe(GRoot* root, GComponent* view)
{
    addText(root, 24, 490, "3. Image alpha: hover, press, release the Shape button", 16);
    auto* status = addText(root, 24, 514, "Alpha probe unavailable: no visible image in n33");
    auto* button = dynamic_cast<GButton*>(view->getChild("n33"));
    if (!button)
        return;

    GImage* image = nullptr;
    for (int i = 0; i < button->numChildren(); ++i)
    {
        auto* candidate = dynamic_cast<GImage*>(button->getChildAt(i));
        if (candidate && candidate->isVisible() && candidate->displayObject()->getParent())
        {
            image = candidate;
            break;
        }
    }
    if (!image)
        return;

    image->setAlpha(0.35f);
    const auto baseline = image->displayObject()->getDisplayedColor().a;
    const auto prefix   = fmt::format("Alpha: expect {} | ", baseline);
    status->setText(prefix + "Hover: --  Down: --  Up: --");
    const auto samples = std::make_shared<std::array<std::string, 3>>(std::array<std::string, 3>{"--", "--", "--"});
    const auto sample  = [samples, image, status, prefix, baseline](size_t index) {
        const auto current = image->displayObject()->getDisplayedColor().a;
        (*samples)[index]  = fmt::format("{} {}", current, current == baseline ? "PASS" : "FAIL");
        status->setText(prefix + fmt::format("Hover: {}  Down: {}  Up: {}", (*samples)[0], (*samples)[1], (*samples)[2]));
    };
    button->addEventListener(UIEventType::RollOver, [sample](EventContext*) { sample(0); });
    button->addEventListener(UIEventType::TouchBegin, [sample](EventContext*) { sample(1); });
    button->addEventListener(UIEventType::TouchEnd, [sample](EventContext*) { sample(2); });
}

void addLifetimeProbe(GRoot* root)
{
    const float x = root->getWidth() - 218;
    auto* control = addControl(root, x, 500, 202, "4. Check removed child");
    auto* hitStatus = addText(root, x, 533, "Detached: not tested");
    auto* bindingStatus = addText(root, x, 555, "Lifetime: not tested");
    RefPtr<GComponent> owner(GComponent::create());
    auto* graph = addHitTriangle(owner.get());
    control->addClickListener([owner, child = WeakPtr<GGraph>(graph), hitStatus, bindingStatus](EventContext*) {
        RefPtr<GGraph> alive = child.lock();
        auto* area          = dynamic_cast<ChildHitArea*>(owner->getHitArea());
        if (!alive || !area)
            return;

        owner->removeChild(alive.get());
        // Probe geometry while the detached child is alive, then inspect the binding
        // after destruction without dereferencing the child.
        const Vec2 world = alive->displayObject()->convertToWorldSpace(Vec2(30, 28));
        const bool hit   = area->hitTest(owner.get(), owner->displayObject()->convertToNodeSpace(world));
        alive.reset();
        const bool expired = child.expired();
        const bool staleBinding = expired && area->getHitChild() != nullptr;
        owner->setHitArea(nullptr);
        hitStatus->setText(hit ? "Detached: FAIL (still hit)" : "Detached: PASS (no hit)");
        if (!expired)
            bindingStatus->setText("Lifetime: still alive");
        else
            bindingStatus->setText(staleBinding ? "Lifetime: FAIL (stale ref)" : "Lifetime: PASS (expired)");
    });
}
}  // namespace

void HitTestScene::continueInit()
{
    UIPackage::addPackage("UI/HitTest");

    _view = UIPackage::createObject("HitTest", "Main")->as<GComponent>();
    _groot->addChild(_view);

    auto* overlay = DrawNode::create();
    _groot->displayObject()->addChild(overlay, 1);

    addText(_groot, 24, 460, "PR #3443 diagnostics (Pixel Hit Test unchanged)", 18);
    addGraphProbe(_groot, overlay);
    addPivotProbe(_groot, overlay);
    addAlphaProbe(_groot, _view);
    addLifetimeProbe(_groot);
}
