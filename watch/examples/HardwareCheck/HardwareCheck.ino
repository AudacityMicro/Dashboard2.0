// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal vendor-driver smoke build, independent of the custom OS.
#include <LilyGoLib.h>
#include <LV_Helper.h>

void setup() {
    Serial.begin(115200);
    auto options = instance.getDefaultInitOptions();
    options.initGps = options.initRadio = options.initNfc = options.initSensor = false;
    options.initSd = options.initAudio = options.initFatfs = options.initHaptic = false;
    instance.begin(options);
    beginLvglHelper(instance);
    instance.setBrightness(64);
    auto *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 300, 100); lv_obj_center(button);
    auto *label = lv_label_create(button);
    lv_label_set_text(label, "Touch to verify input"); lv_obj_center(label);
    lv_obj_add_event_cb(button, [](lv_event_t *event) {
        static unsigned taps = 0;
        auto *label = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
        lv_label_set_text_fmt(label, "Touches: %u", ++taps);
    }, LV_EVENT_CLICKED, label);
}
void loop() { lv_timer_handler(); delay(10); }
