#include "RefImagePopup.hpp"
#include "RefMoveLayer.hpp"
#include "TracePopup.hpp"
#include "FilePicker.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/CCMenuItemToggler.hpp>
#include <Geode/binding/FLAlertLayer.hpp>

#include <cmath>
#include <cstdlib>
#include <optional>

using namespace geode::prelude;

namespace {
    constexpr float WIDTH = 400.f;
    constexpr float HEIGHT = 300.f;

    // Stepper row columns
    constexpr float NAME_X = 30.f;
    constexpr float NAME_MAX_W = 100.f;
    constexpr float MINUS_X = 160.f;
    constexpr float INPUT_X = 222.f;
    constexpr float PLUS_X = 284.f;
    constexpr float UNIT_X = 306.f;

    constexpr float BLOCK = 30.f;

    CCMenuItemSpriteExtra* makeButton(char const* text, char const* bg, float scale, geode::Function<void(CCMenuItemSpriteExtra*)> callback) {
        auto spr = ButtonSprite::create(text, "goldFont.fnt", bg, .8f);
        spr->setScale(scale);
        return CCMenuItemExt::createSpriteExtra(spr, std::move(callback));
    }

    std::optional<float> parseFloat(std::string const& text) {
        if (text.empty()) return std::nullopt;
        char* end = nullptr;
        float value = std::strtof(text.c_str(), &end);
        if (end != text.c_str() + text.size() || !std::isfinite(value)) return std::nullopt;
        return value;
    }

    float wrapDegrees(float deg) {
        deg = std::fmod(deg, 360.f);
        if (deg > 180.f) deg -= 360.f;
        if (deg < -180.f) deg += 360.f;
        return deg;
    }

    std::string fmtNum(float v, int decimals) {
        auto s = fmt::format("{:.{}f}", v, decimals);
        // trim trailing zeros ("1.50" -> "1.5", "2.00" -> "2")
        if (s.find('.') != std::string::npos) {
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
        }
        if (s == "-0") s = "0";
        return s;
    }
}

RefImagePopup* RefImagePopup::create(RefImageNode* node) {
    auto ret = new RefImagePopup();
    if (ret->init(node)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool RefImagePopup::init(RefImageNode* node) {
    if (!Popup::init(WIDTH, HEIGHT)) return false;

    m_node = node;
    this->setID("ref-image-popup"_spr);
    this->setTitle("Reference Image");

    // -- file + import / remove

    m_fileLabel = Label::create("", "bigFont.fnt");
    m_fileLabel->setPosition({WIDTH / 2.f, HEIGHT - 48.f});
    m_mainLayer->addChild(m_fileLabel);

    auto importBtn = makeButton("Import", "GJ_button_01.png", .65f, [this](auto) { this->onImport(); });
    importBtn->setID("import-button"_spr);
    m_removeBtn = makeButton("Remove", "GJ_button_06.png", .65f, [this](auto) { this->onRemove(); });
    m_removeBtn->setID("remove-button"_spr);
    m_traceBtn = makeButton("Auto Trace", "GJ_button_02.png", .65f, [this](auto) { this->onTrace(); });
    m_traceBtn->setID("trace-button"_spr);
    m_buttonMenu->addChild(importBtn);
    m_buttonMenu->addChild(m_removeBtn);
    m_buttonMenu->addChild(m_traceBtn);
    this->layoutRow({importBtn, m_removeBtn, m_traceBtn}, HEIGHT - 78.f, 10.f);

    // -- shown when there's no image yet

    m_hint = CCNode::create();
    m_mainLayer->addChild(m_hint);
    auto hint1 = Label::create("Import a PNG or JPG to trace over.", "bigFont.fnt");
    hint1->setScale(.4f);
    hint1->setPosition({WIDTH / 2.f, 140.f});
    m_hint->addChild(hint1);
    auto hint2 = Label::create("It sits behind your level and moves with the camera.", "bigFont.fnt");
    hint2->setScale(.3f);
    hint2->setOpacity(170);
    hint2->setPosition({WIDTH / 2.f, 118.f});
    m_hint->addChild(hint2);

    // -- value rows

    m_opacityInput = this->makeStepper("Opacity", "%", 186.f, CommonFilter::Uint,
        [this](int dir) {
            auto& s = m_node->getState();
            s.opacity = std::clamp(s.opacity + dir * 10, 0, 100);
            m_node->applyState();
            this->refreshValues();
        },
        [this](float v) {
            m_node->getState().opacity = std::clamp(static_cast<int>(std::round(v)), 0, 100);
            m_node->applyState();
        }
    );

    m_scaleInput = this->makeStepper("Scale", "x", 156.f, CommonFilter::UFloat,
        [this](int dir) {
            auto& s = m_node->getState();
            s.scale = dir > 0 ? s.scale * 1.1f : s.scale / 1.1f;
            m_node->applyState();
            this->refreshValues();
        },
        [this](float v) {
            if (v <= 0.f) return;
            m_node->getState().scale = v;
            m_node->applyState();
        }
    );

    m_rotationInput = this->makeStepper("Rotation", "deg", 126.f, CommonFilter::Float,
        [this](int dir) {
            auto& s = m_node->getState();
            s.rotation = wrapDegrees(s.rotation + dir * 15.f);
            m_node->applyState();
            this->refreshValues();
        },
        [this](float v) {
            m_node->getState().rotation = wrapDegrees(v);
            m_node->applyState();
        }
    );

    // position, in blocks
    {
        float y = 96.f;
        auto name = Label::create("Position", "goldFont.fnt");
        name->setAnchorPoint({0.f, .5f});
        name->setLimitLabelWidth(NAME_MAX_W, .5f, .1f);
        name->setPosition({NAME_X, y});
        m_mainLayer->addChild(name);
        this->addControl(name);

        auto makeAxis = [&](char const* axis, float x, bool isX) {
            auto label = Label::create(axis, "bigFont.fnt");
            label->setScale(.4f);
            label->setPosition({x - 40.f, y});
            m_mainLayer->addChild(label);
            this->addControl(label);

            auto input = TextInput::create(80.f, "0", "bigFont.fnt");
            input->setScale(.75f);
            input->setPosition({x, y});
            input->setCommonFilter(CommonFilter::Float);
            input->setMaxCharCount(9);
            input->setCallback([this, isX](std::string const& text) {
                auto v = parseFloat(text);
                if (!v) return;
                auto& s = m_node->getState();
                (isX ? s.x : s.y) = *v * BLOCK;
                m_node->applyState();
            });
            m_mainLayer->addChild(input);
            this->addControl(input);
            return input;
        };
        m_xInput = makeAxis("X", 192.f, true);
        m_yInput = makeAxis("Y", 300.f, false);

        auto unit = Label::create("blocks", "bigFont.fnt");
        unit->setScale(.3f);
        unit->setAnchorPoint({0.f, .5f});
        unit->setPosition({336.f, y});
        m_mainLayer->addChild(unit);
        this->addControl(unit);
    }

    // -- toggles

    m_visibleToggle = this->makeToggle("Visible", {NAME_X + 14.f, 62.f}, [this](bool on) {
        m_node->getState().visible = on;
        m_node->applyState();
    });
    m_onTopToggle = this->makeToggle("Above objects", {190.f, 62.f}, [this](bool on) {
        m_node->getState().onTop = on;
        m_node->applyState();
    });

    // -- actions

    auto moveBtn = makeButton("Move", "GJ_button_02.png", .5f, [this](auto) { this->onMove(); });
    auto centerBtn = makeButton("Center", "GJ_button_04.png", .5f, [this](auto) {
        m_node->centerInView();
        m_node->save();
        this->refreshValues();
    });
    auto fitBtn = makeButton("Fit", "GJ_button_04.png", .5f, [this](auto) {
        m_node->fitToView();
        m_node->save();
        this->refreshValues();
    });
    auto flipXBtn = makeButton("Flip X", "GJ_button_04.png", .5f, [this](auto) {
        m_node->getState().flipX = !m_node->getState().flipX;
        m_node->applyState();
    });
    auto flipYBtn = makeButton("Flip Y", "GJ_button_04.png", .5f, [this](auto) {
        m_node->getState().flipY = !m_node->getState().flipY;
        m_node->applyState();
    });
    auto resetBtn = makeButton("Reset", "GJ_button_06.png", .5f, [this](auto) {
        auto& s = m_node->getState();
        s.rotation = 0.f;
        s.flipX = false;
        s.flipY = false;
        s.visible = true;
        s.opacity = static_cast<int>(Mod::get()->getSettingValue<int64_t>("default-opacity"));
        m_node->fitToView();
        m_node->save();
        this->refresh();
    });
    std::vector<CCNode*> actions = {moveBtn, centerBtn, fitBtn, flipXBtn, flipYBtn, resetBtn};
    for (auto btn : actions) {
        m_buttonMenu->addChild(btn);
        this->addControl(btn);
    }
    this->layoutRow(actions, 26.f, 5.f);

    this->refresh();
    return true;
}

void RefImagePopup::addControl(CCNode* node) {
    m_controlNodes.push_back(node);
}

TextInput* RefImagePopup::makeStepper(
    char const* name, char const* unit, float y, CommonFilter filter,
    geode::Function<void(int)> onStep, geode::Function<void(float)> onTyped
) {
    auto label = Label::create(name, "goldFont.fnt");
    label->setAnchorPoint({0.f, .5f});
    label->setLimitLabelWidth(NAME_MAX_W, .5f, .1f);
    label->setPosition({NAME_X, y});
    m_mainLayer->addChild(label);
    this->addControl(label);

    // Share the step callback between the two buttons.
    auto step = std::make_shared<geode::Function<void(int)>>(std::move(onStep));
    auto minus = makeButton("-", "GJ_button_04.png", .55f, [step](auto) { (*step)(-1); });
    auto plus = makeButton("+", "GJ_button_04.png", .55f, [step](auto) { (*step)(1); });
    minus->setPosition({MINUS_X, y});
    plus->setPosition({PLUS_X, y});
    m_buttonMenu->addChild(minus);
    m_buttonMenu->addChild(plus);
    this->addControl(minus);
    this->addControl(plus);

    auto input = TextInput::create(80.f, "0", "bigFont.fnt");
    input->setScale(.75f);
    input->setPosition({INPUT_X, y});
    input->setCommonFilter(filter);
    input->setMaxCharCount(7);
    input->setCallback([onTyped = std::move(onTyped)](std::string const& text) mutable {
        if (auto v = parseFloat(text)) onTyped(*v);
    });
    m_mainLayer->addChild(input);
    this->addControl(input);

    auto unitLabel = Label::create(unit, "bigFont.fnt");
    unitLabel->setScale(.35f);
    unitLabel->setAnchorPoint({0.f, .5f});
    unitLabel->setPosition({UNIT_X, y});
    m_mainLayer->addChild(unitLabel);
    this->addControl(unitLabel);

    return input;
}

CCMenuItemToggler* RefImagePopup::makeToggle(char const* text, CCPoint pos, geode::Function<void(bool)> onChange) {
    auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.6f, [onChange = std::move(onChange)](CCMenuItemToggler* sender) mutable {
        // GD calls this before flipping the state, so the new value is the opposite.
        onChange(!sender->isToggled());
    });
    toggle->setPosition(pos);
    m_buttonMenu->addChild(toggle);
    this->addControl(toggle);

    auto label = Label::create(text, "bigFont.fnt");
    label->setScale(.4f);
    label->setAnchorPoint({0.f, .5f});
    label->setPosition({pos.x + 18.f, pos.y});
    m_mainLayer->addChild(label);
    this->addControl(label);
    return toggle;
}

void RefImagePopup::layoutRow(std::vector<CCNode*> const& items, float y, float gap) {
    float total = 0.f;
    for (auto item : items) total += item->getScaledContentSize().width;
    total += gap * (items.size() > 1 ? items.size() - 1 : 0);

    float x = (WIDTH - total) / 2.f;
    for (auto item : items) {
        float w = item->getScaledContentSize().width;
        item->setPosition({x + w / 2.f, y});
        x += w + gap;
    }
}

void RefImagePopup::refresh() {
    auto& state = m_node->getState();
    bool hasImage = m_node->hasImage();
    bool missing = m_node->isMissing();

    std::string fileText;
    if (m_node->isLoading()) {
        fileText = "Loading...";
    } else if (hasImage) {
        fileText = fmt::format("{}  ({}x{})", m_node->getFileName(), state.pixelWidth, state.pixelHeight);
    } else if (missing) {
        fileText = fmt::format("Missing: {}", m_node->getFileName());
    } else {
        fileText = "No image loaded";
    }
    m_fileLabel->setText(fileText);
    m_fileLabel->setLimitLabelWidth(WIDTH - 60.f, .45f, .1f);
    m_fileLabel->setColor(missing ? ccColor3B{255, 130, 110} : ccColor3B{210, 210, 210});

    m_removeBtn->setEnabled(hasImage || missing);
    m_removeBtn->setOpacity(hasImage || missing ? 255 : 110);
    m_traceBtn->setEnabled(hasImage);
    m_traceBtn->setOpacity(hasImage ? 255 : 110);

    m_hint->setVisible(!hasImage);
    for (auto node : m_controlNodes) {
        node->setVisible(hasImage);
        if (auto item = typeinfo_cast<CCMenuItem*>(node)) item->setEnabled(hasImage);
        if (auto input = typeinfo_cast<TextInput*>(node)) input->setEnabled(hasImage);
    }

    m_visibleToggle->toggle(state.visible);
    m_onTopToggle->toggle(state.onTop);
    this->refreshValues();
}

void RefImagePopup::refreshValues() {
    auto& s = m_node->getState();
    // setString doesn't fire the input callbacks, so this can't loop.
    m_opacityInput->setString(fmt::format("{}", s.opacity));
    m_scaleInput->setString(fmtNum(s.scale, s.scale < 1.f ? 3 : 2));
    m_rotationInput->setString(fmtNum(s.rotation, 1));
    m_xInput->setString(fmtNum(s.x / BLOCK, 2));
    m_yInput->setString(fmtNum(s.y / BLOCK, 2));
}

void RefImagePopup::onImport() {
    if (m_importing) return;
    m_importing = true;

    // Start the picker in the folder of the current image, if there is one.
    std::optional<asp::fs::Path> startDir;
    auto const& state = m_node->getState();
    auto const& current = state.source.empty() ? state.path : state.source;
    if (!current.empty()) {
        asp::fs::Path currentPath{current};
        if (auto parent = currentPath.parent()) {
            startDir = asp::fs::Path(*parent);
        }
    }

    WeakRef<RefImagePopup> popupRef(this);
    WeakRef<RefImageNode> nodeRef(m_node.data());
    pickImageFile(std::move(startDir), [popupRef, nodeRef](PickImageResult result) {
        auto popup = popupRef.lock();
        if (popup) popup->m_importing = false;

        if (result.isErr()) {
            FLAlertLayer::create("Couldn't Open File", result.unwrapErr(), "OK")->show();
            return;
        }
        auto picked = std::move(result).unwrap();
        if (!picked) return; // cancelled

        // The editor may have closed while the picker was open.
        auto node = nodeRef.lock();
        if (!node || !node->getParent()) return;

        // Keep our own copy so the reference survives the original being moved
        // or (on phones) a temporary file being cleaned up.
        std::string source = picked->string();
        auto copy = keepImageCopy(*picked);
        node->loadImage(std::move(copy), [popupRef, nodeRef, source](Result<> res) {
            if (res.isOk()) {
                if (auto n = nodeRef.lock()) {
                    n->getState().source = source;
                    n->save(true);
                }
            }
            if (res.isErr()) {
                FLAlertLayer::create("Couldn't Load Image", res.unwrapErr(), "OK")->show();
            }
            if (auto popup = popupRef.lock()) popup->refresh();
        });
        if (popup) popup->refresh();
    });
}

void RefImagePopup::onRemove() {
    if (!m_node->hasImage() && !m_node->isMissing()) return;

    createQuickPopup(
        "Remove Image",
        "Remove the reference image from this level?\n<cy>The image file itself won't be deleted.</c>",
        "Cancel", "Remove",
        [popupRef = WeakRef(this)](FLAlertLayer*, bool remove) {
            if (!remove) return;
            auto popup = popupRef.lock();
            if (!popup) return;
            popup->m_node->clearImage();
            popup->refresh();
        }
    );
}

void RefImagePopup::onMove() {
    if (!m_node->hasImage()) return;

    auto& state = m_node->getState();
    if (!state.visible) {
        state.visible = true;
        m_node->applyState();
    }
    Ref<RefImageNode> node = m_node;
    this->onClose(nullptr);
    if (auto layer = RefMoveLayer::create(node)) {
        layer->show();
    }
}

void RefImagePopup::onTrace() {
    if (!m_node->hasImage()) return;
    Ref<RefImageNode> node = m_node;
    auto trace = TracePopup::create(node);
    if (!trace) return; // already showed why
    this->onClose(nullptr);
    trace->show();
}

void RefImagePopup::onClose(CCObject* sender) {
    m_node->save(true);
    Popup::onClose(sender);
}
