#pragma once

#include "RefImage.hpp"

#include <memory>
#include <vector>

enum class TraceMode {
    // Every visible edge in the image (good for drawings and photos).
    Edges,
    // Only the border of solid shapes (good for logos and silhouettes).
    Shape,
    // The centre line of dark strokes (good for sketches and line art).
    Strokes,
};

enum class TraceStyle {
    // Stretched, rotated objects that follow the lines (like line-art tools).
    Lines,
    // One small square per outline cell (pixel-art look).
    Squares,
};

struct TraceSettings {
    TraceStyle style = TraceStyle::Lines;
    TraceMode mode = TraceMode::Edges;
    // Line width (Lines) or square size (Squares), in level units (30 = one block).
    float objectSize = 7.5f;
    // 1 (only the strongest lines) to 10 (picks up faint detail).
    int sensitivity = 5;
    // Lines only: 1 (follows every wiggle) to 10 (long, straight segments).
    int smoothing = 4;
};

/// Grayscale copy of the image, composited over white, 0 = black, 255 = white.
/// Very large images are shrunk first; `pixelScale` is how many original
/// pixels one stored pixel covers.
struct TraceImage {
    int width = 0;
    int height = 0;
    int pixelScale = 1;
    std::vector<uint8_t> luma;

    static geode::Result<std::shared_ptr<TraceImage>> load(std::string const& path);
};

/// One object to place: a rectangle in level space.
struct TracePiece {
    cocos2d::CCPoint center;
    float width = 0.f;   // along the line
    float height = 0.f;  // line thickness
    float angle = 0.f;   // radians, counter-clockwise
};

struct TraceResult {
    std::vector<TracePiece> pieces;
    // Set if tracing at this detail level would need an unreasonable grid.
    std::string error;
};

TraceResult computeTrace(TraceImage const& image, RefImageNode* node, TraceSettings const& settings);

struct PlaceResult {
    size_t count = 0;
    int groupID = 0; // 0 if not grouped
};

/// Places the pieces in the level as one undo step and selects them. With
/// `group`, they all go into a new, unused group ID so they're easy to
/// re-select later.
PlaceResult placeTrace(RefImageNode* node, TraceResult const& trace, bool group);
