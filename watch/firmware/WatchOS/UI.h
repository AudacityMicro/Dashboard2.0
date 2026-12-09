// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Services.h"
#include <lvgl.h>

namespace watch {
class UI {
public:
    using Activity = void (*)();
    using AlertAction = void (*)(bool snooze);
    using SleepAction = void (*)();
    UI(State &state, StateStore &storage, Hardware &board) : state_(state), storage_(storage), board_(board) {}
    void begin(Activity activity, AlertAction alert, SleepAction sleep);
    void tick();
    void action(Action action);
    void ring(uint8_t mask);
    void endAlert();
    bool alerting() const { return alarmMask_ != 0; }
    void storageError() { toast("Storage error. Changes need retry."); }
private:
    enum class Panel { Main, Clock, AlarmEdit, Display, Buttons, Order, Device };
    struct ScreenModule {
        Screen id;
        const char *name;
        void (UI::*create)();
        void (UI::*activate)();
        void (UI::*deactivate)();
        void (UI::*destroy)();
    };
    static UI *self_;
    static const std::array<ScreenModule, ScreenCount> modules_;
    const ScreenModule *mounted_ = nullptr;
    State &state_;
    StateStore &storage_;
    Hardware &board_;
    Activity activity_ = nullptr;
    AlertAction alert_ = nullptr;
    SleepAction sleep_ = nullptr;
    Screen screen_ = Screen::Watch;
    Panel panel_ = Panel::Main;
    lv_obj_t *root_ = nullptr, *body_ = nullptr, *clock_ = nullptr, *period_ = nullptr, *notice_ = nullptr;
    std::array<lv_obj_t *, 5> rollers_{};
    std::array<lv_obj_t *, 7> days_{};
    int editing_ = -1;
    uint8_t alarmMask_ = 0;
    bool dirty_ = true, gestures_ = true, active_ = false;
    int64_t lastMinute_ = -1;
    const ScreenModule &module() const;
    void activate();
    void deactivate();
    void destroy();
    void render();
    void route(Screen screen, Panel panel = Panel::Main);
    bool commit(const State &candidate);
    void toast(const char *text);
    lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font = &lv_font_montserrat_20);
    lv_obj_t *button(lv_obj_t *parent, const char *text, int command, int width = 350);
    lv_obj_t *dropdown(const char *caption, const char *options, int selected, int command);
    lv_obj_t *roller(lv_obj_t *parent, int first, int last, int selected, int width);
    void watchFace();
    void alarms();
    void settings();
    void clockEditor();
    void alarmEditor();
    void displaySettings();
    void buttonSettings();
    void orderSettings();
    void deviceInfo();
    void alarmOverlay();
    void updateClock();
    void command(int command, lv_event_t *event);
    static void clicked(lv_event_t *event);
    static void gesture(lv_event_t *event);
    static void contentGesture(lv_event_t *event);
    static void activity(lv_event_t *event);
};
} // namespace watch
