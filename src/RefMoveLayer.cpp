#include "RefMoveLayer.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/ui/NineSlice.hpp>

#include <array>

using namespace geode::prelude;

namespace {
    // Nudge step sizes in level units (30 units = 1 block).
    constexpr std::array<float, 4> STEPS = {1.f, 5.f, 15.f, 30.f};
    constexpr float BAR_W = 470.f;
    constexpr float BAR_H = 64.f;

    CCMenuItemSpriteExtra* arrowButton(float rotation, bool flip, geode::Function<void(CCMenuItemSpriteExtra*)> cb) {
        auto spr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        spr->setScale(.42f);
        spr->setRotation(rotation);
        spr->setFlipX(flip);
        // Wrap so the hit area matches the rotated arrow.
        auto holder = CCSprite::create();
        holder->setContentSize({26.f, 26.f});
        spr->setPosition({13.f, 13.f});
        holder->addChild(spr);
        return CCMenuItemExt::createSpriteExtra(holder, std::move(cb));
    }

    CCMenuItemSpriteExtra* textButton(char const* text, char const* bg, float scale, geode::Function<void(CCMenuItemSpriteExtra*)> cb) {
        auto spr = ButtonSprite::create(text, "goldFont.fnt", bg, .8f);
        spr->setScale(scale);
        return CCMenuItemExt::createSpriteExtra(spr, std::move(cb));
    }
}

RefMoveLayer* RefMoveLayer::create(RefImageNode* node) {
    auto ret = new RefMoveLayer();
    if (ret->init(node)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool RefMoveLayer::init(RefImageNode* node) {
    auto win = CCDirector::get()->getWinSize();
    // Full-screen popup, so main-layer coordinates are screen coordinates.
    if (!Popup::init(win.width, win.height)) return false;

    m_node = node;
    this->setID("ref-image-move-layer"_spr);

    // See-through: no popup background, no dimming, no close button.
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    this->setOpacity(0);

    // -- control bar at the top of the screen

    float barY = win.height - BAR_H / 2.f - 6.f;
    auto barBg = NineSlice::create("square02_small.png");
    barBg->setContentSize({BAR_W, BAR_H});
    barBg->setOpacity(170);
    barBg->setPosition({win.width / 2.f, barY});
    m_mainLayer->addChild(barBg, -1);
    m_bar = barBg;

    float rowY = barY + 9.f;
    float x = win.width / 2.f - BAR_W / 2.f + 22.f;

    auto add = [&](CCNode* item, float width) {
        item->setPosition({x + width / 2.f, rowY});
        m_buttonMenu->addChild(item);
        x += width + 6.f;
    };

    // nudge arrows: left, up, down, right
    add(arrowButton(0.f, false, [this](auto) { m_node->nudge(-this->currentStep(), 0.f); this->updateLabels(); }), 26.f);
    add(arrowButton(90.f, false, [this](auto) { m_node->nudge(0.f, this->currentStep()); this->updateLabels(); }), 26.f);
    add(arrowButton(-90.f, false, [this](auto) { m_node->nudge(0.f, -this->currentStep()); this->updateLabels(); }), 26.f);
    add(arrowButton(0.f, true, [this](auto) { m_node->nudge(this->currentStep(), 0.f); this->updateLabels(); }), 26.f);

    // step size (cycles)
    auto stepBtn = textButton("Step", "GJ_button_04.png", .55f, [this](auto) {
        m_stepIndex = (m_stepIndex + 1) % STEPS.size();
        this->updateLabels();
    });
    x += 4.f;
    add(stepBtn, stepBtn->getScaledContentSize().width);
    m_stepLabel = Label::create("", "bigFont.fnt");
    m_stepLabel->setScale(.32f);
    m_stepLabel->setPosition({stepBtn->getPositionX(), rowY - 20.f});
    m_mainLayer->addChild(m_stepLabel);

    // scale
    x += 8.f;
    auto smaller = textButton("-", "GJ_button_04.png", .55f, [this](auto) {
        m_node->getState().scale /= 1.05f;
        m_node->applyState();
        this->updateLabels();
    });
    add(smaller, smaller->getScaledContentSize().width);
    auto bigger = textButton("+", "GJ_button_04.png", .55f, [this](auto) {
        m_node->getState().scale *= 1.05f;
        m_node->applyState();
        this->updateLabels();
    });
    add(bigger, bigger->getScaledContentSize().width);
    m_scaleLabel = Label::create("", "bigFont.fnt");
    m_scaleLabel->setScale(.32f);
    m_scaleLabel->setPosition({(smaller->getPositionX() + bigger->getPositionX()) / 2.f, rowY - 20.f});
    m_mainLayer->addChild(m_scaleLabel);

    // center in view
    x += 8.f;
    auto centerBtn = textButton("Center", "GJ_button_04.png", .55f, [this](auto) {
        m_node->centerInView();
        this->updateLabels();
    });
    add(centerBtn, centerBtn->getScaledContentSize().width);

    // done (right edge)
    auto doneBtn = textButton("Done", "GJ_button_01.png", .65f, [this](auto) { this->onClose(nullptr); });
    float doneW = doneBtn->getScaledContentSize().width;
    doneBtn->setPosition({win.width / 2.f + BAR_W / 2.f - 14.f - doneW / 2.f, barY});
    m_buttonMenu->addChild(doneBtn);

    // position readout
    m_posLabel = Label::create("", "bigFont.fnt");
    m_posLabel->setScale(.3f);
    m_posLabel->setOpacity(200);
    m_posLabel->setPosition({win.width / 2.f, barY - BAR_H / 2.f - 10.f});
    m_mainLayer->addChild(m_posLabel);

    auto hint = Label::create("Drag anywhere to move the image. Arrow keys nudge it (Shift = 1 block).", "bigFont.fnt");
    hint->setScale(.3f);
    hint->setOpacity(200);
    hint->setPosition({win.width / 2.f, barY - BAR_H / 2.f - 22.f});
    m_mainLayer->addChild(hint);

    this->updateLabels();
    return true;
}

void RefMoveLayer::show() {
    Popup::show();
    // FLAlertLayer fades in a dark backdrop; keep the editor fully visible.
    this->stopAllActions();
    this->setOpacity(0);
}

float RefMoveLayer::currentStep() const {
    return STEPS[m_stepIndex % STEPS.size()];
}

void RefMoveLayer::updateLabels() {
    float step = this->currentStep();
    m_stepLabel->setText(step >= 30.f ? std::string("1 block") : fmt::format("{} unit{}", step, step == 1.f ? "" : "s"));
    m_scaleLabel->setText(fmt::format("{:.2f}x", m_node->getState().scale));
    auto const& s = m_node->getState();
    m_posLabel->setText(fmt::format("X {:.2f}  Y {:.2f} blocks", s.x / 30.f, s.y / 30.f));
}

bool RefMoveLayer::touchHitsBar(CCTouch* touch) {
    auto local = m_mainLayer->convertToNodeSpace(touch->getLocation());
    return m_bar->boundingBox().containsPoint(local);
}

bool RefMoveLayer::ccTouchBegan(CCTouch* touch, CCEvent* event) {
    // Touches on the bar go to its buttons as usual.
    if (this->touchHitsBar(touch)) {
        return Popup::ccTouchBegan(touch, event);
    }
    if (!m_dragging && m_node->beginDrag(touch)) {
        m_dragging = true;
    }
    // Swallow everything else so the editor underneath doesn't react.
    return true;
}

void RefMoveLayer::ccTouchMoved(CCTouch* touch, CCEvent* event) {
    if (m_dragging) {
        if (m_node->moveDrag(touch)) this->updateLabels();
        return;
    }
    Popup::ccTouchMoved(touch, event);
}

void RefMoveLayer::ccTouchEnded(CCTouch* touch, CCEvent* event) {
    if (m_dragging) {
        if (m_node->endDrag(touch)) m_dragging = false;
        return;
    }
    Popup::ccTouchEnded(touch, event);
}

void RefMoveLayer::ccTouchCancelled(CCTouch* touch, CCEvent* event) {
    if (m_dragging) {
        if (m_node->endDrag(touch)) m_dragging = false;
        return;
    }
    Popup::ccTouchCancelled(touch, event);
}

void RefMoveLayer::keyDown(enumKeyCodes key, double timestamp) {
    float step = CCKeyboardDispatcher::get()->getShiftKeyPressed() ? 30.f : this->currentStep();
    switch (key) {
        case KEY_Left: case KEY_ArrowLeft: m_node->nudge(-step, 0.f); break;
        case KEY_Right: case KEY_ArrowRight: m_node->nudge(step, 0.f); break;
        case KEY_Up: case KEY_ArrowUp: m_node->nudge(0.f, step); break;
        case KEY_Down: case KEY_ArrowDown: m_node->nudge(0.f, -step); break;
        case KEY_Enter: this->onClose(nullptr); return;
        default: Popup::keyDown(key, timestamp); return;
    }
    this->updateLabels();
}

void RefMoveLayer::onClose(CCObject* sender) {
    m_node->save(true);
    Popup::onClose(sender);
}
