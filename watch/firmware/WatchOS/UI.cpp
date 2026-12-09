// SPDX-License-Identifier: GPL-3.0-or-later
#include "UI.h"
#include <cstdio>
#include <string>

namespace watch {
static tm localTime(time_t value) {
    tm result{};
#ifdef _WIN32
    localtime_s(&result, &value);
#else
    localtime_r(&value, &result);
#endif
    return result;
}
UI *UI::self_ = nullptr;
const std::array<UI::ScreenModule, ScreenCount> UI::modules_{{
    {Screen::Watch, "Watch", &UI::watchFace, &UI::activate, &UI::deactivate, &UI::destroy},
    {Screen::Alarms, "Alarms", &UI::alarms, &UI::activate, &UI::deactivate, &UI::destroy},
    {Screen::Settings, "Settings", &UI::settings, &UI::activate, &UI::deactivate, &UI::destroy},
}};
const UI::ScreenModule &UI::module() const {
    for (const auto &m : modules_) if (m.id == screen_) return m;
    return modules_.front();
}
void UI::activate() { lastMinute_ = -1; active_ = true; }
void UI::deactivate() { active_ = false; }
void UI::destroy() {
    // Called after the event handler returns, never from the object's callback.
    if (root_) lv_obj_delete(root_);
    root_ = body_ = clock_ = period_ = notice_ = nullptr;
    rollers_.fill(nullptr); days_.fill(nullptr);
}
void UI::begin(Activity activityFn, AlertAction alertFn, SleepAction sleepFn) {
    self_ = this; activity_ = activityFn; alert_ = alertFn; sleep_ = sleepFn;
    auto *display = lv_display_get_default();
    lv_display_set_theme(display, lv_theme_default_init(display, lv_color_hex(0x16809b), lv_color_hex(0x176078), true, &lv_font_montserrat_20));
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), 0);
    if (!board_.clockValid) panel_ = Panel::Clock;
    render();
    board_.brightness(state_.settings.brightness);
}
void UI::route(Screen screen, Panel panel) {
    active_ = false;
    screen_ = screen; panel_ = panel; dirty_ = true;
}
void UI::tick() {
    if (dirty_) render();
    if (active_ && screen_ == Screen::Watch && panel_ == Panel::Main && !alarmMask_) updateClock();
}
bool UI::commit(const State &candidate) {
    if (!storage_.save(candidate)) { toast("Could not save. Please retry."); return false; }
    state_ = candidate;
    board_.brightness(state_.settings.brightness);
    return true;
}
void UI::toast(const char *text) {
    if (!notice_) {
        notice_ = label(root_, text);
        lv_obj_set_width(notice_, 374);
        lv_obj_set_style_bg_color(notice_, lv_color_hex(0x202830), 0);
        lv_obj_set_style_bg_opa(notice_, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(notice_, 10, 0);
        lv_obj_align(notice_, LV_ALIGN_BOTTOM_MID, 0, -2);
        lv_obj_set_gesture_bubble(notice_, false);
    } else lv_label_set_text(notice_, text);
}
lv_obj_t *UI::label(lv_obj_t *parent, const char *text, const lv_font_t *font) {
    auto *object = lv_label_create(parent);
    lv_label_set_text(object, text);
    lv_obj_set_style_max_width(object, 350, 0);
    lv_label_set_long_mode(object, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, lv_color_white(), 0);
    return object;
}
lv_obj_t *UI::button(lv_obj_t *parent, const char *text, int cmd, int width) {
    auto *object = lv_button_create(parent);
    lv_obj_set_size(object, width, 54);
    lv_obj_set_style_bg_color(object, lv_color_hex(0x18242c), 0);
    lv_obj_set_style_radius(object, 12, 0);
    lv_obj_set_style_shadow_width(object, 0, 0);
    lv_obj_add_event_cb(object, clicked, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(cmd)));
    lv_obj_add_event_cb(object, activity, LV_EVENT_ALL, nullptr);
    auto *caption = label(object, text);
    lv_obj_center(caption);
    return object;
}
lv_obj_t *UI::dropdown(const char *caption, const char *options, int selected, int cmd) {
    label(body_, caption);
    auto *object = lv_dropdown_create(body_);
    lv_obj_set_size(object, 350, 50);
    lv_dropdown_set_options(object, options);
    lv_dropdown_set_selected(object, selected);
    lv_obj_set_style_text_font(object, &lv_font_montserrat_20, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(0x18242c), 0);
    lv_obj_set_style_text_color(object, lv_color_white(), 0);
    lv_obj_add_event_cb(object, clicked, LV_EVENT_VALUE_CHANGED, reinterpret_cast<void *>(static_cast<intptr_t>(cmd)));
    lv_obj_set_gesture_bubble(object, false);
    lv_obj_add_event_cb(object, activity, LV_EVENT_ALL, nullptr);
    // Popup lists are outside root_; keep their activity visible to the sleep timer.
    lv_obj_add_event_cb(lv_dropdown_get_list(object), activity, LV_EVENT_ALL, nullptr);
    return object;
}
lv_obj_t *UI::roller(lv_obj_t *parent, int first, int last, int selected, int width) {
    auto *object = lv_roller_create(parent);
    std::string options;
    for (int i = first; i <= last; ++i) {
        char number[12]; snprintf(number, sizeof(number), "%02d", i);
        if (!options.empty()) options += '\n';
        options += number;
    }
    lv_roller_set_options(object, options.c_str(), LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(object, 3);
    lv_roller_set_selected(object, selected - first, LV_ANIM_OFF);
    lv_obj_set_width(object, width);
    lv_obj_set_style_text_font(object, &lv_font_montserrat_24, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(0x111820), 0);
    lv_obj_set_style_text_color(object, lv_color_white(), 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(0x176078), LV_PART_SELECTED);
    lv_obj_set_gesture_bubble(object, false);
    lv_obj_add_event_cb(object, activity, LV_EVENT_ALL, nullptr);
    return object;
}
void UI::render() {
    if (mounted_) {
        (this->*mounted_->deactivate)();
        (this->*mounted_->destroy)();
    }
    mounted_ = &module();
    root_ = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, 410, 502);
    lv_obj_set_style_bg_color(root_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(root_, false);
    lv_obj_set_gesture_bubble(root_, false);
    lv_obj_add_event_cb(root_, activity, LV_EVENT_ALL, nullptr);
    lv_obj_add_event_cb(root_, gesture, LV_EVENT_GESTURE, nullptr);
    dirty_ = false; gestures_ = true;
    if (alarmMask_) { alarmOverlay(); return; }
    if (panel_ == Panel::Main && screen_ == Screen::Watch) {
        (this->*module().create)(); (this->*module().activate)(); return;
    }
    const char *titles[] = {"", "Clock", "Edit alarm", "Display & sleep", "Buttons", "Screen order", "Device"};
    auto *title = label(root_, panel_ == Panel::Main ? module().name : titles[static_cast<int>(panel_)], &lv_font_montserrat_24);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);
    if (panel_ != Panel::Main) {
        auto *back = button(root_, LV_SYMBOL_LEFT, 1, 54);
        lv_obj_align(back, LV_ALIGN_TOP_LEFT, 8, 4);
    }
    body_ = lv_obj_create(root_);
    lv_obj_set_size(body_, 394, 422);
    lv_obj_align(body_, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_opa(body_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body_, 0, 0);
    lv_obj_set_style_pad_all(body_, 12, 0);
    lv_obj_set_style_pad_row(body_, 12, 0);
    lv_obj_set_flex_flow(body_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(body_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    // Scrollable content owns vertical swipes. The top header is always available
    // for page gestures and downward back gestures, even when content scrolls.
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    lv_obj_add_event_cb(body_, activity, LV_EVENT_ALL, nullptr);
    if (panel_ == Panel::Main) (this->*module().create)();
    else switch (panel_) {
        case Panel::Clock: clockEditor(); break;
        case Panel::AlarmEdit: alarmEditor(); break;
        case Panel::Display: displaySettings(); break;
        case Panel::Buttons: buttonSettings(); break;
        case Panel::Order: orderSettings(); break;
        case Panel::Device: deviceInfo(); break;
        default: break;
    }
    (this->*module().activate)();
}
void UI::watchFace() {
    clock_ = label(root_, "--:--", &lv_font_montserrat_48);
    lv_obj_set_style_transform_scale_x(clock_, 512, 0);
    lv_obj_set_style_transform_scale_y(clock_, 512, 0);
    lv_obj_set_style_transform_pivot_x(clock_, LV_PCT(50), 0);
    lv_obj_set_style_transform_pivot_y(clock_, LV_PCT(50), 0);
    period_ = label(root_, "", &lv_font_montserrat_24);
    lv_obj_center(clock_);
    lastMinute_ = -1; updateClock();
}
void UI::updateClock() {
    if (!clock_ || !board_.clockValid) return;
    const time_t now = time(nullptr);
    if (now / 60 == lastMinute_) return;
    lastMinute_ = now / 60;
    tm local = localTime(now);
    char text[12];
    const int hour = state_.settings.hour24 ? local.tm_hour : (local.tm_hour % 12 ? local.tm_hour % 12 : 12);
    snprintf(text, sizeof(text), state_.settings.hour24 ? "%02d:%02d" : "%d:%02d", hour, local.tm_min);
    lv_label_set_text(clock_, text);
    lv_obj_center(clock_);
    lv_label_set_text(period_, state_.settings.hour24 ? "" : (local.tm_hour < 12 ? "AM" : "PM"));
    lv_obj_align(period_, LV_ALIGN_CENTER, 0, 75);
}
void UI::alarms() {
    button(body_, "+ Add alarm", 10);
    bool any = false;
    for (size_t i = 0; i < AlarmCount; ++i) {
        const auto &a = state_.alarms[i];
        if (!a.used) continue;
        any = true;
        auto *row = lv_obj_create(body_);
        lv_obj_remove_style_all(row); lv_obj_set_size(row, 350, 64);
        lv_obj_set_scrollable(row, false);
        char text[64];
        snprintf(text, sizeof(text), "%02u:%02u  %s", a.hour, a.minute, a.weekdays ? "Repeat" : "Once");
        auto *edit = button(row, text, 100 + i, 260);
        lv_obj_align(edit, LV_ALIGN_LEFT_MID, 0, 0);
        auto *toggle = lv_switch_create(row);
        lv_obj_set_size(toggle, 70, 42); lv_obj_align(toggle, LV_ALIGN_RIGHT_MID, 0, 0);
        if (a.enabled) lv_obj_add_state(toggle, LV_STATE_CHECKED);
        lv_obj_add_event_cb(toggle, activity, LV_EVENT_ALL, nullptr);
        lv_obj_add_event_cb(toggle, clicked, LV_EVENT_VALUE_CHANGED, reinterpret_cast<void *>(static_cast<intptr_t>(200 + i)));
    }
    if (!any) label(body_, "No alarms yet");
    label(body_, "Swipe up on header to add");
}
void UI::settings() {
    button(body_, "Clock", 20);
    button(body_, "Display & sleep", 21);
    button(body_, "Buttons", 22);
    button(body_, "Screen order", 23);
    button(body_, "Battery & device", 24);
}
void UI::clockEditor() {
    label(body_, board_.clockValid ? "Set local date and time" : "Set the clock to get started");
    dropdown("Time display", "12-hour\n24-hour", state_.settings.hour24, 300);
    time_t now = time(nullptr); tm value{};
    if (board_.clockValid) value = localTime(now);
    else { value.tm_year = 126; value.tm_mon = 0; value.tm_mday = 1; value.tm_hour = 12; }
    label(body_, "Year     Month     Day");
    auto *date = lv_obj_create(body_);
    lv_obj_remove_style_all(date); lv_obj_set_size(date, 350, 110);
    lv_obj_set_flex_flow(date, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(date, 12, 0);
    lv_obj_set_scrollable(date, false);
    rollers_[0] = roller(date, 2020, 2099, value.tm_year + 1900, 120);
    rollers_[1] = roller(date, 1, 12, value.tm_mon + 1, 94);
    rollers_[2] = roller(date, 1, 31, value.tm_mday, 94);
    label(body_, "Hour (24h)       Minute");
    auto *clock = lv_obj_create(body_);
    lv_obj_remove_style_all(clock); lv_obj_set_size(clock, 350, 110);
    lv_obj_set_flex_flow(clock, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(clock, 24, 0);
    lv_obj_set_scrollable(clock, false);
    rollers_[3] = roller(clock, 0, 23, value.tm_hour, 150);
    rollers_[4] = roller(clock, 0, 59, value.tm_min, 150);
    button(body_, "Save date & time", 30);
    label(body_, "Daylight-saving changes are manual");
}
void UI::alarmEditor() {
    if (editing_ < 0) {
        for (size_t i = 0; i < AlarmCount; ++i) if (!state_.alarms[i].used) { editing_ = i; break; }
    }
    if (editing_ < 0) { label(body_, "All 8 alarm slots are in use"); return; }
    const auto &a = state_.alarms[editing_];
    label(body_, "Hour (24h)       Minute");
    auto *clock = lv_obj_create(body_);
    lv_obj_remove_style_all(clock); lv_obj_set_size(clock, 350, 110);
    lv_obj_set_flex_flow(clock, LV_FLEX_FLOW_ROW); lv_obj_set_style_pad_column(clock, 24, 0);
    lv_obj_set_scrollable(clock, false);
    rollers_[0] = roller(clock, 0, 23, a.hour, 150);
    rollers_[1] = roller(clock, 0, 59, a.minute, 150);
    label(body_, "Repeat days (none = once)");
    auto *days = lv_obj_create(body_);
    lv_obj_remove_style_all(days); lv_obj_set_size(days, 350, 110);
    lv_obj_set_flex_flow(days, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(days, 10, 0); lv_obj_set_style_pad_row(days, 8, 0);
    lv_obj_set_scrollable(days, false);
    const char *names[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    for (int i = 0; i < 7; ++i) {
        days_[i] = button(days, names[i], 0, 78);
        lv_obj_set_height(days_[i], 48);
        lv_obj_set_checkable(days_[i], true);
        lv_obj_set_style_bg_color(days_[i], lv_color_hex(0x16809b), LV_STATE_CHECKED);
        if (a.weekdays & (1 << i)) lv_obj_add_state(days_[i], LV_STATE_CHECKED);
    }
    button(body_, "Save & enable", 31);
    if (a.used) button(body_, "Delete alarm", 32);
}
void UI::displaySettings() {
    const uint8_t levels[] = {5, 10, 25, 50, 75, 100};
    int selected = 2;
    for (int i = 0; i < 6; ++i) if (levels[i] == state_.settings.brightness) selected = i;
    dropdown("Brightness", "5%\n10%\n25%\n50%\n75%\n100%", selected, 301);
    const uint8_t timeouts[] = {5, 10, 15, 30}; selected = 1;
    for (int i = 0; i < 4; ++i) if (timeouts[i] == state_.settings.timeout) selected = i;
    dropdown("Sleep after inactivity", "5 seconds\n10 seconds\n15 seconds\n30 seconds", selected, 302);
    label(body_, "Button wake always shows time");
}
void UI::buttonSettings() {
    const char *captions[] = {"POWER tap", "POWER hold", "BOOT tap", "BOOT hold"};
    for (int i = 0; i < 4; ++i)
        dropdown(captions[i], "No action\nSleep\nWatch face\nNext screen\nAlarms\nSettings", static_cast<int>(state_.settings.actions[i]), 310 + i);
    label(body_, "Hold POWER 6 seconds: hardware off");
}
void UI::orderSettings() {
    label(body_, "Tap a screen to move it up");
    for (size_t i = 0; i < state_.settings.order.size(); ++i) {
        const char *name = "";
        for (const auto &m : modules_) if (m.id == state_.settings.order[i]) name = m.name;
        char text[48]; snprintf(text, sizeof(text), "%u. %s %s", static_cast<unsigned>(i + 1), name, i ? LV_SYMBOL_UP : "");
        button(body_, text, 400 + i);
    }
    label(body_, "Left/right wraps through this order");
}
void UI::deviceInfo() {
    char text[180];
    snprintf(text, sizeof(text), "WatchOS 0.1.0\nT-Watch Ultra\n\nBattery: %d%%\nUSB: %s\nCharging: %s\n\nClock: %s\nConnectivity: off", board_.battery(), board_.usbConnected() ? "connected" : "disconnected", board_.charging() ? "yes" : "no", board_.clockValid ? "set" : "needs setup");
    label(body_, text);
}
void UI::alarmOverlay() {
    gestures_ = false;
    auto *title = label(root_, "Alarm", &lv_font_montserrat_48);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 70);
    int count = 0; for (int i = 0; i < 8; ++i) if (alarmMask_ & (1 << i)) ++count;
    char text[48]; snprintf(text, sizeof(text), "%d alarm%s", count, count == 1 ? "" : "s");
    auto *caption = label(root_, text); lv_obj_align(caption, LV_ALIGN_CENTER, 0, -35);
    auto *snoozeButton = button(root_, "Snooze 5 min", 40);
    lv_obj_align(snoozeButton, LV_ALIGN_CENTER, 0, 55);
    auto *dismiss = button(root_, "Dismiss", 41);
    lv_obj_align(dismiss, LV_ALIGN_CENTER, 0, 130);
}
void UI::ring(uint8_t mask) { alarmMask_ = mask; dirty_ = true; }
void UI::endAlert() { alarmMask_ = 0; route(Screen::Watch); }
void UI::action(Action selected) {
    if (alarmMask_) return;
    switch (selected) {
        case Action::Sleep: sleep_(); break;
        case Action::Home: route(Screen::Watch); break;
        case Action::Next: route(adjacent(state_.settings, screen_, 1)); break;
        case Action::Alarms: route(Screen::Alarms); break;
        case Action::Settings: route(Screen::Settings); break;
        default: break;
    }
}
void UI::clicked(lv_event_t *event) {
    self_->activity_();
    self_->command(static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))), event);
}
void UI::activity(lv_event_t *event) {
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_SCROLL || code == LV_EVENT_VALUE_CHANGED)
        self_->activity_();
}
void UI::gesture(lv_event_t *) {
    auto &ui = *self_;
    if (!ui.gestures_) return;
    ui.activity_();
    auto *input = lv_indev_active();
    if (!input) return;
    const auto direction = lv_indev_get_gesture_dir(input);
    // LVGL delivers gestures directly to the first ancestor that stops gesture
    // bubbling. Inspect the original pressed object, not the gesture target,
    // so vertical movement in a list never opens/closes a page's details.
    if (direction == LV_DIR_TOP || direction == LV_DIR_BOTTOM) {
        for (auto *object = lv_indev_get_active_obj(); object; object = lv_obj_get_parent(object))
            if (object == ui.body_) return;
    }
    if (direction == LV_DIR_LEFT || direction == LV_DIR_RIGHT) {
        ui.route(adjacent(ui.state_.settings, ui.screen_, direction == LV_DIR_LEFT ? 1 : -1));
    } else if (direction == LV_DIR_BOTTOM && ui.panel_ != Panel::Main) ui.route(ui.screen_);
    else if (direction == LV_DIR_TOP && ui.panel_ == Panel::Main) {
        if (ui.screen_ == Screen::Alarms) { ui.editing_ = -1; ui.route(ui.screen_, Panel::AlarmEdit); }
        else ui.route(ui.screen_, Panel::Clock);
    }
    lv_indev_wait_release(input);
}
void UI::command(int cmd, lv_event_t *event) {
    if (!cmd) return;
    if (alarmMask_) { if (cmd == 40 || cmd == 41) alert_(cmd == 40); return; }
    if (cmd == 1) { route(screen_); return; }
    if (cmd == 10) { editing_ = -1; route(Screen::Alarms, Panel::AlarmEdit); return; }
    if (cmd >= 20 && cmd <= 24) {
        const Panel panels[] = {Panel::Clock, Panel::Display, Panel::Buttons, Panel::Order, Panel::Device};
        route(Screen::Settings, panels[cmd - 20]); return;
    }
    if (cmd >= 100 && cmd < 108) { editing_ = cmd - 100; route(Screen::Alarms, Panel::AlarmEdit); return; }
    State candidate = state_;
    if (cmd == 30) {
        tm requested{};
        requested.tm_year = lv_roller_get_selected(rollers_[0]) + 120;
        requested.tm_mon = lv_roller_get_selected(rollers_[1]);
        requested.tm_mday = lv_roller_get_selected(rollers_[2]) + 1;
        requested.tm_hour = lv_roller_get_selected(rollers_[3]);
        requested.tm_min = lv_roller_get_selected(rollers_[4]);
        tm normalized = requested;
        const auto epoch = mktime(&normalized);
        if (!validTime(epoch) || normalized.tm_year != requested.tm_year || normalized.tm_mon != requested.tm_mon || normalized.tm_mday != requested.tm_mday) {
            toast("Invalid date"); return;
        }
        clockChanged(candidate, epoch);
        // Commit the new schedule before changing the wall clock, so an NVS
        // failure cannot leave live alarms scheduled against the old clock.
        if (!storage_.save(candidate)) { toast("Could not save. Please retry."); return; }
        if (!board_.setClock(requested)) {
            storage_.save(state_); toast("RTC unavailable"); return;
        }
        state_ = candidate; route(screen_);
        return;
    }
    if (cmd == 31) {
        if (!board_.clockValid) { toast("Set date & time in Settings first"); return; }
        auto &a = candidate.alarms[editing_];
        a = Alarm{}; a.used = a.enabled = true;
        a.hour = lv_roller_get_selected(rollers_[0]); a.minute = lv_roller_get_selected(rollers_[1]);
        for (int i = 0; i < 7; ++i) if (lv_obj_has_state(days_[i], LV_STATE_CHECKED)) a.weekdays |= 1 << i;
        schedule(a, time(nullptr));
        if (commit(candidate)) route(Screen::Alarms);
        return;
    }
    if (cmd == 32) {
        candidate.alarms[editing_] = Alarm{};
        if (commit(candidate)) route(Screen::Alarms);
        return;
    }
    if (cmd >= 200 && cmd < 208) {
        if (!board_.clockValid) { dirty_ = true; return; }
        auto &a = candidate.alarms[cmd - 200];
        a.enabled = !a.enabled; schedule(a, time(nullptr));
    } else if (cmd >= 300 && cmd <= 313) {
        auto *object = static_cast<lv_obj_t *>(lv_event_get_target(event));
        const unsigned selected = lv_dropdown_get_selected(object);
        if (cmd == 300) candidate.settings.hour24 = selected != 0;
        else if (cmd == 301) { const uint8_t levels[] = {5, 10, 25, 50, 75, 100}; candidate.settings.brightness = levels[selected]; }
        else if (cmd == 302) { const uint8_t values[] = {5, 10, 15, 30}; candidate.settings.timeout = values[selected]; }
        else if (cmd >= 310) candidate.settings.actions[cmd - 310] = static_cast<Action>(selected);
        if (!commit(candidate)) dirty_ = true;
        return;
    } else if (cmd >= 400 && cmd < 400 + static_cast<int>(ScreenCount)) {
        const int index = cmd - 400;
        if (!index) return;
        std::swap(candidate.settings.order[index], candidate.settings.order[index - 1]);
    } else return;
    commit(candidate); dirty_ = true;
}
} // namespace watch
