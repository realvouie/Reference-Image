#include "RefImage.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/ui/Notification.hpp>

#include <filesystem>

using namespace geode::prelude;

namespace {
    // Batch nodes for objects sit around z 0, so these keep the image
    // clearly behind or in front of every object layer.
    constexpr int Z_BEHIND = -10000;
    constexpr int Z_ABOVE = 10000;

    template <class T>
    T readOr(matjson::Value const& json, std::string_view key, T fallback) {
        auto res = json.get(key);
        if (res.isErr()) return fallback;
        return res.unwrap().template as<T>().unwrapOr(fallback);
    }

    std::string makeLevelKey(LevelEditorLayer* editor) {
        if (!editor || !editor->m_level) return {};
        std::string name = editor->m_level->m_levelName;
        if (name.empty()) name = "Unnamed";
        return "level:" + name;
    }

    std::string loadErrorMessage(std::string const& err) {
        if (err.find("OpenGL") != std::string::npos) {
            auto max = CCConfiguration::sharedConfiguration()->getMaxTextureSize();
            return fmt::format("{}\nThe image is probably too big. Your GPU allows up to {}x{} pixels.", err, max, max);
        }
        if (err.find("invalid image") != std::string::npos) {
            return fmt::format("{}\nTry saving the image as a PNG.", err);
        }
        return err;
    }
}

// ---------------------------------------------------------------- RefState

matjson::Value RefState::toJson() const {
    return matjson::makeObject({
        {"path", path},
        {"source", source},
        {"x", x},
        {"y", y},
        {"scale", scale},
        {"rotation", rotation},
        {"opacity", opacity},
        {"flip-x", flipX},
        {"flip-y", flipY},
        {"visible", visible},
        {"on-top", onTop},
        {"pixel-width", pixelWidth},
        {"pixel-height", pixelHeight},
    });
}

RefState RefState::fromJson(matjson::Value const& json) {
    RefState s;
    s.path = readOr<std::string>(json, "path", "");
    s.source = readOr<std::string>(json, "source", "");
    s.x = readOr<float>(json, "x", 0.f);
    s.y = readOr<float>(json, "y", 0.f);
    s.scale = readOr<float>(json, "scale", 1.f);
    s.rotation = readOr<float>(json, "rotation", 0.f);
    s.opacity = readOr<int>(json, "opacity", 50);
    s.flipX = readOr<bool>(json, "flip-x", false);
    s.flipY = readOr<bool>(json, "flip-y", false);
    s.visible = readOr<bool>(json, "visible", true);
    s.onTop = readOr<bool>(json, "on-top", false);
    s.pixelWidth = readOr<int>(json, "pixel-width", 0);
    s.pixelHeight = readOr<int>(json, "pixel-height", 0);
    return s;
}

// ---------------------------------------------------------------- image copies

namespace {
    std::filesystem::path toStd(asp::fs::Path const& p) {
        auto s = p.string();
        return std::filesystem::path(std::u8string(s.begin(), s.end()));
    }
    asp::fs::Path toAsp(std::filesystem::path const& p) {
        auto u = p.u8string();
        return asp::fs::Path{std::string(u.begin(), u.end())};
    }
}

asp::fs::Path keepImageCopy(asp::fs::Path const& picked) {
    std::error_code ec;
    auto src = toStd(picked);
    auto dir = toStd(Mod::get()->getSaveDir()) / "images";
    std::filesystem::create_directories(dir, ec);
    if (ec) return picked;
    if (src.parent_path() == dir) return picked; // already one of ours

    // Unique per original file, so re-importing the same file updates its copy
    // and two different "ref.png" files don't overwrite each other.
    auto hash = fmt::format("{:08x}", static_cast<uint32_t>(std::hash<std::string>{}(picked.string())));
    std::u8string name = src.stem().u8string();
    name += u8"_";
    for (char ch : hash) name += static_cast<char8_t>(ch);
    name += src.extension().u8string();
    auto dst = dir / name;

    std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        log::warn("Couldn't copy reference image, using the original: {}", ec.message());
        return picked;
    }
    return toAsp(dst);
}

// ---------------------------------------------------------------- RefImageNode

RefImageNode* RefImageNode::get(LevelEditorLayer* editor) {
    if (!editor) editor = LevelEditorLayer::get();
    if (!editor || !editor->m_objectLayer) return nullptr;
    return typeinfo_cast<RefImageNode*>(editor->m_objectLayer->getChildByID("ref-image"_spr));
}

RefImageNode* RefImageNode::getOrCreate(LevelEditorLayer* editor) {
    if (auto node = get(editor)) return node;
    if (!editor || !editor->m_objectLayer) return nullptr;

    auto node = new RefImageNode();
    if (!node->init(editor)) {
        delete node;
        return nullptr;
    }
    node->autorelease();
    editor->m_objectLayer->addChild(node, Z_BEHIND);
    return node;
}

bool RefImageNode::init(LevelEditorLayer* editor) {
    if (!CCNode::init()) return false;

    m_editor = editor;
    m_levelKey = makeLevelKey(editor);
    this->setID("ref-image"_spr);
    this->scheduleUpdate();
    return true;
}

void RefImageNode::loadSaved() {
    if (m_levelKey.empty() || !Mod::get()->hasSavedValue(m_levelKey)) return;

    m_state = RefState::fromJson(Mod::get()->getSavedValue<matjson::Value>(m_levelKey));
    this->applyState();
    if (m_state.path.empty()) return;

    asp::fs::Path path{m_state.path};
    if (!path.exists()) {
        m_missing = true;
        Notification::create(
            fmt::format("Reference image not found: {}", this->getFileName()),
            NotificationIcon::Warning
        )->show();
        return;
    }

    this->loadImage(std::move(path), [this](Result<> res) {
        if (res.isErr()) {
            m_missing = true;
            Notification::create(
                fmt::format("Couldn't load reference image: {}", this->getFileName()),
                NotificationIcon::Error
            )->show();
        }
    });
}

void RefImageNode::loadImage(asp::fs::Path path, LoadCallback callback) {
    if (m_pending) {
        m_pending->cancelLoad();
        m_pending->removeFromParent();
        m_pending = nullptr;
    }

    auto sprite = LazySprite::create({1.f, 1.f}, false);
    if (!sprite) {
        if (callback) callback(Err("Couldn't create the sprite"));
        return;
    }
    sprite->setAutoResize(false);
    sprite->setVisible(false);
    this->addChild(sprite);
    m_pending = sprite;

    auto pathStr = path.string();
    sprite->setLoadCallback([this, sprite, pathStr = std::move(pathStr), callback = std::move(callback)](Result<> res) mutable {
        // A newer import replaced this one while it was loading.
        if (m_pending != sprite) return;
        m_pending = nullptr;

        if (res.isErr()) {
            // The sprite is still running this callback, so remove it on the next frame.
            queueInMainThread([sprite = Ref(sprite)] {
                sprite->removeFromParent();
            });
            if (callback) callback(Err(loadErrorMessage(res.unwrapErr())));
            return;
        }

        int width = 0;
        int height = 0;
        if (auto tex = sprite->getTexture()) {
            width = static_cast<int>(tex->getPixelsWide());
            height = static_cast<int>(tex->getPixelsHigh());
        }
        // Same pixel size as before means it's the same reference (re-linked or
        // touched up), so keep the alignment the user already did.
        bool keepTransform = width > 0 && width == m_state.pixelWidth && height == m_state.pixelHeight;

        if (m_sprite) m_sprite->removeFromParent();
        m_sprite = sprite;
        m_missing = false;
        m_state.path = pathStr;
        m_state.pixelWidth = width;
        m_state.pixelHeight = height;

        if (!keepTransform) {
            m_state.rotation = 0.f;
            m_state.flipX = false;
            m_state.flipY = false;
            m_state.visible = true;
            m_state.opacity = static_cast<int>(Mod::get()->getSettingValue<int64_t>("default-opacity"));
            this->fitToView();
        }
        this->applyState();
        this->save(true);

        if (callback) callback(Ok());
    });
    sprite->loadFromFile(std::move(path), LazySprite::Format::kFmtUnKnown, true);
}

void RefImageNode::clearImage() {
    if (m_pending) {
        m_pending->cancelLoad();
        m_pending->removeFromParent();
        m_pending = nullptr;
    }
    if (m_sprite) {
        m_sprite->removeFromParent();
        m_sprite = nullptr;
    }
    m_dragTouchID = -1;
    m_missing = false;
    m_state = RefState{};
    this->applyState();
    this->save(true);
}

bool RefImageNode::hasImage() const {
    return m_sprite != nullptr;
}

bool RefImageNode::isLoading() const {
    return m_pending != nullptr;
}

bool RefImageNode::isMissing() const {
    return m_missing && !m_sprite;
}

std::string RefImageNode::getFileName() const {
    if (m_state.path.empty()) return {};
    asp::fs::Path path{m_state.path};
    if (auto name = path.filename()) return name->string();
    return m_state.path;
}

RefState& RefImageNode::getState() {
    return m_state;
}

void RefImageNode::applyState() {
    if (auto parent = this->getParent()) {
        int z = m_state.onTop ? Z_ABOVE : Z_BEHIND;
        if (this->getZOrder() != z) parent->reorderChild(this, z);
    }
    if (!m_sprite) return;

    m_state.scale = std::clamp(m_state.scale, MIN_SCALE, MAX_SCALE);
    m_state.opacity = std::clamp(m_state.opacity, 0, 100);

    // The sprite's content size is in points, which depends on the texture
    // quality setting. Convert so the saved scale is always "units per pixel".
    float pointsWide = m_sprite->getContentSize().width;
    float pixelsPerPoint = (pointsWide > 0.f && m_state.pixelWidth > 0) ? m_state.pixelWidth / pointsWide : 1.f;

    m_sprite->setPosition({m_state.x, m_state.y});
    m_sprite->setScale(m_state.scale * pixelsPerPoint);
    m_sprite->setRotation(m_state.rotation);
    m_sprite->setFlipX(m_state.flipX);
    m_sprite->setFlipY(m_state.flipY);
    m_sprite->setOpacity(static_cast<GLubyte>(m_state.opacity * 255 / 100));
    m_sprite->setVisible(m_state.visible && !m_hiddenForPlaytest);
}

void RefImageNode::save(bool flush) {
    if (m_levelKey.empty()) return;

    if (m_state.path.empty()) {
        auto& container = Mod::get()->getSaveContainer();
        if (container.contains(m_levelKey)) container.erase(m_levelKey);
    } else {
        Mod::get()->setSavedValue<matjson::Value>(m_levelKey, m_state.toJson());
    }

    if (flush) {
        if (auto res = Mod::get()->saveData(); res.isErr()) {
            log::warn("Couldn't save RefImage data: {}", res.unwrapErr());
        }
    }
}

CCRect RefImageNode::getViewRect() {
    auto winSize = CCDirector::get()->getWinSize();
    float bottom = 0.f;
    if (m_editor && m_editor->m_editorUI) {
        bottom = std::clamp(m_editor->m_editorUI->m_toolbarHeight, 0.f, winSize.height / 2.f);
    }
    auto a = this->convertToNodeSpace({0.f, bottom});
    auto b = this->convertToNodeSpace({winSize.width, winSize.height});
    return CCRect(std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y));
}

void RefImageNode::centerInView() {
    auto view = this->getViewRect();
    m_state.x = view.getMidX();
    m_state.y = view.getMidY();
    this->applyState();
}

void RefImageNode::fitToView() {
    auto view = this->getViewRect();
    if (m_state.pixelWidth > 0 && m_state.pixelHeight > 0 && view.size.width > 0.f && view.size.height > 0.f) {
        // Size of the image's bounding box at its current rotation, in pixels.
        float rad = m_state.rotation * 3.14159265f / 180.f;
        float c = std::abs(std::cos(rad)), s = std::abs(std::sin(rad));
        float boxW = m_state.pixelWidth * c + m_state.pixelHeight * s;
        float boxH = m_state.pixelWidth * s + m_state.pixelHeight * c;
        m_state.scale = std::min(view.size.width / boxW, view.size.height / boxH) * 0.9f;
    }
    m_state.x = view.getMidX();
    m_state.y = view.getMidY();
    this->applyState();
}

LevelEditorLayer* RefImageNode::getEditor() const {
    return m_editor;
}

CCPoint RefImageNode::imagePixelToLevel(float px, float py) {
    if (!m_sprite || m_state.pixelWidth <= 0 || m_state.pixelHeight <= 0) return {m_state.x, m_state.y};

    float w = static_cast<float>(m_state.pixelWidth);
    float h = static_cast<float>(m_state.pixelHeight);
    // Flips are done on the texture, not the node transform, so apply them here.
    if (m_state.flipX) px = w - px;
    if (!m_state.flipY) py = h - py; // image rows go down, cocos y goes up

    auto size = m_sprite->getContentSize();
    CCPoint local(px / w * size.width, py / h * size.height);
    // The sprite is a direct child of this node, which sits at the origin of
    // the object layer, so the sprite's parent space is level space.
    return CCPointApplyAffineTransform(local, m_sprite->nodeToParentTransform());
}

void RefImageNode::nudge(float dx, float dy) {
    if (!m_sprite) return;
    m_state.x += dx;
    m_state.y += dy;
    this->applyState();
}

bool RefImageNode::beginDrag(CCTouch* touch) {
    if (!m_sprite || m_dragTouchID != -1) return false;
    m_dragTouchID = touch->getID();
    m_dragStartTouch = this->convertToNodeSpace(touch->getLocation());
    m_dragStartPos = CCPoint(m_state.x, m_state.y);
    return true;
}

bool RefImageNode::moveDrag(CCTouch* touch) {
    if (m_dragTouchID == -1 || touch->getID() != m_dragTouchID) return false;
    auto delta = this->convertToNodeSpace(touch->getLocation()) - m_dragStartTouch;
    m_state.x = m_dragStartPos.x + delta.x;
    m_state.y = m_dragStartPos.y + delta.y;
    this->applyState();
    return true;
}

bool RefImageNode::endDrag(CCTouch* touch) {
    if (m_dragTouchID == -1 || touch->getID() != m_dragTouchID) return false;
    m_dragTouchID = -1;
    this->save();
    return true;
}

void RefImageNode::update(float) {
    bool playtesting = m_editor && m_editor->m_playbackMode != PlaybackMode::Not;
    bool hide = playtesting && Mod::get()->getSettingValue<bool>("hide-in-playtest");
    if (hide != m_hiddenForPlaytest) {
        m_hiddenForPlaytest = hide;
        if (hide) m_dragTouchID = -1;
        this->applyState();
    }
}
