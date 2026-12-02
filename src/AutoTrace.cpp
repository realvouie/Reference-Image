#include "AutoTrace.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/UndoObject.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace geode::prelude;

namespace {
    constexpr size_t MAX_GRID_CELLS = 4'000'000;

    // Plain colorable square decoration (no hitbox), 30x30 units. Pixel-art
    // and line-art tools use it because it stretches cleanly in any direction.
    constexpr int SQUARE_ID = 211;
    constexpr float SQUARE_SIZE = 30.f;

    // Downsamples the image so one cell = one placed object.
    struct Grid {
        int w = 0;
        int h = 0;
        std::vector<float> v;
        float at(int x, int y) const {
            x = std::clamp(x, 0, w - 1);
            y = std::clamp(y, 0, h - 1);
            return v[static_cast<size_t>(y) * w + x];
        }
    };

    Grid downsample(TraceImage const& img, float cellPx) {
        Grid g;
        g.w = std::max(1, static_cast<int>(std::ceil(img.width / cellPx)));
        g.h = std::max(1, static_cast<int>(std::ceil(img.height / cellPx)));
        g.v.assign(static_cast<size_t>(g.w) * g.h, 0.f);
        std::vector<int> counts(g.v.size(), 0);

        for (int y = 0; y < img.height; y++) {
            int cy = std::min(g.h - 1, static_cast<int>(y / cellPx));
            for (int x = 0; x < img.width; x++) {
                int cx = std::min(g.w - 1, static_cast<int>(x / cellPx));
                size_t i = static_cast<size_t>(cy) * g.w + cx;
                g.v[i] += img.luma[static_cast<size_t>(y) * img.width + x] / 255.f;
                counts[i]++;
            }
        }
        for (size_t i = 0; i < g.v.size(); i++) {
            g.v[i] = counts[i] ? g.v[i] / counts[i] : 1.f;
        }
        return g;
    }

    // Sobel edges, thinned to one cell wide (non-maximum suppression).
    std::vector<bool> traceEdges(Grid const& g, int sensitivity) {
        size_t n = static_cast<size_t>(g.w) * g.h;
        std::vector<float> mag(n, 0.f);
        std::vector<float> ang(n, 0.f);
        float maxMag = 0.f;

        for (int y = 0; y < g.h; y++) {
            for (int x = 0; x < g.w; x++) {
                float gx =
                    -g.at(x - 1, y - 1) - 2.f * g.at(x - 1, y) - g.at(x - 1, y + 1)
                    + g.at(x + 1, y - 1) + 2.f * g.at(x + 1, y) + g.at(x + 1, y + 1);
                float gy =
                    -g.at(x - 1, y - 1) - 2.f * g.at(x, y - 1) - g.at(x + 1, y - 1)
                    + g.at(x - 1, y + 1) + 2.f * g.at(x, y + 1) + g.at(x + 1, y + 1);
                size_t i = static_cast<size_t>(y) * g.w + x;
                mag[i] = std::sqrt(gx * gx + gy * gy);
                ang[i] = std::atan2(gy, gx);
                maxMag = std::max(maxMag, mag[i]);
            }
        }

        std::vector<bool> out(n, false);
        if (maxMag <= 0.f) return out;

        // Sensitivity 1 keeps only lines at 45% of the strongest edge, 10 goes down to 4%.
        float t = (sensitivity - 1) / 9.f;
        float threshold = maxMag * (0.45f + (0.04f - 0.45f) * t);

        auto magAt = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= g.w || y >= g.h) return 0.f;
            return mag[static_cast<size_t>(y) * g.w + x];
        };

        for (int y = 0; y < g.h; y++) {
            for (int x = 0; x < g.w; x++) {
                size_t i = static_cast<size_t>(y) * g.w + x;
                float m = mag[i];
                if (m < threshold) continue;

                // Compare against the two neighbours across the edge.
                float a = ang[i];
                float deg = std::fmod(a * 180.f / 3.14159265f + 180.f, 180.f);
                int dx = 0, dy = 0;
                if (deg < 22.5f || deg >= 157.5f) { dx = 1; dy = 0; }
                else if (deg < 67.5f) { dx = 1; dy = 1; }
                else if (deg < 112.5f) { dx = 0; dy = 1; }
                else { dx = -1; dy = 1; }

                if (m > magAt(x + dx, y + dy) && m >= magAt(x - dx, y - dy)) {
                    out[i] = true;
                }
            }
        }
        return out;
    }

    // Dark/light split (Otsu's method), shifted by sensitivity.
    std::vector<bool> solidMask(Grid const& g, int sensitivity) {
        int hist[256] = {};
        for (float v : g.v) hist[std::clamp(static_cast<int>(v * 255.f), 0, 255)]++;
        size_t total = g.v.size();
        double sumAll = 0;
        for (int i = 0; i < 256; i++) sumAll += static_cast<double>(i) * hist[i];

        double sumB = 0, best = -1;
        size_t wB = 0;
        int otsu = 128;
        for (int i = 0; i < 256; i++) {
            wB += hist[i];
            if (wB == 0) continue;
            size_t wF = total - wB;
            if (wF == 0) break;
            sumB += static_cast<double>(i) * hist[i];
            double mB = sumB / wB;
            double mF = (sumAll - sumB) / wF;
            double between = static_cast<double>(wB) * wF * (mB - mF) * (mB - mF);
            if (between > best) { best = between; otsu = i; }
        }

        // Higher sensitivity also counts lighter pixels as part of the shape.
        float threshold = std::clamp(otsu / 255.f + (sensitivity - 5) * 0.04f, 0.02f, 0.98f);
        std::vector<bool> solid(total);
        for (size_t i = 0; i < total; i++) solid[i] = g.v[i] < threshold;
        return solid;
    }

    // Splits into shape / background, then keeps only the shape's border cells.
    std::vector<bool> traceShape(Grid const& g, int sensitivity) {
        auto solid = solidMask(g, sensitivity);
        size_t n = solid.size();
        auto solidAt = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= g.w || y >= g.h) return false;
            return static_cast<bool>(solid[static_cast<size_t>(y) * g.w + x]);
        };

        std::vector<bool> out(n, false);
        for (int y = 0; y < g.h; y++) {
            for (int x = 0; x < g.w; x++) {
                if (!solidAt(x, y)) continue;
                // A border cell touches the background on at least one side.
                if (!solidAt(x - 1, y) || !solidAt(x + 1, y) || !solidAt(x, y - 1) || !solidAt(x, y + 1)) {
                    out[static_cast<size_t>(y) * g.w + x] = true;
                }
            }
        }
        return out;
    }

    // Thins dark strokes down to a one-cell centre line (Zhang-Suen).
    std::vector<bool> traceStrokes(Grid const& g, int sensitivity) {
        auto img = solidMask(g, sensitivity);
        int w = g.w, h = g.h;
        auto at = [&](int x, int y) -> int {
            if (x < 0 || y < 0 || x >= w || y >= h) return 0;
            return img[static_cast<size_t>(y) * w + x] ? 1 : 0;
        };

        std::vector<size_t> toClear;
        bool changed = true;
        while (changed) {
            changed = false;
            for (int step = 0; step < 2; step++) {
                toClear.clear();
                for (int y = 0; y < h; y++) {
                    for (int x = 0; x < w; x++) {
                        if (!at(x, y)) continue;
                        // neighbours clockwise from north
                        int p[8] = {
                            at(x, y - 1), at(x + 1, y - 1), at(x + 1, y), at(x + 1, y + 1),
                            at(x, y + 1), at(x - 1, y + 1), at(x - 1, y), at(x - 1, y - 1),
                        };
                        int b = 0, a = 0;
                        for (int k = 0; k < 8; k++) {
                            b += p[k];
                            if (!p[k] && p[(k + 1) % 8]) a++;
                        }
                        if (b < 2 || b > 6 || a != 1) continue;
                        if (step == 0) {
                            if (p[0] && p[2] && p[4]) continue;
                            if (p[2] && p[4] && p[6]) continue;
                        } else {
                            if (p[0] && p[2] && p[6]) continue;
                            if (p[0] && p[4] && p[6]) continue;
                        }
                        toClear.push_back(static_cast<size_t>(y) * w + x);
                    }
                }
                for (auto i : toClear) img[i] = false;
                if (!toClear.empty()) changed = true;
            }
        }
        return img;
    }

    using CellPath = std::vector<CCPoint>; // in grid cells

    // Walks the outline mask into connected paths. Endpoints are walked first so
    // open lines come out whole; whatever is left are closed loops.
    std::vector<CellPath> traceToPaths(std::vector<bool> const& mask, int w, int h) {
        std::vector<bool> used(mask.size(), false);
        auto on = [&](int x, int y) {
            return x >= 0 && y >= 0 && x < w && y < h && mask[static_cast<size_t>(y) * w + x];
        };
        auto isFree = [&](int x, int y) {
            return on(x, y) && !used[static_cast<size_t>(y) * w + x];
        };
        // Orthogonal neighbours first, so paths don't zig-zag across corners.
        constexpr int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
        constexpr int DY[8] = {0, 0, 1, -1, 1, -1, 1, -1};

        auto countFree = [&](int x, int y) {
            int n = 0;
            for (int k = 0; k < 8; k++) n += isFree(x + DX[k], y + DY[k]);
            return n;
        };

        std::vector<CellPath> paths;
        auto walk = [&](int sx, int sy) {
            CellPath path;
            int x = sx, y = sy;
            while (true) {
                used[static_cast<size_t>(y) * w + x] = true;
                path.push_back(CCPoint(x + .5f, y + .5f));
                bool moved = false;
                for (int k = 0; k < 8; k++) {
                    if (isFree(x + DX[k], y + DY[k])) {
                        x += DX[k];
                        y += DY[k];
                        moved = true;
                        break;
                    }
                }
                if (!moved) break;
            }
            // Close loops that end next to where they started.
            if (path.size() > 3 && std::abs(path.back().x - path.front().x) <= 1.5f && std::abs(path.back().y - path.front().y) <= 1.5f) {
                path.push_back(path.front());
            }
            paths.push_back(std::move(path));
        };

        for (int pass = 0; pass < 2; pass++) {
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    if (!isFree(x, y)) continue;
                    // pass 0: only line ends; pass 1: everything left (loops)
                    if (pass == 0 && countFree(x, y) != 1) continue;
                    walk(x, y);
                }
            }
        }
        return paths;
    }

    float distToSegment(CCPoint p, CCPoint a, CCPoint b) {
        float dx = b.x - a.x, dy = b.y - a.y;
        float len2 = dx * dx + dy * dy;
        if (len2 <= 0.f) return std::hypot(p.x - a.x, p.y - a.y);
        float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.f, 1.f);
        return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
    }

    // Ramer-Douglas-Peucker: keep only the points needed to stay within `eps`.
    void simplify(CellPath const& in, size_t first, size_t last, float eps, std::vector<bool>& keep) {
        if (last <= first + 1) return;
        float maxD = -1.f;
        size_t idx = first;
        for (size_t i = first + 1; i < last; i++) {
            float d = distToSegment(in[i], in[first], in[last]);
            if (d > maxD) { maxD = d; idx = i; }
        }
        if (maxD > eps) {
            keep[idx] = true;
            simplify(in, first, idx, eps, keep);
            simplify(in, idx, last, eps, keep);
        }
    }

    CellPath simplified(CellPath const& in, float eps) {
        if (in.size() < 3) return in;
        std::vector<bool> keep(in.size(), false);
        keep.front() = keep.back() = true;
        simplify(in, 0, in.size() - 1, eps, keep);
        CellPath out;
        for (size_t i = 0; i < in.size(); i++) if (keep[i]) out.push_back(in[i]);
        return out;
    }
}

Result<std::shared_ptr<TraceImage>> TraceImage::load(std::string const& path) {
    // The path is UTF-8; go through u8string so non-English file names work on Windows.
    std::u8string u8(path.begin(), path.end());
    std::ifstream file(std::filesystem::path(u8), std::ios::binary);
    if (!file) return Err("Couldn't open the image file.");
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return Err("The image file is empty.");

    auto image = new CCImage();
    if (!image->initWithImageData(bytes.data(), static_cast<int>(bytes.size()))) {
        image->release();
        return Err("Couldn't decode the image. Try saving it as a PNG.");
    }

    int srcW = image->getWidth();
    int srcH = image->getHeight();
    unsigned char const* px = image->getData();
    bool alpha = image->hasAlpha();
    bool premul = image->isPremultipliedAlpha();
    int bpp = alpha ? 4 : 3;

    if (!px || srcW <= 0 || srcH <= 0 || image->getBitsPerComponent() != 8) {
        image->release();
        return Err("This image format isn't supported for tracing. Try a regular PNG or JPG.");
    }

    // Keep at most ~16 million pixels; placed objects are far bigger than a pixel anyway.
    constexpr double MAX_PIXELS = 16'000'000.0;
    int f = 1;
    while (static_cast<double>(srcW / f) * (srcH / f) > MAX_PIXELS) f++;

    auto out = std::make_shared<TraceImage>();
    out->pixelScale = f;
    out->width = srcW / f;
    out->height = srcH / f;
    out->luma.resize(static_cast<size_t>(out->width) * out->height);

    for (int y = 0; y < out->height; y++) {
        for (int x = 0; x < out->width; x++) {
            float sum = 0.f;
            for (int dy = 0; dy < f; dy++) {
                for (int dx = 0; dx < f; dx++) {
                    size_t i = static_cast<size_t>(y * f + dy) * srcW + (x * f + dx);
                    float r = px[i * bpp + 0];
                    float g = px[i * bpp + 1];
                    float b = px[i * bpp + 2];
                    if (alpha) {
                        // Put transparent areas on white so they count as background.
                        float a = px[i * bpp + 3];
                        float k = 255.f - a;
                        if (premul) { r += k; g += k; b += k; }
                        else { r = r * a / 255.f + k; g = g * a / 255.f + k; b = b * a / 255.f + k; }
                    }
                    sum += 0.299f * r + 0.587f * g + 0.114f * b;
                }
            }
            out->luma[static_cast<size_t>(y) * out->width + x] =
                static_cast<uint8_t>(std::clamp(sum / (f * f), 0.f, 255.f));
        }
    }
    image->release();
    return Ok(out);
}

TraceResult computeTrace(TraceImage const& image, RefImageNode* node, TraceSettings const& settings) {
    TraceResult result;
    auto const& state = node->getState();
    if (state.scale <= 0.f || image.width <= 0) return result;

    bool lines = settings.style == TraceStyle::Lines;
    float thickness = settings.objectSize;
    // Lines trace on a grid twice as fine as the line width for smoother curves.
    float cellUnits = lines ? thickness / 2.f : thickness;
    // Level units per stored pixel (stored pixels may cover several original ones).
    float unitsPerPx = state.scale * image.pixelScale;
    float cellPx = std::max(1.f, cellUnits / unitsPerPx);

    size_t cells = static_cast<size_t>(std::ceil(image.width / cellPx)) * static_cast<size_t>(std::ceil(image.height / cellPx));
    if (cells > MAX_GRID_CELLS) {
        result.error = "Too detailed for this image size. Use a thicker line.";
        return result;
    }

    auto grid = downsample(image, cellPx);
    std::vector<bool> mask;
    switch (settings.mode) {
        case TraceMode::Edges: mask = traceEdges(grid, settings.sensitivity); break;
        case TraceMode::Shape: mask = traceShape(grid, settings.sensitivity); break;
        case TraceMode::Strokes: mask = traceStrokes(grid, settings.sensitivity); break;
    }

    auto toLevel = [&](CCPoint cell) {
        float px = std::min(cell.x * cellPx, static_cast<float>(image.width)) * image.pixelScale;
        float py = std::min(cell.y * cellPx, static_cast<float>(image.height)) * image.pixelScale;
        return node->imagePixelToLevel(px, py);
    };
    float imageAngle = -state.rotation * 3.14159265f / 180.f;

    if (!lines) {
        for (int y = 0; y < grid.h; y++) {
            for (int x = 0; x < grid.w; x++) {
                if (!mask[static_cast<size_t>(y) * grid.w + x]) continue;
                result.pieces.push_back({toLevel(CCPoint(x + .5f, y + .5f)), thickness, thickness, imageAngle});
            }
        }
        return result;
    }

    // Smoothing 1 = within 0.5 cells of the outline, 10 = within 3.2 cells.
    float eps = 0.5f + (settings.smoothing - 1) * 0.3f;

    for (auto const& path : traceToPaths(mask, grid.w, grid.h)) {
        // Drop specks of noise.
        if (path.size() < 3) continue;

        auto pts = simplified(path, eps);
        std::vector<CCPoint> level;
        level.reserve(pts.size());
        for (auto const& p : pts) level.push_back(toLevel(p));

        for (size_t i = 0; i + 1 < level.size(); i++) {
            CCPoint a = level[i], b = level[i + 1];
            float dx = b.x - a.x, dy = b.y - a.y;
            float len = std::hypot(dx, dy);
            if (len < 0.01f) continue;
            // Extend by the thickness so neighbouring segments overlap at the joints.
            result.pieces.push_back({
                CCPoint((a.x + b.x) / 2.f, (a.y + b.y) / 2.f),
                len + thickness,
                thickness,
                std::atan2(dy, dx),
            });
        }
    }
    return result;
}

PlaceResult placeTrace(RefImageNode* node, TraceResult const& trace, bool group) {
    PlaceResult result;
    auto editor = node->getEditor();
    if (!editor || trace.pieces.empty()) return result;

    int groupID = group ? editor->getNextFreeGroupID({}) : 0;

    auto placed = CCArray::create();
    for (auto const& piece : trace.pieces) {
        auto obj = editor->createObject(SQUARE_ID, piece.center, true);
        if (!obj) continue;
        obj->updateCustomScaleX(piece.width / SQUARE_SIZE);
        obj->updateCustomScaleY(piece.height / SQUARE_SIZE);
        // GD rotates clockwise in degrees.
        float degrees = -piece.angle * 180.f / 3.14159265f;
        if (std::abs(degrees) > 0.01f) obj->setRotation(degrees);
        if (groupID > 0) {
            obj->addToGroup(groupID);
            editor->addToGroup(obj, groupID, false);
        }
        placed->addObject(obj);
    }
    if (placed->count() == 0) return result;

    // One undo step for the whole trace.
    if (auto undo = UndoObject::createWithArray(placed, UndoCommand::Paste)) {
        editor->addToUndoList(undo, false);
    }

    // Select them so they can be recolored, grouped or deleted right away.
    if (auto ui = editor->m_editorUI) {
        ui->deselectAll();
        ui->selectObjects(placed, true);
        ui->updateButtons();
        ui->updateObjectInfoLabel();
    }
    result.count = placed->count();
    result.groupID = groupID;
    return result;
}
