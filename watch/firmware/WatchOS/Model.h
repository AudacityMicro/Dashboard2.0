// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <algorithm>

namespace watch {
constexpr size_t AlarmCount = 8;
enum class Screen : uint8_t { Watch, Alarms, Settings, Count };
constexpr size_t ScreenCount = static_cast<size_t>(Screen::Count);
enum class Action : uint8_t { None, Sleep, Home, Next, Alarms, Settings };
enum class Gesture : uint8_t { None, Tap, Hold };
struct Settings {
    bool hour24 = false;
    uint8_t brightness = 25;
    uint8_t timeout = 10;
    std::array<Screen, ScreenCount> order{Screen::Watch, Screen::Alarms, Screen::Settings};
    // POWER tap, POWER hold, BOOT tap, BOOT hold.
    std::array<Action, 4> actions{Action::Sleep, Action::Home, Action::Next, Action::Settings};
};
struct Alarm {
    bool used = false, enabled = false;
    uint8_t hour = 7, minute = 0, weekdays = 0; // Sun = bit 0; zero = one-shot.
    int64_t next = 0, last = 0, snooze = 0;
};
struct State { Settings settings; std::array<Alarm, AlarmCount> alarms{}; };
constexpr int64_t Day = 86400;
constexpr int64_t MinTime = 1577836800; // 2020-01-01, local wall clock encoded as UTC.
constexpr int64_t MaxTime = 4102444800LL; // 2100-01-01, exclusive.
inline bool validTime(int64_t t) { return t >= MinTime && t < MaxTime; }
inline int weekday(int64_t day) { return static_cast<int>((day + 4) % 7); }

inline int64_t nextOccurrence(const Alarm &a, int64_t after) {
    if (!a.used || !a.enabled) return 0;
    const int64_t day = after / Day;
    for (int offset = 0; offset <= 7; ++offset) {
        const int64_t candidate = (day + offset) * Day + a.hour * 3600 + a.minute * 60;
        if (candidate <= after || candidate <= a.last) continue;
        if (!a.weekdays || (a.weekdays & (1 << weekday(day + offset)))) return candidate;
    }
    return 0;
}
inline void schedule(Alarm &a, int64_t now) {
    a.snooze = 0;
    a.next = validTime(now) ? nextOccurrence(a, now) : 0;
}
inline void clockChanged(State &s, int64_t now) {
    for (auto &a : s.alarms) { a.last = 0; schedule(a, now); }
}
inline int64_t nextDeadline(const State &s) {
    int64_t earliest = 0;
    for (const auto &a : s.alarms) {
        if (!a.used) continue;
        for (int64_t t : {a.enabled ? a.next : 0, a.snooze})
            if (t > 0 && (!earliest || t < earliest)) earliest = t;
    }
    return earliest;
}
struct Due { uint8_t mask = 0; bool changed = false; };
inline Due collectDue(State &s, int64_t now) {
    Due result;
    if (!validTime(now)) return result;
    for (size_t i = 0; i < AlarmCount; ++i) {
        auto &a = s.alarms[i];
        if (!a.used) continue;
        if (a.enabled && !a.next) { schedule(a, now); result.changed = true; }
        bool ring = false;
        if (a.snooze && a.snooze <= now) {
            ring = now - a.snooze <= 120;
            a.snooze = 0;
            result.changed = true;
        }
        if (a.enabled && a.next && a.next <= now) {
            ring = ring || (now - a.next <= 120 && a.next > a.last);
            a.last = a.next;
            if (!a.weekdays) a.enabled = false;
            a.next = nextOccurrence(a, now);
            result.changed = true;
        }
        if (ring) result.mask |= static_cast<uint8_t>(1u << i);
    }
    return result;
}
inline void snooze(State &s, uint8_t mask, int64_t now) {
    for (size_t i = 0; i < AlarmCount; ++i)
        if ((mask & (1u << i)) && s.alarms[i].used) s.alarms[i].snooze = now + 300;
}
inline Screen adjacent(const Settings &s, Screen current, int direction) {
    auto it = std::find(s.order.begin(), s.order.end(), current);
    const int index = it == s.order.end() ? 0 : static_cast<int>(it - s.order.begin());
    return s.order[(index + (direction > 0 ? 1 : ScreenCount - 1)) % ScreenCount];
}

// A debounced, release-based recognizer. A hold emits exactly once, on release.
class Button {
    bool raw_ = false, down_ = false, suppressed_ = true;
    uint32_t edge_ = 0, start_ = 0;
public:
    explicit Button(bool suppressUntilReleased = true) : suppressed_(suppressUntilReleased) {}
    Gesture update(bool pressed, uint32_t now) {
        if (raw_ != pressed) { raw_ = pressed; edge_ = now; }
        if (static_cast<uint32_t>(now - edge_) < 35) return Gesture::None;
        if (suppressed_) {
            if (!pressed) { suppressed_ = false; down_ = false; }
            return Gesture::None;
        }
        if (down_ == pressed) return Gesture::None;
        down_ = pressed;
        if (down_) { start_ = now; return Gesture::None; }
        return static_cast<uint32_t>(now - start_) >= 800 ? Gesture::Hold : Gesture::Tap;
    }
    bool pressed() const { return raw_ || down_; }
};

// PMIC gestures arrive as latched events rather than a readable GPIO level.
// Require a fresh press edge so startup/wake status cannot execute an action.
class PowerButton {
    bool started_ = false, down_ = false, held_ = false;
public:
    Gesture update(bool pressEdge, bool releaseEdge, bool shortPress, bool longPress) {
        if (pressEdge) { started_ = down_ = true; held_ = false; }
        Gesture result = Gesture::None;
        if (started_) {
            if (longPress && !held_) { held_ = true; result = Gesture::Hold; }
            else if (shortPress && !held_) { started_ = false; result = Gesture::Tap; }
        }
        if (releaseEdge) down_ = false;
        return result;
    }
    bool pressed() const { return down_; }
};

// Explicit little-endian wire format; no compiler padding or pointers in NVS.
constexpr size_t BlobSize = 12 + (8 + ScreenCount) + AlarmCount * 29;
using Blob = std::array<uint8_t, BlobSize>;
inline uint32_t crc32(const uint8_t *data, size_t size) {
    uint32_t crc = 0xffffffffu;
    while (size--) {
        crc ^= *data++;
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
inline bool validState(const State &s) {
    const auto &c = s.settings;
    if (c.brightness < 5 || c.brightness > 100) return false;
    if (c.timeout != 5 && c.timeout != 10 && c.timeout != 15 && c.timeout != 30) return false;
    unsigned seen = 0;
    for (auto screen : c.order) {
        if (static_cast<unsigned>(screen) >= ScreenCount || (seen & (1u << static_cast<unsigned>(screen)))) return false;
        seen |= 1u << static_cast<unsigned>(screen);
    }
    for (auto action : c.actions) if (static_cast<unsigned>(action) > 5) return false;
    for (const auto &a : s.alarms) {
        if (a.hour > 23 || a.minute > 59 || a.weekdays > 127) return false;
        for (auto t : {a.next, a.last, a.snooze}) if (t != 0 && !validTime(t)) return false;
    }
    return true;
}
inline Blob encode(const State &s) {
    Blob b{};
    size_t p = 0;
    auto put = [&](uint64_t v, int n) { while (n--) { b[p++] = static_cast<uint8_t>(v); v >>= 8; } };
    put(0x574f5331, 4); put(1, 2); put(BlobSize, 2); put(0, 4);
    put(s.settings.hour24, 1); put(s.settings.brightness, 1); put(s.settings.timeout, 1);
    for (auto v : s.settings.order) put(static_cast<uint8_t>(v), 1);
    for (auto v : s.settings.actions) put(static_cast<uint8_t>(v), 1);
    put(0, 1); // Reserved.
    for (const auto &a : s.alarms) {
        put(a.used, 1); put(a.enabled, 1); put(a.hour, 1); put(a.minute, 1); put(a.weekdays, 1);
        put(a.next, 8); put(a.last, 8); put(a.snooze, 8);
    }
    const uint32_t crc = crc32(b.data() + 12, b.size() - 12);
    p = 8; put(crc, 4);
    return b;
}
inline bool decode(const uint8_t *bytes, size_t size, State &out) {
    if (size != BlobSize) return false;
    size_t p = 0;
    auto get = [&](int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) v |= uint64_t(bytes[p++]) << (i * 8); return v; };
    if (get(4) != 0x574f5331 || get(2) != 1 || get(2) != BlobSize) return false;
    if (get(4) != crc32(bytes + 12, size - 12)) return false;
    State s;
    auto boolean = [&]() { return bytes[p] <= 1; };
    if (!boolean()) return false;
    s.settings.hour24 = get(1); s.settings.brightness = get(1); s.settings.timeout = get(1);
    for (auto &v : s.settings.order) v = static_cast<Screen>(get(1));
    for (auto &v : s.settings.actions) v = static_cast<Action>(get(1));
    if (get(1) != 0) return false;
    for (auto &a : s.alarms) {
        if (!boolean()) return false;
        a.used = get(1);
        if (!boolean()) return false;
        a.enabled = get(1); a.hour = get(1); a.minute = get(1); a.weekdays = get(1);
        a.next = static_cast<int64_t>(get(8)); a.last = static_cast<int64_t>(get(8)); a.snooze = static_cast<int64_t>(get(8));
    }
    if (!validState(s)) return false;
    out = s;
    return true;
}
} // namespace watch
