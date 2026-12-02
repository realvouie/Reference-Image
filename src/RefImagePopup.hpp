#pragma once

#include "RefImage.hpp"

#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>

class RefImagePopup : public geode::Popup {
public:
    static RefImagePopup* create(RefImageNode* node);
    void onClose(cocos2d::CCObject* sender) override;

protected:
    bool init(RefImageNode* node);

    /// A row: name, [-] [typed value] [+], unit. Returns the text input.
    geode::TextInput* makeStepper(
        char const* name, char const* unit, float y, geode::CommonFilter filter,
        geode::Function<void(int)> onStep, geode::Function<void(float)> onTyped
    );
    CCMenuItemToggler* makeToggle(char const* text, cocos2d::CCPoint pos, geode::Function<void(bool)> onChange);
    void addControl(cocos2d::CCNode* node);
    void layoutRow(std::vector<cocos2d::CCNode*> const& items, float y, float gap);

    void refresh();
    void refreshValues();
    void onImport();
    void onRemove();
    void onMove();
    void onTrace();

    geode::Ref<RefImageNode> m_node;

    geode::Label* m_fileLabel = nullptr;
    cocos2d::CCNode* m_hint = nullptr;
    CCMenuItemSpriteExtra* m_removeBtn = nullptr;
    CCMenuItemSpriteExtra* m_traceBtn = nullptr;
    std::vector<cocos2d::CCNode*> m_controlNodes;

    geode::TextInput* m_opacityInput = nullptr;
    geode::TextInput* m_scaleInput = nullptr;
    geode::TextInput* m_rotationInput = nullptr;
    geode::TextInput* m_xInput = nullptr;
    geode::TextInput* m_yInput = nullptr;
    CCMenuItemToggler* m_visibleToggle = nullptr;
    CCMenuItemToggler* m_onTopToggle = nullptr;

    bool m_importing = false;
};
