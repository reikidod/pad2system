#include "controller_math.h"
#include "slot_assignment.h"
#include "config_values.h"
#define NOMINMAX
#include "updater.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}
bool approxEqual(float a, float b, float epsilon = 0.0001f) {
    return std::fabs(a - b) <= epsilon;
}
struct FakeDevice {
    int id;
    std::string name;
};
}

int main() {
    using pad2::input::normalizeAxis;
    using pad2::input::applyRadialDeadzone;

    require(approxEqual(normalizeAxis(INT16_MIN), -1.0f), "minimum axis maps to -1");
    require(approxEqual(normalizeAxis(INT16_MAX), 1.0f), "maximum axis maps to +1");
    require(approxEqual(normalizeAxis(0), 0.0f), "zero axis maps to zero");

    float x = 0.1f, y = 0.0f;
    applyRadialDeadzone(x, y, 0.2f);
    require(approxEqual(x, 0.0f) && approxEqual(y, 0.0f), "inside deadzone maps to zero");

    x = 0.6f; y = 0.0f;
    applyRadialDeadzone(x, y, 0.2f);
    require(approxEqual(x, 0.5f) && approxEqual(y, 0.0f), "deadzone rescales axis magnitude");

    x = 0.8f; y = 0.8f;
    applyRadialDeadzone(x, y, 0.2f);
    require(approxEqual(std::sqrt(x*x + y*y), 1.0f), "diagonal output is clamped to unit radius");
    require(approxEqual(x, y), "radial transform preserves direction");

    require(approxEqual(pad2::config::parseFiniteFloat("1.25", 7.0f), 1.25f), "finite numeric setting is parsed");
    require(approxEqual(pad2::config::parseFiniteFloat("nan", 7.0f), 7.0f), "NaN setting falls back");
    require(approxEqual(pad2::config::parseFiniteFloat("inf", 7.0f), 7.0f), "positive infinity falls back");
    require(approxEqual(pad2::config::parseFiniteFloat("-inf", 7.0f), 7.0f), "negative infinity falls back");
    require(approxEqual(pad2::config::parseFiniteFloat("1.25junk", 7.0f), 7.0f), "trailing junk is rejected");
    require(approxEqual(pad2::config::parseFiniteFloat("", 7.0f), 7.0f), "empty setting falls back");


    require(pad2::config::parseInteger("123", 7) == 123, "integer setting is parsed");
    require(pad2::config::parseInteger("2147483648", 7) == 7, "integer overflow is rejected");
    require(pad2::config::parseInteger("-2147483649", 7) == 7, "integer underflow is rejected");
    require(pad2::config::parseInteger("12.5", 7) == 7, "fractional integer setting is rejected");

    require(pad2update::isSha256Hex(std::string(64, 'a')), "64-digit SHA-256 hex is accepted");
    require(!pad2update::isSha256Hex(std::string(63, 'a')), "short SHA-256 is rejected");
    require(!pad2update::isSha256Hex(std::string(63, 'a') + "g"), "non-hex SHA-256 is rejected");

    const auto hashPath = std::filesystem::temp_directory_path() /
        (L"Pad2SystemCoreTests-" + std::to_wstring(GetCurrentProcessId()) + L".tmp");
    {
        std::ofstream hashFile(hashPath, std::ios::binary | std::ios::trunc);
        hashFile << "abc";
        require(hashFile.good(), "SHA-256 test fixture is written");
    }
    std::string calculatedHash;
    require(pad2update::sha256File(hashPath, calculatedHash), "SHA-256 file hashing succeeds");
    require(calculatedHash == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
            "SHA-256 matches the published abc test vector");
    require(pad2update::matchesSha256(hashPath, calculatedHash), "matching archive digest is accepted");
    require(!pad2update::matchesSha256(hashPath, std::string(64, '0')), "mismatching archive digest is rejected");
    std::error_code removeError;
    std::filesystem::remove(hashPath, removeError);

    const std::vector<FakeDevice> devices = {{10, "Pad A"}, {20, "Pad B"}, {30, "Pad C"}};
    const int none = -1;

    auto assigned = pad2::assignAvailableDevices(
        devices, std::array<int, 2>{none, none},
        std::array<std::string, 2>{"Pad B", "Pad A"}, 2, none);
    require(assigned[0] == 20 && assigned[1] == 10, "preferred names are assigned independently");

    assigned = pad2::assignAvailableDevices(
        devices, std::array<int, 2>{10, 20},
        std::array<std::string, 2>{"Pad B", "Pad A"}, 2, none);
    require(assigned[0] == 10 && assigned[1] == 20, "valid manual assignments are preserved");

    assigned = pad2::assignAvailableDevices(
        devices, std::array<int, 2>{999, 20},
        std::array<std::string, 2>{"", ""}, 2, none);
    require(assigned[0] == 10 && assigned[1] == 20, "stale device ID is recovered without stealing slot two");

    assigned = pad2::assignAvailableDevices(
        devices, std::array<int, 2>{none, 20},
        std::array<std::string, 2>{"Pad C", "Pad B"}, 1, none);
    require(assigned[0] == 30 && assigned[1] == 20, "single-player mode preserves inactive slot");

    assigned = pad2::assignAvailableDevices(
        devices, std::array<int, 2>{none, none},
        std::array<std::string, 2>{"", ""}, 2, none);
    require(assigned[0] == 10 && assigned[1] == 20, "fallback follows device discovery order");

    assigned = pad2::assignAvailableDevices(
        devices, std::array<int, 2>{none, none},
        std::array<std::string, 2>{"Pad A", "Pad A"}, 2, none);
    require(assigned[0] == 10 && assigned[1] == 20, "two slots never receive the same physical device");

    assigned = pad2::assignAvailableDevices(
        std::vector<FakeDevice>{}, std::array<int, 2>{none, none},
        std::array<std::string, 2>{"Pad A", "Pad B"}, 2, none);
    require(assigned[0] == none && assigned[1] == none, "empty device list leaves both slots unassigned");

    std::cout << "Pad2System core tests passed\n";
    return 0;
}
