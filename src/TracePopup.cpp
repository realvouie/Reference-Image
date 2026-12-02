#include "TracePopup.hpp"

#include <Geode/binding/ButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/ui/Notification.hpp>

#include <array>
#include <thread>

#include <Geode/binding/CCMenuItemToggler.hpp>

using namespace geode::prelude;

namespace {
    constexpr float WIDTH = 340.f;
    constexpr float HEIGHT = 340.f;

    // Placing more than this at once would make the level painfully slow.
    constexpr size_t MAX_OBJECTS = 8000;
    constexpr size_t CONFIRM_OBJECTS = 2000;
    constexpr size_t MAX_PREVIEW = 20000;

    struct SizeOption { float units; char const* name; };
    constexpr std::array<SizeOption, 5> SIZES = {{
        {1.875f, "1/16 block"},
        {3.75f, "1/8 block"},
        {7.5f, "1/4 block"},
        {15.f, "1/2 block"},
        {30.f, "1 block"},
    }};

    CCMenuItemSpriteExtra* makeButton(char const* text, char const* bg, float scale, geode::Function<void(CCMenuItemSpriteExtra*)> cb) {
        auto spr = ButtonSprite::create(text, "goldFont.fnt", bg, .8f);
        spr->setScale(scale);
        return CCMenuItemExt::createSpriteExtra(spr, std::move(cb));
    }

    size_t sizeIndex(float units) {
        for (size_t i = 0; i < SIZES.size(); i++) {
            if (std::abs(SIZES[i].units - units) < 0.01f) return i;
        }
        return 2;
    }
}

TracePopup* TracePopup::create(RefImageNode* node) {
    if (!node || !node->hasImage()) return nullptr;

    auto ret = new TracePopup();
    if (ret->init(node)) {
        ret->autorelease();
        ret->startLoading();
        return ret;
    }
    delete ret;
    return nullptr;
}

void TracePopup::startLoading() {
    // Decoding a big image can take a moment; don't freeze the game for it.
    std::thread([path = m_node->getState().path, self = WeakRef(this)]() mutable {
        auto image = TraceImage::load(path);
        queueInMainThread([self = std::move(self), image = std::move(image)]() mutable {
            auto popup = self.lock();
            if (!popup) return; // closed while loading
            if (image.isErr()) {
                FLAlertLayer::create("Auto Trace", image.unwrapErr(), "OK")->show();
                popup->onClose(nullptr);
                return;
            }
            popup->m_image = std::move(image).unwrap();
            popup->recompute();
        });
    }).detach();
}

bool TracePopup::init(RefImageNode* node) {
    if (!Popup::init(WIDTH, HEIGHT)) return false;

    m_node = node;
    this->setID("auto-trace-popup"_spr);
    this->setTitle("Auto Trace");

    auto info = Label::create("Builds the image's outlines out of objects.", "bigFont.fnt");
    info->setScale(.3f);
    info->setOpacity(200);
    info->setPosition({WIDTH / 2.f, HEIGHT - 44.f});
    m_mainLayer->addChild(info);

    // style: stretched lines or squares
    m_styleLabel = this->makeRow("Style", 264.f, [this](int) {
        m_settings.style = m_settings.style == TraceStyle::Lines ? TraceStyle::Squares : TraceStyle::Lines;
        this->recompute();
    });

    // mode (cycles through the three)
    m_modeLabel = this->makeRow("Trace", 228.f, [this](int dir) {
        int m = (static_cast<int>(m_settings.mode) + dir + 3) % 3;
        m_settings.mode = static_cast<TraceMode>(m);
        this->recompute();
    });
    m_modeHint = Label::create("", "bigFont.fnt");
    m_modeHint->setScale(.25f);
    m_modeHint->setOpacity(170);
    m_modeHint->setPosition({WIDTH / 2.f + 40.f, 211.f});
    m_mainLayer->addChild(m_modeHint);

    // line width / square size
    m_sizeLabel = this->makeRow("Line width", 186.f, [this](int dir) {
        int i = static_cast<int>(sizeIndex(m_settings.objectSize)) + dir;
        i = std::clamp(i, 0, static_cast<int>(SIZES.size()) - 1);
        m_settings.objectSize = SIZES[i].units;
        this->recompute();
    }, &m_sizeName);

    // sensitivity
    m_sensLabel = this->makeRow("Sensitivity", 154.f, [this](int dir) {
        m_settings.sensitivity = std::clamp(m_settings.sensitivity + dir, 1, 10);
        this->recompute();
    });

    // smoothing (lines only)
    m_smoothLabel = this->makeRow("Smoothing", 122.f, [this](int dir) {
        m_settings.smoothing = std::clamp(m_settings.smoothing + dir, 1, 10);
        this->recompute();
    });

    m_countLabel = Label::create("", "bigFont.fnt");
    m_countLabel->setPosition({WIDTH / 2.f, 62.f});

    // group toggle
    auto groupToggle = CCMenuItemExt::createTogglerWithStandardSprites(.55f, [this](CCMenuItemToggler* sender) {
        m_group = !sender->isToggled(); // called before the state flips
    });
    groupToggle->toggle(m_group);
    groupToggle->setPosition({WIDTH / 2.f - 70.f, 92.f});
    m_buttonMenu->addChild(groupToggle);
    auto groupLabel = Label::create("Put in a new group", "bigFont.fnt");
    groupLabel->setScale(.35f);
    groupLabel->setAnchorPoint({0.f, .5f});
    groupLabel->setPosition({WIDTH / 2.f - 54.f, 92.f});
    m_mainLayer->addChild(groupLabel);
    m_mainLayer->addChild(m_countLabel);

    auto cancelBtn = makeButton("Cancel", "GJ_button_06.png", .7f, [this](auto) { this->onClose(nullptr); });
    m_placeBtn = makeButton("Place", "GJ_button_01.png", .7f, [this](auto) { this->onPlace(); });
    cancelBtn->setPosition({WIDTH / 2.f - 55.f, 28.f});
    m_placeBtn->setPosition({WIDTH / 2.f + 55.f, 28.f});
    m_buttonMenu->addChild(cancelBtn);
    m_buttonMenu->addChild(m_placeBtn);

    // Green squares drawn over the image show what will be placed.
    m_preview = CCDrawNode::create();
    m_preview->setID("trace-preview"_spr);
    m_node->addChild(m_preview, 100);

    this->recompute();
    return true;
}

Label* TracePopup::makeRow(char const* name, float y, geode::Function<void(int)> onStep, Label** nameOut) {
    auto label = Label::create(name, "goldFont.fnt");
    if (nameOut) *nameOut = label;
    label->setAnchorPoint({0.f, .5f});
    label->setLimitLabelWidth(110.f, .5f, .1f);
    label->setPosition({24.f, y});
    m_mainLayer->addChild(label);

    auto step = std::make_shared<geode::Function<void(int)>>(std::move(onStep));
    auto minus = makeButton("-", "GJ_button_04.png", .55f, [step](auto) { (*step)(-1); });
    auto plus = makeButton("+", "GJ_button_04.png", .55f, [step](auto) { (*step)(1); });
    minus->setPosition({160.f, y});
    plus->setPosition({300.f, y});
    m_buttonMenu->addChild(minus);
    m_buttonMenu->addChild(plus);

    auto value = Label::create("", "bigFont.fnt");
    value->setPosition({230.f, y});
    m_mainLayer->addChild(value);
    return value;
}

void TracePopup::show() {
    Popup::show();
    // Lighter backdrop so the preview behind the popup is easy to see.
    this->stopAllActions();
    this->setOpacity(60);
}

void TracePopup::recompute() {
    bool lines = m_settings.style == TraceStyle::Lines;
    m_styleLabel->setText(lines ? "Stretched lines" : "Squares");
    m_styleLabel->setLimitLabelWidth(100.f, .45f, .1f);

    switch (m_settings.mode) {
        case TraceMode::Edges:
            m_modeLabel->setText("Edges");
            m_modeHint->setText("Every edge in the image (photos, art)");
            break;
        case TraceMode::Shape:
            m_modeLabel->setText("Shapes");
            m_modeHint->setText("Only the border of solid shapes (logos)");
            break;
        case TraceMode::Strokes:
            m_modeLabel->setText("Strokes");
            m_modeHint->setText("The middle of drawn lines (sketches, line art)");
            break;
    }
    m_modeLabel->setLimitLabelWidth(100.f, .45f, .1f);

    m_sizeName->setText(lines ? "Line width" : "Square size");
    m_sizeName->setLimitLabelWidth(110.f, .5f, .1f);
    m_sizeLabel->setText(SIZES[sizeIndex(m_settings.objectSize)].name);
    m_sizeLabel->setLimitLabelWidth(100.f, .45f, .1f);
    m_sensLabel->setText(fmt::format("{}", m_settings.sensitivity));
    m_sensLabel->setScale(.45f);
    m_smoothLabel->setText(lines ? fmt::format("{}", m_settings.smoothing) : std::string("-"));
    m_smoothLabel->setScale(.45f);

    if (!m_image) {
        m_countLabel->setText("Loading image...");
        m_countLabel->setScale(.4f);
        m_countLabel->setColor({255, 255, 255});
        m_placeBtn->setEnabled(false);
        m_placeBtn->setOpacity(110);
        return;
    }
    m_result = computeTrace(*m_image, m_node, m_settings);

    size_t count = m_result.pieces.size();
    bool ok = m_result.error.empty() && count > 0 && count <= MAX_OBJECTS;
    if (!m_result.error.empty()) {
        m_countLabel->setText(m_result.error);
    } else if (count == 0) {
        m_countLabel->setText("No outlines found. Try a higher sensitivity.");
    } else if (count > MAX_OBJECTS) {
        m_countLabel->setText(fmt::format("{} objects is too many. Use a thicker line.", count));
    } else {
        m_countLabel->setText(fmt::format("{} objects", count));
    }
    m_countLabel->setLimitLabelWidth(WIDTH - 40.f, .4f, .1f);
    m_countLabel->setColor(ok ? ccColor3B{120, 255, 120} : ccColor3B{255, 140, 120});

    m_placeBtn->setEnabled(ok);
    m_placeBtn->setOpacity(ok ? 255 : 110);

    // Preview: each piece as a rotated rectangle.
    m_preview->clear();
    ccColor4F fill = {0.2f, 1.f, 0.4f, 0.8f};
    ccColor4F none = {0.f, 0.f, 0.f, 0.f};
    size_t drawn = 0;
    for (auto const& piece : m_result.pieces) {
        if (++drawn > MAX_PREVIEW) break;
        float c = std::cos(piece.angle), s = std::sin(piece.angle);
        float hw = piece.width / 2.f, hh = piece.height / 2.f;
        CCPoint verts[4];
        float sx[4] = {-1.f, 1.f, 1.f, -1.f};
        float sy[4] = {-1.f, -1.f, 1.f, 1.f};
        for (int i = 0; i < 4; i++) {
            float lx = sx[i] * hw, ly = sy[i] * hh;
            verts[i] = CCPoint(piece.center.x + lx * c - ly * s, piece.center.y + lx * s + ly * c);
        }
        m_preview->drawPolygon(verts, 4, fill, 0.f, none);
    }
}

void TracePopup::onPlace() {
    size_t count = m_result.pieces.size();
    if (count == 0 || count > MAX_OBJECTS) return;

    auto place = [popupRef = WeakRef(this)]() {
        auto popup = popupRef.lock();
        if (!popup) return;
        auto placed = placeTrace(popup->m_node, popup->m_result, popup->m_group);
        auto msg = placed.groupID > 0
            ? fmt::format("Placed {} objects in group {} (Ctrl+Z to undo)", placed.count, placed.groupID)
            : fmt::format("Placed {} objects (Ctrl+Z to undo)", placed.count);
        Notification::create(msg, NotificationIcon::Success)->show();
        popup->onClose(nullptr);
    };

    if (count < CONFIRM_OBJECTS) {
        place();
        return;
    }
    auto shared = std::make_shared<decltype(place)>(std::move(place));
    createQuickPopup(
        "Auto Trace",
        fmt::format("This will place <cy>{}</c> objects. Continue?", count),
        "Cancel", "Place",
        [shared](FLAlertLayer*, bool yes) {
            if (yes) (*shared)();
        }
    );
}

void TracePopup::clearPreview() {
    if (m_preview) {
        m_preview->removeFromParent();
        m_preview = nullptr;
    }
}

void TracePopup::onClose(CCObject* sender) {
    this->clearPreview();
    Popup::onClose(sender);
}
