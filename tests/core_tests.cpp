#include "controller_math.h"
#include "controller_state.h"
#include "controller_reports.h"
#include "poll_scheduler.h"
#include "performance_metrics.h"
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

    pad2::timing::PollScheduler scheduler;
    auto plan=scheduler.schedule(1000000,10000000,1000);
    require(plan.limited&&plan.deadlineTicks==1010000&&approxEqual((float)plan.waitMicroseconds,1000.0f),"1000 Hz scheduler produces a 1 ms deadline");
    plan=scheduler.schedule(1010000,10000000,1000);
    require(plan.deadlineTicks==1020000,"scheduler advances from the previous deadline without drift");
    plan=scheduler.schedule(1080000,10000000,1000);
    require(plan.deadlineTicks==1090000,"scheduler resynchronizes after a long stall");
    plan=scheduler.schedule(1080000,10000000,8000);
    require(plan.deadlineTicks==1081250&&approxEqual((float)plan.waitMicroseconds,125.0f),"8000 Hz scheduler calculates a 125 microsecond period");
    plan=scheduler.schedule(1080000,10000000,0);
    require(!plan.limited,"zero poll rate disables pacing without stale deadlines");

    pad2::metrics::LoopMetrics metrics;
    metrics.onSend(0.25);metrics.onSend(0.50);
    for(std::int64_t t=100;t<=1100;++t)metrics.onLoopTick(t,1000);
    require(metrics.rate==1000&&approxEqual((float)metrics.loopAvg,1.0f),"loop metrics publish the expected 1000 Hz average");
    require(approxEqual((float)metrics.sendAvg,0.375f)&&approxEqual((float)metrics.sendMax,0.50f),"send metrics publish average and maximum duration");

    PadState reportState{};
    reportState.btn[SDL_CONTROLLER_BUTTON_A]=true;
    reportState.btn[SDL_CONTROLLER_BUTTON_DPAD_UP]=true;
    reportState.btn[SDL_CONTROLLER_BUTTON_DPAD_RIGHT]=true;
    reportState.lx=1.0f;reportState.ly=-1.0f;reportState.lt=1.0f;
    const XUSB_REPORT x360=pad2::controller::toX360(reportState);
    require((x360.wButtons&XUSB_GAMEPAD_A)!=0,"XInput report preserves the A button");
    require(x360.sThumbLX==32767&&x360.sThumbLY==32767&&x360.bLeftTrigger==255,"XInput report converts axes and triggers");
    const DS4_REPORT ds4=pad2::controller::toDs4(reportState);
    require((ds4.wButtons&DS4_BUTTON_CROSS)!=0,"DualShock report maps A to Cross");
    require(ds4.bThumbLX==255&&ds4.bThumbLY==0&&ds4.bTriggerL==255,"DualShock report converts axes and triggers");

    std::cout << "Pad2System core tests passed\n";
    return 0;
}
