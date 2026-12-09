// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <Preferences.h>
#include <esp_pm.h>
#include <sys/time.h>
#include "Services.h"

namespace watch {
class Storage : public StateStore {
    Preferences prefs_;
    Blob saved_{};
    bool loaded_ = false, ready_ = false;
public:
    bool begin(State &state) {
        ready_ = prefs_.begin("watch-os", false);
        if (!ready_) return false;
        Blob bytes{};
        if (prefs_.getBytesLength("state") != bytes.size()) return false;
        if (prefs_.getBytes("state", bytes.data(), bytes.size()) != bytes.size()) return false;
        loaded_ = decode(bytes.data(), bytes.size(), state);
        if (loaded_) saved_ = bytes;
        return loaded_;
    }
    bool save(const State &state) {
        if (!ready_ || !validState(state)) return false;
        auto bytes = encode(state);
        if (loaded_ && bytes == saved_) return true;
        // NVS commits the single blob atomically; CRC/version reject incompatible data.
        if (prefs_.putBytes("state", bytes.data(), bytes.size()) != bytes.size()) return false;
        saved_ = bytes; loaded_ = true;
        return true;
    }
};

inline LilyGoDeviceInitOptions minimalInit() {
    LilyGoDeviceInitOptions options{};
    options.scanI2c = options.initFatfs = options.initDelay = false;
    options.initSensor = options.initNfc = options.initHaptic = options.initGps = false;
    options.initSd = options.initAudio = options.initRadio = options.initKeyboard = false;
    options.initSi4735 = options.initBme280 = options.initCompass = options.initCodec = false;
    options.initQmi8658 = options.initRotary = options.initPawA350 = options.initGauge = false;
    return options;
}

class Board : public Hardware {
    PowerButton power_;
    bool haptic_ = false;
public:
    uint32_t probe = 0;
    void begin() {
        Serial.begin(115200); // Never wait for a USB serial connection.
        setenv("TZ", "UTC0", 1); tzset(); // Offline local wall time; no timezone conversion.
        probe = instance.begin(minimalInit());
        instance.setBrightness(0);
        for (auto rail : {POWER_GPS, POWER_SPEAK, POWER_NFC, POWER_SENSOR, POWER_SD_CARD, POWER_RADIO, POWER_HAPTIC_DRIVER})
            instance.powerControl(rail, false);
        instance.io.digitalWrite(EXPANDS_DRV_EN, LOW);
        clockValid = (probe & HW_RTC_ONLINE) && instance.rtc.isRunning() && instance.rtc.isClockIntegrityGuaranteed() && validTime(time(nullptr));
        if (probe & HW_RTC_ONLINE) {
            instance.rtc.disableAlarm();
            instance.rtc.resetAlarm(); // Clear any interrupt left by earlier firmware.
        }
        // Consume stale/waking presses. Only a fresh falling edge starts a new gesture.
        auto &irq = instance.pmic.irq();
        irq.disable(AXP2101Irq::IRQ_ALL_MASK);
        irq.enable(AXP2101Irq::IRQ_PEKEY_NEGATIVE_EDGE | AXP2101Irq::IRQ_PEKEY_POSITIVE_EDGE |
                   AXP2101Irq::IRQ_PEKEY_SHORT_PRESS | AXP2101Irq::IRQ_PEKEY_LONG_PRESS);
        irq.clearStatus();
        pinMode(0, INPUT_PULLUP);
        // CPU scaling where the core supports it. No automatic light sleep during UI.
        esp_pm_config_t pm{};
        pm.max_freq_mhz = 160; pm.min_freq_mhz = 40; pm.light_sleep_enable = false;
        esp_err_t powerConfig = esp_pm_configure(&pm);
        if (powerConfig != ESP_OK) setCpuFrequencyMhz(160);
        Serial.printf("WatchOS wake=%d probe=%08lx rtc=%d\n", esp_sleep_get_wakeup_cause(), static_cast<unsigned long>(probe), clockValid);
    }
    Gesture pollPower() {
        if (digitalRead(PMU_INT) != LOW) return Gesture::None;
        auto status = instance.pmic.irq().readStatus();
        return power_.update(AXP2101Irq::isPkeyNegativeEdge(status), AXP2101Irq::isPkeyPositiveEdge(status),
                             AXP2101Irq::isPekeyShortPress(status), AXP2101Irq::isPekeyLongPress(status));
    }
    bool powerPressed() const { return power_.pressed(); }
    void brightness(uint8_t percent) { instance.setBrightness(static_cast<uint8_t>(percent * 255 / 100)); }
    bool setClock(const tm &requested) {
        tm value = requested;
        time_t epoch = mktime(&value);
        // mktime normalizes invalid dates; reject those instead of silently changing them.
        if (!validTime(epoch) || value.tm_year != requested.tm_year || value.tm_mon != requested.tm_mon || value.tm_mday != requested.tm_mday) return false;
        if (!(probe & HW_RTC_ONLINE)) return false;
        instance.rtc.setDateTime(value.tm_year + 1900, value.tm_mon + 1, value.tm_mday, value.tm_hour, value.tm_min, 0);
        instance.rtc.start();
        timeval tv{epoch, 0};
        settimeofday(&tv, nullptr);
        clockValid = true;
        return true;
    }
    void pulse() {
        if (!haptic_) {
            instance.powerControl(POWER_HAPTIC_DRIVER, true);
            instance.io.digitalWrite(EXPANDS_DRV_EN, HIGH);
            haptic_ = instance.initDrv();
        }
        if (haptic_) {
            instance.drv.setWaveform(0, 16); // Strong built-in click; finite duration.
            instance.drv.setWaveform(1, 0);
            instance.drv.run();
        }
    }
    void stopHaptic() {
        if (haptic_) instance.drv.stop();
        instance.io.digitalWrite(EXPANDS_DRV_EN, LOW);
        instance.powerControl(POWER_HAPTIC_DRIVER, false);
        haptic_ = false;
    }
    int battery() {
        float value = 0;
        return instance.pmic.adc().read(PmicAdcBase::Channel::BAT_PERCENTAGE, value) ? static_cast<int>(value) : -1;
    }
    bool usbConnected() override { return instance.pmic.isVbusGood(); }
    bool charging() override { return instance.pmic.isCharging(); }
    void sleep(int64_t deadline) {
        stopHaptic();
        // Vendor sleep configures safe shared rails and GPIOs. Its ~2 s teardown is
        // included in alarm scheduling; very near deadlines stay awake in the caller.
        auto sources = static_cast<WakeupSource_t>(WAKEUP_SRC_POWER_KEY | WAKEUP_SRC_BOOT_BUTTON);
        uint32_t seconds = 0;
        if (deadline && clockValid) {
            seconds = static_cast<uint32_t>(std::max<int64_t>(1, deadline - time(nullptr) - 2));
            sources = static_cast<WakeupSource_t>(sources | WAKEUP_SRC_TIMER);
        }
        instance.sleep(sources, false, seconds); // Retain RTC backup domain for dependable clock retention.
    }
};
} // namespace watch
