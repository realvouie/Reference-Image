#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/loader/SettingV3.hpp>

#include "RefImage.hpp"
#include "RefImagePopup.hpp"

using namespace geode::prelude;

class $modify(RefEditorLayer, LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) return false;

        // Bring back this level's reference image from last time.
        if (auto node = RefImageNode::getOrCreate(this)) {
            node->loadSaved();
        }
        return true;
    }
};

class $modify(RefEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;
        this->addRefButton();
        return true;
    }

    void addRefButton() {
        auto menu = this->getChildByID("settings-menu");
        if (!menu) return;

        auto spr = EditorButtonSprite::createWithSprite("ref-icon.png"_spr, 1.f, EditorBaseColor::Cyan);

        // Match the size of the vanilla buttons next to it.
        if (auto vanilla = menu->getChildByID("settings-button")) {
            float height = spr->getContentSize().height;
            if (height > 0.f) spr->setScale(vanilla->getContentSize().height / height);
        }

        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(RefEditorUI::onRefImage));
        btn->setID("ref-image-button"_spr);
        menu->addChild(btn);
        menu->updateLayout();
    }

    void onRefImage(CCObject*) {
        auto node = RefImageNode::getOrCreate(m_editorLayer);
        if (!node) return;
        if (auto popup = RefImagePopup::create(node)) {
            popup->show();
        }
    }
};

// Keyboard shortcut (rebindable in the mod settings) to show or hide the image.
$on_mod(Loaded) {
    KeybindSettingPressedEventV3(Mod::get(), "toggle-key").listen([](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat) return false;
        auto node = RefImageNode::get();
        if (!node || !node->hasImage()) return false;

        auto& state = node->getState();
        state.visible = !state.visible;
        node->applyState();
        node->save();
        Notification::create(
            state.visible ? "Reference image shown" : "Reference image hidden",
            NotificationIcon::Info, 1.f
        )->show();
        return true;
    }).leak();
}
