#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace pad2 {

// Keeps valid assignments, honors preferred device names for empty slots,
// then fills remaining active slots in discovery order without duplicates.
template <typename Device, typename Id>
std::array<Id, 2> assignAvailableDevices(
    const std::vector<Device>& devices,
    std::array<Id, 2> assigned,
    const std::array<std::string, 2>& preferredNames,
    int activeSlots,
    Id unassigned) {

    activeSlots = std::clamp(activeSlots, 0, 2);

    for (int slot = 0; slot < activeSlots; ++slot) {
        if (assigned[slot] == unassigned) continue;
        const auto found = std::find_if(devices.begin(), devices.end(),
            [&](const Device& device) { return device.id == assigned[slot]; });
        if (found == devices.end()) assigned[slot] = unassigned;
    }

    const auto alreadyAssigned = [&](Id id) {
        return assigned[0] == id || assigned[1] == id;
    };

    for (int slot = 0; slot < activeSlots; ++slot) {
        if (assigned[slot] != unassigned || preferredNames[slot].empty()) continue;
        for (const auto& device : devices) {
            if (!alreadyAssigned(device.id) && device.name == preferredNames[slot]) {
                assigned[slot] = device.id;
                break;
            }
        }
    }

    for (int slot = 0; slot < activeSlots; ++slot) {
        if (assigned[slot] != unassigned) continue;
        for (const auto& device : devices) {
            if (!alreadyAssigned(device.id)) {
                assigned[slot] = device.id;
                break;
            }
        }
    }

    return assigned;
}

} // namespace pad2
