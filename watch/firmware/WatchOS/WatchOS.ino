// SPDX-License-Identifier: GPL-3.0-or-later
#include "Board.h"
#include "UI.h"

using namespace watch;
State state;
Storage storage;
Board board;
UI ui(state, storage, board);
Button boot;
uint32_t lastActivity = 0, alertStarted = 0, lastPulse = 0;
uint32_t lastStorageRetry = 0;
uint8_t activeAlarms = 0;
bool sleepRequested = false, storageFault = false;
// Deep-sleep RAM provides a fallback if flash storage temporarily fails. Never
// trust it after a cold boot/reset; the same CRC/schema validation applies.
RTC_DATA_ATTR Blob retainedState{};

void activity() { lastActivity = millis(); sleepRequested = false; }
void requestSleep() { sleepRequested = true; }
void finishAlert(bool shouldSnooze) {
    if (shouldSnooze) {
        State candidate = state;
        snooze(candidate, activeAlarms, time(nullptr));
        state = candidate;
        storageFault = !storage.save(state);
    }
    board.stopHaptic(); activeAlarms = 0; ui.endAlert();
    sleepRequested = true;
}

void setup() {
    board.begin();
    storage.begin(state); // Missing/corrupt/unknown-version data uses safe defaults.
    if (esp_reset_reason() == ESP_RST_DEEPSLEEP)
        decode(retainedState.data(), retainedState.size(), state);
    storageFault = !storage.save(state);
    beginLvglHelper(instance);
    ui.begin(activity, finishAlert, requestSleep);
    if (storageFault) ui.storageError();
    lastActivity = millis();
}

void loop() {
    const uint32_t nowMs = millis();
    const watch::Gesture power = board.pollPower();
    const watch::Gesture bootGesture = boot.update(digitalRead(0) == LOW, nowMs);
    if (boot.pressed() || board.powerPressed()) lastActivity = nowMs;
    if (power != watch::Gesture::None || bootGesture != watch::Gesture::None) {
        activity();
        if (activeAlarms) {
            // Holds never perform an ordinary mapped action while an alarm is active.
            if (power == watch::Gesture::Tap) finishAlert(false);
            else if (bootGesture == watch::Gesture::Tap) finishAlert(true);
        } else {
            if (power != watch::Gesture::None) ui.action(state.settings.actions[power == watch::Gesture::Hold ? 1 : 0]);
            if (bootGesture != watch::Gesture::None) ui.action(state.settings.actions[bootGesture == watch::Gesture::Hold ? 3 : 2]);
        }
    }
    if (board.clockValid) {
        State candidate = state;
        Due due = collectDue(candidate, time(nullptr));
        if (due.changed) {
            state = candidate;
            storageFault = !storage.save(state);
            if (storageFault) lastStorageRetry = nowMs;
        }
        if (due.mask) {
            activeAlarms |= due.mask;
            alertStarted = nowMs; lastPulse = nowMs - 1500;
            sleepRequested = false; ui.ring(activeAlarms);
        }
    }
    if (activeAlarms) {
        if (static_cast<uint32_t>(nowMs - alertStarted) >= 60000) finishAlert(false);
        else if (static_cast<uint32_t>(nowMs - lastPulse) >= 1500) { board.pulse(); lastPulse = nowMs; }
    }
    ui.tick();
    if (storageFault && static_cast<uint32_t>(nowMs - lastStorageRetry) >= 5000) {
        lastStorageRetry = nowMs;
        storageFault = !storage.save(state);
        if (storageFault) ui.storageError();
    }
    const uint32_t nextUi = lv_timer_handler();
    const bool idle = static_cast<uint32_t>(millis() - lastActivity) >= state.settings.timeout * 1000u;
    if (!activeAlarms && !boot.pressed() && !board.powerPressed() && (idle || sleepRequested)) {
        const int64_t deadline = board.clockValid ? nextDeadline(state) : 0;
        if (!deadline || deadline - time(nullptr) > 5) {
            retainedState = encode(state);
            board.sleep(deadline);
        }
    }
    // Touch and key edges need a short upper bound; no work runs while in deep sleep.
    delay(std::min<uint32_t>(nextUi ? nextUi : 1, 10));
}
