#pragma once

#include "AutoTrace.hpp"

#include <Geode/ui/Popup.hpp>

class TracePopup : public geode::Popup {
public:
    /// The image is read in the background; the popup shows "Loading" until then.
    static TracePopup* create(RefImageNode* node);

    void show() override;
    void onClose(cocos2d::CCObject* sender) override;

protected:
    bool init(RefImageNode* node);
    void startLoading();
    geode::Label* makeRow(char const* name, float y, geode::Function<void(int)> onStep, geode::Label** nameOut = nullptr);
    void recompute();
    void onPlace();
    void clearPreview();

    geode::Ref<RefImageNode> m_node;
    std::shared_ptr<TraceImage> m_image;
    TraceSettings m_settings;
    TraceResult m_result;

    geode::Ref<cocos2d::CCDrawNode> m_preview;
    geode::Label* m_styleLabel = nullptr;
    geode::Label* m_sizeName = nullptr;
    geode::Label* m_smoothLabel = nullptr;
    geode::Label* m_modeLabel = nullptr;
    geode::Label* m_modeHint = nullptr;
    geode::Label* m_sizeLabel = nullptr;
    geode::Label* m_sensLabel = nullptr;
    geode::Label* m_countLabel = nullptr;
    CCMenuItemSpriteExtra* m_placeBtn = nullptr;
    bool m_group = true;
};
