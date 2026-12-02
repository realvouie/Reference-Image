#pragma once

#include "RefImage.hpp"

#include <Geode/ui/Popup.hpp>

/// Full-screen, see-through layer for moving the reference image.
/// Dragging anywhere moves the image; the bar at the top has nudge arrows,
/// step size, scale buttons and Done. Arrow keys nudge too (Shift = 1 block).
///
/// It's built on Popup so it gets the same touch priority as any GD popup and
/// sits above the editor, instead of fighting other editor mods for touches.
class RefMoveLayer : public geode::Popup {
public:
    static RefMoveLayer* create(RefImageNode* node);

    void show() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void keyDown(cocos2d::enumKeyCodes key, double timestamp) override;
    void onClose(cocos2d::CCObject* sender) override;

protected:
    bool init(RefImageNode* node);
    bool touchHitsBar(cocos2d::CCTouch* touch);
    float currentStep() const;
    void updateLabels();

    geode::Ref<RefImageNode> m_node;
    cocos2d::CCNode* m_bar = nullptr;
    geode::Label* m_stepLabel = nullptr;
    geode::Label* m_scaleLabel = nullptr;
    geode::Label* m_posLabel = nullptr;
    size_t m_stepIndex = 1;
    bool m_dragging = false;
};
