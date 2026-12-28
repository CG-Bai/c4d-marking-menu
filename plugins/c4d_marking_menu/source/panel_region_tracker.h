// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_PANEL_REGION_TRACKER_H
#define MARKING_PANEL_REGION_TRACKER_H

#include "menu_layout.h"
#include "window_context.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace marking
{

struct PanelRect
{
    int category = 0;
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;
    int samples = 0;

    bool valid() const { return category != 0 && samples > 0 && maxX >= minX && maxY >= minY; }

    bool ContainsPadded(double x, double y, double pad) const
    {
        return x >= minX - pad && x <= maxX + pad && y >= minY - pad && y <= maxY + pad;
    }

    double DistanceToPoint(double x, double y) const
    {
        const double dx = x < minX ? (minX - x) : (x > maxX ? (x - maxX) : 0.0);
        const double dy = y < minY ? (minY - y) : (y > maxY ? (y - maxY) : 0.0);
        return std::hypot(dx, dy);
    }
};

struct PanelLayoutSlot
{
    std::wstring layoutKey;
    int clientW = 0;
    int clientH = 0;
    std::vector<PanelRect> panels;
};

// Returns true when a known docked panel sits strictly on one side of the 3D Viewport
// while the query point (x, y) lies outside that half-plane (so the point cannot belong
// to that docked panel, because docked C4D panels are rectangular and never span across the viewport).
inline bool SeparatedByViewport(const PanelRect& panel, double x, double y, const ButtonRect& vp)
{
    if (!panel.valid() || vp.width <= 16.0 || vp.height <= 16.0) return false;
    const double vpLeft = vp.x;
    const double vpRight = vp.x + vp.width;
    const double vpTop = vp.y;
    const double vpBottom = vp.y + vp.height;
    constexpr double kTol = 10.0;

    if (panel.minX >= vpRight - kTol && x < vpRight - kTol) return true;
    if (panel.maxX <= vpLeft + kTol && x > vpLeft + kTol) return true;
    if (panel.minY >= vpBottom - kTol && y < vpBottom - kTol) return true;
    if (panel.maxY <= vpTop + kTol && y > vpTop + kTol) return true;
    return false;
}

// Tracks axis-aligned screen regions of docked Cinema 4D panels inside the shared main HWND
// per (layout, client size) so right-clicking a different docked panel works immediately on
// the very first click without needing a prior left-click to switch C4D's active manager.
class PanelRegionTracker
{
    static constexpr size_t kMaxSlots = 8;
    static constexpr int kSizeTolerance = 6;
    static constexpr double kTopMenuGuardY = 42.0;
    static constexpr double kHitPad = 16.0;
    static constexpr double kConflictPad = 10.0;

    std::vector<PanelLayoutSlot> _slots;
    int _currentSlot = -1;
    bool _dirty = false;

    int FindSlot(const std::wstring& layoutKey, int clientW, int clientH) const
    {
        for (int i = 0; i < static_cast<int>(_slots.size()); ++i)
        {
            const auto& s = _slots[i];
            if (s.layoutKey == layoutKey &&
                std::abs(s.clientW - clientW) <= kSizeTolerance &&
                std::abs(s.clientH - clientH) <= kSizeTolerance)
            {
                return i;
            }
        }
        return -1;
    }

    PanelLayoutSlot* CurrentSlot()
    {
        return (_currentSlot >= 0 && _currentSlot < static_cast<int>(_slots.size())) ? &_slots[_currentSlot] : nullptr;
    }

    const PanelLayoutSlot* CurrentSlot() const
    {
        return (_currentSlot >= 0 && _currentSlot < static_cast<int>(_slots.size())) ? &_slots[_currentSlot] : nullptr;
    }

    static bool RectsOverlap(const PanelRect& a, const PanelRect& b)
    {
        return a.minX < b.maxX && a.maxX > b.minX && a.minY < b.maxY && a.maxY > b.minY;
    }

public:
    void SyncContext(const std::wstring& layoutKey, int clientW, int clientH)
    {
        if (clientW < 200 || clientH < 200) return;
        const int idx = FindSlot(layoutKey, clientW, clientH);
        if (idx >= 0)
        {
            _currentSlot = idx;
            return;
        }
        if (_slots.size() >= kMaxSlots) _slots.erase(_slots.begin());
        PanelLayoutSlot fresh;
        fresh.layoutKey = layoutKey;
        fresh.clientW = clientW;
        fresh.clientH = clientH;
        _slots.push_back(std::move(fresh));
        _currentSlot = static_cast<int>(_slots.size()) - 1;
    }

    // Records an observed click inside the main window's client coordinates after C4D processed it.
    // managerChanged: true if C4D's active manager ID changed on this click.
    void RecordObservation(double clientX, double clientY, int category, bool managerChanged, const ButtonRect* viewportClientRect = nullptr)
    {
        PanelLayoutSlot* slot = CurrentSlot();
        if (!slot) return;
        if (category == 0 || category == kWinViewport || category == kWinOther) return;
        if (clientX < 0.0 || clientY < kTopMenuGuardY || clientX > slot->clientW || clientY > slot->clientH) return;

        // Ignore clicks on toolbars/dividers across the viewport that did not change the active manager.
        PanelRect* existing = nullptr;
        for (auto& p : slot->panels)
            if (p.category == category) { existing = &p; break; }

        if (existing && !managerChanged && viewportClientRect &&
            SeparatedByViewport(*existing, clientX, clientY, *viewportClientRect))
        {
            return;
        }

        // If this click lands inside another panel's recorded region (e.g. user switched a docked tab
        // such as Objects <-> Layers, or resized a splitter), evict that stale conflicting panel.
        bool changed = false;
        for (auto it = slot->panels.begin(); it != slot->panels.end(); )
        {
            if (it->category != category && it->ContainsPadded(clientX, clientY, kConflictPad))
            {
                it = slot->panels.erase(it);
                changed = true;
            }
            else
            {
                ++it;
            }
        }

        existing = nullptr;
        for (auto& p : slot->panels)
            if (p.category == category) { existing = &p; break; }

        if (!existing)
        {
            slot->panels.push_back({category, clientX, clientY, clientX, clientY, 1});
            changed = true;
        }
        else
        {
            // If manager actively switched to this category on the opposite side of the viewport
            // (user moved/redocked the panel), reset its box to the new location.
            if (managerChanged && viewportClientRect &&
                SeparatedByViewport(*existing, clientX, clientY, *viewportClientRect))
            {
                existing->minX = existing->maxX = clientX;
                existing->minY = existing->maxY = clientY;
                existing->samples = 1;
                changed = true;
            }
            else
            {
                PanelRect expanded = *existing;
                expanded.minX = std::min(expanded.minX, clientX);
                expanded.minY = std::min(expanded.minY, clientY);
                expanded.maxX = std::max(expanded.maxX, clientX);
                expanded.maxY = std::max(expanded.maxY, clientY);

                // Ensure expanding this box doesn't swallow another panel's box.
                if (!managerChanged)
                {
                    for (const auto& other : slot->panels)
                        if (other.category != category && RectsOverlap(expanded, other)) return;
                }
                else
                {
                    for (auto it = slot->panels.begin(); it != slot->panels.end(); )
                    {
                        if (it->category != category && RectsOverlap(expanded, *it))
                        {
                            it = slot->panels.erase(it);
                            changed = true;
                        }
                        else
                        {
                            ++it;
                        }
                    }
                    existing = nullptr;
                    for (auto& p : slot->panels)
                        if (p.category == category) { existing = &p; break; }
                    if (!existing) return;
                }

                if (expanded.minX != existing->minX || expanded.minY != existing->minY ||
                    expanded.maxX != existing->maxX || expanded.maxY != existing->maxY)
                {
                    existing->minX = expanded.minX;
                    existing->minY = expanded.minY;
                    existing->maxX = expanded.maxX;
                    existing->maxY = expanded.maxY;
                    changed = true;
                }
                if (existing->samples < 10000) ++existing->samples;
            }
        }

        if (changed) _dirty = true;
    }

    // Resolves the docked panel category at (clientX, clientY) before C4D processes the click.
    int ResolveCategory(double clientX, double clientY, int activeCategory, const ButtonRect* viewportClientRect = nullptr) const
    {
        const PanelLayoutSlot* slot = CurrentSlot();
        if (!slot || slot->panels.empty()) return activeCategory;

        bool activeSeparated = false;
        double activeDist = 1e30;
        const PanelRect* activeRect = nullptr;
        for (const auto& p : slot->panels)
        {
            if (p.category == activeCategory)
            {
                activeRect = &p;
                if (viewportClientRect && SeparatedByViewport(p, clientX, clientY, *viewportClientRect))
                    activeSeparated = true;
                else
                    activeDist = p.DistanceToPoint(clientX, clientY);
                break;
            }
        }

        // 1. Direct hit inside a known panel box (with slight edge padding), excluding viewport-separated panels.
        int directBestCat = 0;
        double directBestDist = 1e30;
        for (const auto& p : slot->panels)
        {
            if (viewportClientRect && SeparatedByViewport(p, clientX, clientY, *viewportClientRect)) continue;
            if (p.ContainsPadded(clientX, clientY, kHitPad))
            {
                const double d = p.DistanceToPoint(clientX, clientY);
                if (d < directBestDist)
                {
                    directBestDist = d;
                    directBestCat = p.category;
                }
            }
        }
        if (directBestCat != 0) return directBestCat;

        // 2. Nearest non-separated known panel (handles clicking near the outer margin of a known panel).
        int nearestCat = 0;
        double nearestDist = 1e30;
        for (const auto& p : slot->panels)
        {
            if (viewportClientRect && SeparatedByViewport(p, clientX, clientY, *viewportClientRect)) continue;
            const double d = p.DistanceToPoint(clientX, clientY);
            if (d < nearestDist)
            {
                nearestDist = d;
                nearestCat = p.category;
            }
        }

        if (activeSeparated)
        {
            // Active manager is definitely on the wrong side of the 3D Viewport.
            if (nearestCat != 0 && nearestDist <= 220.0) return nearestCat;
            return kWinOther;
        }

        if (nearestCat != 0 && nearestCat != activeCategory && activeRect != nullptr && nearestDist + 24.0 < activeDist)
        {
            return nearestCat;
        }

        return activeCategory;
    }

    bool ConsumeDirty()
    {
        const bool was = _dirty;
        _dirty = false;
        return was;
    }

    const std::vector<PanelLayoutSlot>& Slots() const { return _slots; }

    void LoadSlots(std::vector<PanelLayoutSlot> slots)
    {
        if (slots.size() > kMaxSlots) slots.erase(slots.begin(), slots.begin() + (slots.size() - kMaxSlots));
        _slots = std::move(slots);
        _currentSlot = -1;
        _dirty = false;
    }
};

} // namespace marking

#endif
