// Show FPS (Graphics tab): how many frames a second reach the screen, in the top left corner. RT64 counts
// them as it hands them over, so interpolated and generated frames count as well.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

#include "recompinput/input_state.h"
#include "recompui/recompui.h"
#include "elements/ui_container.h"
#include "elements/ui_label.h"
#include "rt64_screen_filter.h"
#include "ultramodern/ultramodern.hpp"
#include "bmh_config.h"

namespace {
    using namespace recompui;
    using clock = std::chrono::steady_clock;
    constexpr auto kInterval = std::chrono::milliseconds(500);

    ContextId context = ContextId::null();
    Element* box = nullptr;
    Label* label = nullptr;
    std::string shown; // empty while hidden

    void make_overlay() {
        context = create_context();
        context.open();
        context.set_captures_input(false);
        context.set_captures_mouse(false);
        Element* root = context.get_root_element();
        root->set_width(100.0f, Unit::Percent);
        root->set_height(100.0f, Unit::Percent);
        box = context.create_element<Container>(root, FlexDirection::Row, JustifyContent::FlexStart);
        box->set_position(Position::Absolute);
        box->set_left(0.5f, Unit::Percent);
        box->set_top(0.8f, Unit::Percent);
        box->set_padding(5.0f);
        box->set_border_radius(theme::border::radius_sm);
        box->set_background_color(theme::color::ModalOverlay, 140);
        box->set_display(Display::None);
        label = context.create_element<Label>(box, "", theme::Typography::LabelSM);
        context.close();
        show_context(context, "");
    }
}

void bmh::config::update_fps_counter() {
    // The launcher only opens while nothing else is shown.
    if (!ultramodern::is_game_started()) {
        return;
    }
    static clock::time_point since = clock::now();
    static uint64_t counted = RT64::getPresentCount();
    std::string text = shown;
    const clock::time_point now = clock::now();
    if (now - since >= kInterval) {
        const uint64_t count = RT64::getPresentCount();
        const double seconds = std::chrono::duration<double>(now - since).count();
        text = std::to_string((int)((double)(count - counted) / seconds + 0.5)) + " FPS";
        const RT64::FrameTimes times = RT64::takeFrameTimes();
        if (bmh::config::get_show_frame_times() && times.pictures > 0) {
            char line[96];
            std::snprintf(line, sizeof(line), "  CPU %.1f ms  GPU %.1f ms  Left out %d", times.processorMs / times.pictures,
                times.graphicsMs / times.pictures, (int)(times.dropped / seconds + 0.5));
            text += line;
        }
        since = now;
        counted = count;
    }
    if (!get_show_fps() || recompinput::game_input_disabled()) { // not over the menus
        text.clear();
    }
    if (text == shown) {
        return;
    }
    if (context == ContextId::null()) {
        make_overlay();
    }
    // Hidden only when the UI shuts down (it hides every context first).
    if (!is_context_shown(context)) {
        return;
    }
    shown = text;
    ContextId previous = try_close_current_context();
    context.open();
    if (!text.empty()) {
        label->set_text(text);
    }
    box->set_display(text.empty() ? Display::None : Display::Flex);
    context.close();
    if (previous != ContextId::null()) {
        previous.open();
    }
}
