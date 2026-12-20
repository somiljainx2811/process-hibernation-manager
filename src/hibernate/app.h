// Process Hibernation Manager UI, drawn with the built-in immediate-mode renderer.
#pragma once
#include <GLFW/glfw3.h>
#include <algorithm>
#include <functional>
#include "ui/geom.h"
#include "ui/widgets.h"
#include "hibernate/system.h"

namespace nt::gallery {
using widgets::PointInRect;

struct Theme {
    bool light = false;
    AnimFloat mix{0, 0, 8.0f};
    theme::Palette Current() const {
        theme::Palette out;
        auto* o = reinterpret_cast<UiColor*>(&out);
        auto* d = reinterpret_cast<const UiColor*>(&theme::Dark());
        auto* l = reinterpret_cast<const UiColor*>(&theme::Light());
        for (size_t i = 0; i < sizeof(out) / sizeof(UiColor); ++i) o[i] = LerpColor(d[i], l[i], mix.value);
        return out;
    }
};

class App {
public:
    Theme theme;
    std::function<void(const std::string&)> copy;

    void Init() { hibernator_.Start(); }
    void Save() { hibernator_.Stop(); }
    void Char(unsigned) {}
    void Key(int key, bool ctrl) {
        if (ctrl && key == GLFW_KEY_T) theme.light = !theme.light;
        if (ctrl && key == GLFW_KEY_R) resume_all_ = true;
        if (key == GLFW_KEY_ESCAPE) picked_.clear();
    }

    void Frame(UiRenderer& ui, const UiInput& in, double wheel, float dt) {
        theme.mix.Set(theme.light ? 1.0f : 0.0f);
        theme.mix.Update(dt);
        const auto p = theme.Current();
        const phm::Snapshot s = hibernator_.Get();
        const float W = ui.width(), H = ui.height(), pad = 28.0f, inner = W - pad * 2;
        const UiColor ice{0.45f, 0.82f, 0.98f, 1.0f};

        ui.DrawText(pad, 24, "Process Hibernation Manager", p.text_primary, type::kXl, Face::Bold);
        ui.DrawText(pad, 60, Size(s.avail_kb) + " available of " + Size(s.total_kb) + ", swap free " +
                    Size(s.swap_free_kb), p.text_muted, type::kSm);
        if (Button(ui, p, in, dt, 1, W - pad - 110, 28, 110, theme.light ? "Dark mode" : "Light mode"))
            theme.light = !theme.light;

        // Memory tank: apps in RAM (accent), other use, and what now sits in swap (ice).
        long frozen_swap = 0;
        for (auto& a : s.apps) if (a.frozen) frozen_swap += a.swap_kb;
        used_.Set(float(s.total_kb - s.avail_kb) / s.total_kb);
        cold_.Set(std::min(1.0f - used_.target, float(frozen_swap) / s.total_kb));
        used_.speed = cold_.speed = 5.0f;
        used_.Update(dt);
        cold_.Update(dt);
        ui.DrawRoundedRect(pad, 88, inner, 26, 13, p.surface_alt);
        ui.DrawRoundedRect(pad, 88, std::max(26.0f, inner * used_.value), 26, 13, p.accent);
        if (cold_.value > 0.003f)
            ui.DrawRoundedRect(pad + inner * used_.value, 88, inner * cold_.value, 26, 8, {ice.r, ice.g, ice.b, 0.55f});
        ui.DrawText(pad, 122, frozen_swap ? Size(frozen_swap) + " of frozen apps is resting in swap" : 
                    "Select apps to freeze them together", p.text_faint, type::kXs);

        const float top = 148, row = 68;
        scroll_panel_.Begin(ui, scroll_, pad, top, inner, H - top - 72, in, wheel);
        const bool in_list = PointInRect(in.mouse_x, in.mouse_y, pad, top, inner, H - top - 72);
        float y = top - scroll_.offset.value;
        for (auto& a : s.apps) {
            const bool hot = in_list && PointInRect(in.mouse_x, in.mouse_y, pad, y, inner, row - 8);
            const float h = hover_.Track(a.root * 4, hot, dt);
            AnimFloat& frost = frost_[a.root];
            frost.speed = 3.5f;
            frost.Set(a.frozen ? 1.0f : 0.0f);
            frost.Update(dt);
            const float x = pad + h * 4, w = inner - 10;
            ui.DrawShadow(x, y, w, row - 8, 14, 6 + h * 12, 0, 2 + h * 4, p.shadow);
            ui.DrawRoundedRect(x, y, w, row - 8, 14, LerpColor(p.surface, p.surface_hover, h));
            if (frost.value > 0.01f) {   // frost sweeps across the row
                ui.DrawRoundedRect(x, y, w * frost.value, row - 8, 14, {ice.r, ice.g, ice.b, 0.16f});
                ui.DrawRoundedRectOutline(x, y, w, row - 8, 14, 1.5f, {ice.r, ice.g, ice.b, 0.8f * frost.value});
            }
            const bool on = picked_.count(a.root) != 0;
            ui.DrawCircle(x + 24, y + 30, 9, on ? p.accent : p.surface_alt);
            if (on) ui.DrawCircle(x + 24, y + 30, 3.5f, p.on_accent);
            ui.DrawText(x + 46, y + 13, a.name, p.text_primary, type::kMd, Face::Bold);
            std::string state = s.busy == a.root ? "Working" : a.frozen ? "Frozen" : a.blocked ? "Shared group, cannot freeze" : "Running";
            ui.DrawText(x + 46, y + 37, state + ", " + std::to_string(a.pids.size()) + " processes",
                        a.frozen ? ice : p.text_muted, type::kXs);
            const std::string mem = Size(a.ram_kb) + " RAM   " + Size(a.swap_kb) + " swap";
            ui.DrawText(x + w - 130 - ui.MeasureText(mem, type::kSm), y + 23, mem, p.text_muted, type::kSm);
            const bool act = Button(ui, p, in_list ? in : UiInput{}, dt, a.root * 4 + 1, x + w - 108, y + 14, 94,
                                    a.frozen ? "Unfreeze" : "Freeze");
            if (act) hibernator_.Request(a.root, !a.frozen);
            else if (hot && in.clicked && !PointInRect(in.mouse_x, in.mouse_y, x + w - 108, y + 14, 94, 32)) {
                if (on) picked_.erase(a.root); else picked_.insert(a.root);
            }
            y += row;
        }
        scroll_panel_.End(ui, p, scroll_, s.apps.size() * row, dt);

        bool any_frozen = false;
        for (auto& a : s.apps) any_frozen |= a.frozen;
        if (!picked_.empty() && Button(ui, p, in, dt, 2, W - pad - 170, H - 52, 170,
                                       "Freeze " + std::to_string(picked_.size()) + " selected")) {
            for (int root : picked_) hibernator_.Request(root, true);
            picked_.clear();
        }
        if ((any_frozen && Button(ui, p, in, dt, 3, W - pad - 290, H - 52, 110, "Unfreeze all")) || resume_all_)
            for (auto& a : s.apps) if (a.frozen) hibernator_.Request(a.root, false);
        resume_all_ = false;
        ui.DrawText(pad, H - 42, s.message, p.text_muted, type::kSm);
    }

private:
    static std::string Size(long kb) {
        char b[32];
        if (kb >= 1024 * 1024) std::snprintf(b, sizeof b, "%.1f GB", kb / 1048576.0);
        else std::snprintf(b, sizeof b, "%ld MB", kb / 1024);
        return b;
    }
    bool Button(UiRenderer& ui, const theme::Palette& p, const UiInput& in, float dt, int id, float x, float y,
                float w, const std::string& label) {
        widgets::ButtonSpec b;
        b.id = id; b.x = x; b.y = y; b.w = w; b.label = label; b.radius = 16;
        b.style = id == 2 ? widgets::ButtonStyle::Primary : widgets::ButtonStyle::Secondary;
        return widgets::DrawButton(ui, hover_, p, b, in, dt);
    }

    phm::Hibernator hibernator_;
    widgets::HoverAnimator hover_;
    widgets::ScrollPanel scroll_panel_;
    widgets::ScrollState scroll_;
    std::map<int, AnimFloat> frost_;
    std::set<int> picked_;
    AnimFloat used_, cold_;
    bool resume_all_ = false;
};
}  // namespace nt::gallery
