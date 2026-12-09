// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef NDEBUG
#error "Behavior tests require assertions; compile with -UNDEBUG."
#endif
#include "../firmware/WatchOS/Model.h"
#include <cassert>
#include <iostream>
using namespace watch;
// 2026-12-07 Monday 00:00 (wall-clock-as-UTC).
constexpr int64_t Monday = 1796601600;

void recurrence() {
    assert(weekday(Monday / Day) == 1);
    Alarm a; a.used = a.enabled = true; a.hour = 7; a.minute = 30;
    assert(nextOccurrence(a, Monday) == Monday + 27000);
    assert(nextOccurrence(a, Monday + 27000) == Monday + Day + 27000);
    a.weekdays = 1 << 1;
    assert(nextOccurrence(a, Monday + 27000) == Monday + 7 * Day + 27000);
    a.weekdays = 1 << 0; a.hour = 0; a.minute = 0;
    assert(nextOccurrence(a, Monday + 5 * Day + 86399) == Monday + 6 * Day);
    a.enabled = false; assert(nextOccurrence(a, Monday) == 0);
}
void delivery() {
    State s;
    auto &a = s.alarms[0]; a.used = a.enabled = true; a.hour = 7;
    schedule(a, Monday);
    const int64_t deadline = Monday + 7 * 3600;
    assert(nextDeadline(s) == deadline);
    assert(collectDue(s, deadline - 1).mask == 0);
    auto due = collectDue(s, deadline + 3); // Deep-sleep boot latency.
    assert(due.changed && due.mask == 1 && !a.enabled && a.next == 0);
    assert(collectDue(s, deadline + 3).mask == 0);
    Blob bytes = encode(s); State restarted;
    assert(decode(bytes.data(), bytes.size(), restarted));
    assert(collectDue(restarted, deadline + 4).mask == 0);
    snooze(s, due.mask, deadline + 3);
    assert(nextDeadline(s) == deadline + 303);
    assert(collectDue(s, deadline + 302).mask == 0);
    assert(collectDue(s, deadline + 303).mask == 1);
    assert(collectDue(s, deadline + 304).mask == 0);
}
void repeatedAndSimultaneous() {
    State s;
    for (int i : {0, 3}) {
        auto &a = s.alarms[i]; a.used = a.enabled = true; a.weekdays = 127;
        schedule(a, Monday);
    }
    int64_t t = s.alarms[0].next;
    assert(collectDue(s, t).mask == 9);
    assert(nextDeadline(s) == t + Day);
    snooze(s, 9, t);
    assert(collectDue(s, t + 300).mask == 9);
    assert(collectDue(s, t + Day).mask == 9);
    assert(collectDue(s, t + Day + 1).mask == 0);
}
void changesAndMissedAlarms() {
    State s;
    auto &a = s.alarms[0]; a.used = a.enabled = true; a.weekdays = 127;
    schedule(a, Monday);
    int64_t t = a.next;
    assert(collectDue(s, t + 121).mask == 0); // Stale after long power loss.
    assert(a.next == t + Day);
    snooze(s, 1, t + 121);
    clockChanged(s, t + Day + 1);
    assert(a.snooze == 0 && a.next == t + 2 * Day);
    clockChanged(s, Monday);
    assert(a.next == t); // Explicit backward clock edit allows new future occurrence.
    a.enabled = false; schedule(a, Monday);
    assert(nextDeadline(s) == 0);
    assert(collectDue(s, 0).mask == 0);
}
void persistence() {
    State s; State read;
    s.settings.order = {Screen::Settings, Screen::Watch, Screen::Alarms};
    s.settings.actions[0] = Action::None; s.settings.brightness = 75;
    auto &a = s.alarms[7]; a.used = a.enabled = true; a.weekdays = 62; schedule(a, Monday);
    snooze(s, 128, Monday);
    auto bytes = encode(s);
    assert(decode(bytes.data(), bytes.size(), read));
    assert(encode(read) == bytes);
    auto corrupt = bytes; corrupt.back() ^= 1;
    assert(!decode(corrupt.data(), corrupt.size(), read));
    corrupt = bytes; corrupt[4] = 2; // Unknown schema must not silently reinterpret data.
    assert(!decode(corrupt.data(), corrupt.size(), read));
    assert(!decode(bytes.data(), bytes.size() - 1, read));
    State invalid = s; invalid.settings.order[1] = invalid.settings.order[0];
    auto bad = encode(invalid); assert(!decode(bad.data(), bad.size(), read));
    invalid = s; invalid.alarms[0].hour = 24;
    bad = encode(invalid); assert(!decode(bad.data(), bad.size(), read));
    invalid = s; invalid.settings.timeout = 0;
    bad = encode(invalid); assert(!decode(bad.data(), bad.size(), read));
    // Failed decodes leave the caller's valid state unchanged.
    assert(encode(read) == bytes);
}
void navigation() {
    Settings settings;
    assert(adjacent(settings, Screen::Watch, 1) == Screen::Alarms);
    assert(adjacent(settings, Screen::Watch, -1) == Screen::Settings);
    settings.order = {Screen::Watch, Screen::Settings, Screen::Alarms};
    assert(adjacent(settings, Screen::Watch, 1) == Screen::Settings);
    assert(adjacent(settings, Screen::Alarms, 1) == Screen::Watch);
}
void buttons() {
    Button b(false);
    assert(b.update(true, 100) == Gesture::None);
    assert(b.update(false, 110) == Gesture::None); // Bounce.
    assert(b.update(true, 115) == Gesture::None);
    assert(b.update(true, 150) == Gesture::None);
    assert(b.update(false, 200) == Gesture::None);
    assert(b.update(false, 235) == Gesture::Tap);
    assert(b.update(false, 300) == Gesture::None);
    b.update(true, 500); b.update(true, 535);
    assert(b.update(true, 1500) == Gesture::None);
    b.update(false, 1501);
    assert(b.update(false, 1536) == Gesture::Hold);
    assert(b.update(false, 1600) == Gesture::None);
    Button waking;
    waking.update(true, 0); waking.update(true, 1000); waking.update(false, 1200);
    assert(waking.update(false, 1235) == Gesture::None); // Consume waking hold.
    waking.update(true, 1300); waking.update(true, 1335); waking.update(false, 1400);
    assert(waking.update(false, 1435) == Gesture::Tap);
    Button wrap(false);
    wrap.update(true, 0xffffff00u); wrap.update(true, 0xffffff30u);
    wrap.update(false, 0x40u);
    assert(wrap.update(false, 0x70u) == Gesture::Tap);
    PowerButton power;
    assert(power.update(false, true, true, false) == Gesture::None); // Wake status.
    assert(power.update(true, false, false, false) == Gesture::None);
    assert(power.pressed());
    assert(power.update(false, false, true, true) == Gesture::Hold); // Long wins over latched short.
    assert(power.update(false, true, true, false) == Gesture::None);
    assert(!power.pressed());
    assert(power.update(true, true, true, false) == Gesture::Tap);
    assert(power.update(false, false, true, false) == Gesture::None); // Duplicate IRQ.
}
int main() {
    recurrence(); delivery(); repeatedAndSimultaneous(); changesAndMissedAlarms();
    persistence(); navigation(); buttons();
    std::cout << "Passed: recurrence, delivery, snooze, simultaneous alarms, clock changes, persistence, navigation, buttons\n";
}
