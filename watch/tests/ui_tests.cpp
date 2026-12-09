// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef NDEBUG
#error "UI tests require assertions; compile with -UNDEBUG."
#endif
#include "../firmware/WatchOS/UI.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstring>
#include <cstdio>
using namespace watch;
struct MemoryStore : StateStore {
    bool fail = false;
    bool save(const State &) override { return !fail; }
};
struct FakeHardware : Hardware {
    int clockSets = 0;
    bool setClock(const tm &) override { ++clockSets; clockValid = true; return true; }
    void brightness(uint8_t) override {}
    int battery() override { return 75; }
    bool usbConnected() override { return false; }
    bool charging() override { return false; }
};
std::vector<uint32_t> pixels(410 * 502);
static lv_point_t touch{0, 0};
static bool pressed = false;
static lv_indev_t *pointer = nullptr;
static unsigned reads = 0, gestures = 0;
static std::string inputTrace;
static void readTouch(lv_indev_t *, lv_indev_data_t *data) {
    ++reads;
    data->point = touch; data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static void advance(UI &ui) {
    // Exactly one sample per motion step; extra polls at the same coordinate
    // would insert artificial pauses and reset LVGL's gesture velocity.
    lv_tick_inc(33); lv_indev_read(pointer);
    // LVGL resumes this timer during a press, even in event mode, to service
    // long presses. Pause it again so this harness never inserts extra samples.
    lv_timer_pause(lv_indev_get_read_timer(pointer));
    lv_timer_handler(); ui.tick();
    lv_point_t point{}; lv_indev_get_point(pointer, &point);
    char sample[160];
    snprintf(sample, sizeof(sample), "tick=%u point=%d,%d state=%d gesture=%d scrolling=%d\n", lv_tick_get(), point.x, point.y,
             lv_indev_get_state(pointer), lv_indev_get_gesture_dir(pointer), lv_indev_get_scroll_obj(pointer) != nullptr);
    inputTrace += sample;
}
static void swipe(UI &ui, int x1, int y1, int x2, int y2) {
    touch = {x1, y1}; pressed = true; advance(ui);
    for (int i = 1; i <= 8; ++i) {
        touch = {x1 + (x2 - x1) * i / 8, y1 + (y2 - y1) * i / 8}; advance(ui);
    }
    pressed = false; advance(ui);
}
static void flush(lv_display_t *display, const lv_area_t *, uint8_t *) { lv_display_flush_ready(display); }
lv_obj_t *findText(lv_obj_t *object, const char *text) {
    if (lv_obj_check_type(object, &lv_label_class) && !strcmp(lv_label_get_text(object), text)) return object;
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i)
        if (auto *found = findText(lv_obj_get_child(object, i), text)) return found;
    return nullptr;
}
void dumpLabels(lv_obj_t *object) {
    if (lv_obj_check_type(object, &lv_label_class)) std::cerr << "label: " << lv_label_get_text(object) << '\n';
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i) dumpLabels(lv_obj_get_child(object, i));
}
void click(const char *text) {
    auto *object = findText(lv_screen_active(), text);
    assert(object && "Expected UI label was not found");
    lv_obj_send_event(lv_obj_get_parent(object), LV_EVENT_CLICKED, nullptr);
}
void screenshot(UI &ui, const char *name) {
    ui.tick(); lv_obj_update_layout(lv_screen_active());
    lv_refr_now(nullptr);
    std::ofstream out(std::string(name) + ".ppm", std::ios::binary);
    out << "P6\n410 502\n255\n";
    for (auto pixel : pixels) {
        const char rgb[] = {static_cast<char>(pixel >> 16), static_cast<char>(pixel >> 8), static_cast<char>(pixel)};
        out.write(rgb, 3);
    }
}
void collectRollers(lv_obj_t *object, std::vector<lv_obj_t *> &out) {
    if (lv_obj_check_type(object, &lv_roller_class)) out.push_back(object);
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i) collectRollers(lv_obj_get_child(object, i), out);
}
int main() {
    lv_init();
    auto *display = lv_display_create(410, 502);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(display, pixels.data(), nullptr, pixels.size() * 4, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER); lv_indev_set_read_cb(pointer, readTouch);
    lv_indev_set_mode(pointer, LV_INDEV_MODE_EVENT);
    lv_indev_add_event_cb(pointer, [](lv_event_t *) { ++gestures; }, LV_EVENT_GESTURE, nullptr);
    State state; MemoryStore store; FakeHardware hardware;
    UI ui(state, store, hardware);
    ui.begin([] {}, [](bool) {}, [] {});
    screenshot(ui, "clock-setup");
    assert(findText(lv_screen_active(), "Set the clock to get started"));
    std::vector<lv_obj_t *> rollers;
    collectRollers(lv_screen_active(), rollers); assert(rollers.size() == 5);
    lv_roller_set_selected(rollers[1], 1, LV_ANIM_OFF); // February.
    lv_roller_set_selected(rollers[2], 30, LV_ANIM_OFF); // 31st, invalid.
    click("Save date & time");
    assert(hardware.clockSets == 0 && findText(lv_screen_active(), "Invalid date"));
    lv_roller_set_selected(rollers[2], 27, LV_ANIM_OFF); // February 28 is valid.
    store.fail = true;
    click("Save date & time");
    assert(hardware.clockSets == 0); // Persistence failure must not change the RTC.
    store.fail = false;
    click("Save date & time"); ui.tick();
    assert(hardware.clockSets == 1 && hardware.clockValid);
    ui.action(Action::Home); screenshot(ui, "watch-face");
    auto *page = lv_obj_get_child(lv_screen_active(), 0);
    const bool gestureBubbles = lv_obj_is_gesture_bubble(page);
    lv_area_t bounds{}; lv_obj_get_coords(page, &bounds);
    const unsigned priorReads = reads;
    swipe(ui, 330, 250, 70, 250);
    assert(reads - priorReads == 10);
    if (!findText(lv_screen_active(), "Alarms")) {
        std::cerr << inputTrace << "reads=" << reads << " gestures=" << gestures << " page bubble=" << gestureBubbles
                  << " bounds=" << bounds.x1 << ',' << bounds.y1 << ',' << bounds.x2 << ',' << bounds.y2 << '\n';
        dumpLabels(lv_screen_active());
    }
    assert(findText(lv_screen_active(), "Alarms"));
    swipe(ui, 70, 40, 330, 40);
    assert(!findText(lv_screen_active(), "Alarms"));
    swipe(ui, 205, 420, 205, 100);
    assert(findText(lv_screen_active(), "Clock"));
    swipe(ui, 205, 10, 205, 65);
    assert(!findText(lv_screen_active(), "Clock"));
    ui.action(Action::Alarms); screenshot(ui, "alarms-empty");
    swipe(ui, 205, 420, 205, 200); // Content's vertical gestures do not navigate.
    assert(findText(lv_screen_active(), "Alarms"));
    click("+ Add alarm"); screenshot(ui, "alarm-editor");
    auto *monday = findText(lv_screen_active(), "Mo"); assert(monday);
    lv_obj_add_state(lv_obj_get_parent(monday), LV_STATE_CHECKED);
    click("Save & enable"); ui.tick();
    assert(state.alarms[0].used && state.alarms[0].enabled && state.alarms[0].weekdays == 2);
    screenshot(ui, "alarms-saved");
    ui.action(Action::Settings); screenshot(ui, "settings");
    click("Display & sleep"); screenshot(ui, "display-settings");
    ui.action(Action::Settings); ui.tick();
    click("Buttons"); screenshot(ui, "button-settings");
    ui.action(Action::Settings); ui.tick();
    click("Screen order"); screenshot(ui, "screen-order");
    click("2. Alarms " LV_SYMBOL_UP); ui.tick();
    assert(state.settings.order[0] == Screen::Alarms);
    store.fail = true;
    click("2. Watch " LV_SYMBOL_UP); ui.tick();
    assert(state.settings.order[0] == Screen::Alarms); // Failed writes do not apply edits.
    store.fail = false;
    ui.action(Action::Settings); ui.tick();
    click("Battery & device"); screenshot(ui, "device-info");
    ui.ring(3); screenshot(ui, "alarm-alert");
    assert(ui.alerting()); ui.endAlert(); ui.tick(); assert(!ui.alerting());
    for (int i = 0; i < 100; ++i) {
        ui.action(Action::Next); ui.tick();
        assert(lv_obj_get_child_count(lv_screen_active()) == 1); // No abandoned screen roots/popups.
    }
    std::cout << "Passed: real LVGL screens, pointer swipes, scroll ownership, editors, invalid date, persistence failure, reordering, alerts, 100 navigation cycles\n";
}
