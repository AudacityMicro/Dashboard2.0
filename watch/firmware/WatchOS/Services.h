// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Model.h"
#include <ctime>
namespace watch {
// The UI depends on these narrow services, not on ESP32 drivers.
class StateStore {
public:
    virtual ~StateStore() = default;
    virtual bool save(const State &state) = 0;
};
class Hardware {
public:
    bool clockValid = false;
    virtual ~Hardware() = default;
    virtual bool setClock(const tm &value) = 0;
    virtual void brightness(uint8_t percent) = 0;
    virtual int battery() = 0;
    virtual bool usbConnected() = 0;
    virtual bool charging() = 0;
};
} // namespace watch
