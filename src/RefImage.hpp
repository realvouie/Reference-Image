#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/LazySprite.hpp>

/// Everything about a level's reference image that gets saved between sessions.
/// Positions are in level units (one block = 30 units).
struct RefState {
    // The copy the mod keeps in its save folder (what actually gets loaded).
    std::string path;
    // Where the image was originally picked from (used to open the picker there).
    std::string source;
    float x = 0.f;
    float y = 0.f;
    // Level units per image pixel. 1.0 means a 30px tile in the image is one block.
    float scale = 1.f;
    float rotation = 0.f;
    int opacity = 50; // percent
    bool flipX = false;
    bool flipY = false;
    bool visible = true;
    bool onTop = false;
    // Pixel size of the last image that was loaded. Used to keep alignment when
    // the same image is re-linked or updated after editing it.
    int pixelWidth = 0;
    int pixelHeight = 0;

    matjson::Value toJson() const;
    static RefState fromJson(matjson::Value const& value);
};

/// Copies a picked image into the mod's save folder and returns the copy's
/// path. Phones often hand out temporary files that get deleted later, and on
/// desktop the original may be moved; the copy keeps the reference working.
/// Falls back to the original path if copying fails.
asp::fs::Path keepImageCopy(asp::fs::Path const& picked);

/// Lives inside the editor's object layer, so it pans and zooms with the level.
class RefImageNode : public cocos2d::CCNode {
public:
    using LoadCallback = geode::Function<void(geode::Result<>)>;

    static constexpr float MIN_SCALE = 0.01f;
    static constexpr float MAX_SCALE = 20.f;

    /// Returns the node for the given editor (or the current one), if it exists.
    static RefImageNode* get(LevelEditorLayer* editor = nullptr);
    static RefImageNode* getOrCreate(LevelEditorLayer* editor);

    /// Restores this level's saved reference image, if any.
    void loadSaved();

    /// Loads an image file. The new image replaces the current one only once it
    /// has loaded successfully. If it has the same pixel size as the previous
    /// image, the position/scale/rotation are kept; otherwise it is fitted to
    /// the current view.
    void loadImage(asp::fs::Path path, LoadCallback callback = nullptr);
    void clearImage();

    bool hasImage() const;
    bool isLoading() const;
    /// True if a path is saved for this level but the file could not be loaded.
    bool isMissing() const;
    std::string getFileName() const;

    RefState& getState();
    /// Pushes the state onto the sprite. Call after changing anything in getState().
    void applyState();
    /// Stores the state in the mod's saved values. With flush, also writes them
    /// to disk now, so a crash later in the session doesn't lose the alignment.
    void save(bool flush = false);

    void centerInView();
    void fitToView();

    LevelEditorLayer* getEditor() const;
    /// Converts a pixel position in the image (0,0 = top-left) to level
    /// coordinates, following the image's current position, scale, rotation
    /// and flips.
    cocos2d::CCPoint imagePixelToLevel(float px, float py);

    /// Moves the image by the given amount of level units (30 = one block).
    void nudge(float dx, float dy);

    // Dragging, driven by RefMoveLayer.
    bool beginDrag(cocos2d::CCTouch* touch);
    bool moveDrag(cocos2d::CCTouch* touch);
    bool endDrag(cocos2d::CCTouch* touch);

    void update(float dt) override;

protected:
    bool init(LevelEditorLayer* editor);
    cocos2d::CCRect getViewRect();

    LevelEditorLayer* m_editor = nullptr;
    geode::LazySprite* m_sprite = nullptr;
    geode::LazySprite* m_pending = nullptr;
    RefState m_state;
    std::string m_levelKey;
    bool m_missing = false;
    bool m_hiddenForPlaytest = false;

    int m_dragTouchID = -1;
    cocos2d::CCPoint m_dragStartTouch;
    cocos2d::CCPoint m_dragStartPos;
};
